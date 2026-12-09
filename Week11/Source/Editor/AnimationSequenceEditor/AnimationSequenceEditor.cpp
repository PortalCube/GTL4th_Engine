#include "EnginePCH.h"
#include "AnimationSequenceEditor.h"
#include "AnimationSequenceEditorTab.h"
#include "Animation/AnimDataModel.h"
#include "Animation/AnimNotifies/AnimNotifyReceiver.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Asset/AssetManager.h"
#include "Asset/AssetUtils.h"
#include "Components/SkeletalMeshComponent.h"
#include "Editor/Viewports/EditorViewportClient.h"
#include "Engine/World.h"
#include "Math/BoxSphereBounds.h"
#include "Render/LineBatcher.h"
#include "Render/SkeletalMesh.h"
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <string>
#include <system_error>

FAnimationSequenceEditor::FAnimationSequenceEditor(UEditorEngine& InEditorEngine, FEditorManager& InEditorManager, const FString& InAssetPath)
	: FAssetEditor(InEditorEngine, InEditorManager, InAssetPath)
	, ViewerId(std::to_string(reinterpret_cast<std::uintptr_t>(this)))
{
}

FAnimationSequenceEditor::FAnimationSequenceEditor(UEditorEngine& InEditorEngine, FEditorManager& InEditorManager, const FString& InAssetPath, UAnimSequence& InSequence)
	: FAssetEditor(InEditorEngine, InEditorManager, InAssetPath)
	, ViewerId(std::to_string(reinterpret_cast<std::uintptr_t>(this)))
	, Sequence(&InSequence)
{
}

bool FAnimationSequenceEditor::InitializeResources()
{
	if (!FAssetEditor::InitializeResources())
	{
		return false;
	}

	PreviewMeshComponent = Cast<USkeletalMeshComponent>(PreviewScene.AddComponent(USkeletalMeshComponent::StaticClass()));
	if (!PreviewMeshComponent)
	{
		return false;
	}

	PreviewMeshComponent->SetOnlyAllowAutonomousTickPose(true);
	PreviewMeshComponent->SetRootMotionMode(ERootMotionMode::NoRootMotionExtraction);
	BindPreviewNotifyReceiver(*PreviewMeshComponent);
	EndScrubbing();

	// Sequence 없는 Bind Pose 테스트는 기존처럼 빈 Preview로 초기화함.
	if (!Sequence)
	{
		return true;
	}

	FString Error;
	USkeletalMesh* Mesh = FindPreviewMeshForSequence(*Sequence, Error);
	if (!Mesh || !SetPreviewMesh(Mesh, Error))
	{
		// nullptr을 SetPreviewMesh()에 전달하지 않으므로 로드 실패와 Clear를 구분함.
		if (Error.empty())
		{
			Error = "Automatic Preview Mesh connection failed.";
		}
		HTR_LOG(Warning, "Automatic Preview Mesh is unavailable for {}: {}. Select a Preview Mesh manually.", GetCurrentSequencePath(), Error);
	}

	return true;
}

TUniquePtr<IEditorTab> FAnimationSequenceEditor::CreateTab()
{
	// 부모의 Initialize가 탭을 등록하고 Shutdown이 소유 객체를 정리함.
	return MakeUnique<FAnimationSequenceEditorTab>(*this);
}

void FAnimationSequenceEditor::ShutdownResources()
{
	// 자산 참조를 해제하기 전에 선택·입력·드래그를 모두 정리함.
	// Sequence 데이터나 자산별 Dirty 상태는 변경하지 않음.
	NotifyEditState.Reset();
	AActor* PreviewActor = PreviewMeshComponent ? PreviewMeshComponent->GetOwner() : nullptr;
	if (PreviewActor)
	{
		UnbindActorAnimNotify(*PreviewActor);
	}
	PreviewNotifyHistory.Reset();

	// 프리뷰 컴포넌트를 정리하기 전에 전용 렌더 리소스를 해제함.
	BoneWeightHeatmapRenderer.Release();

	// 프리뷰 컴포넌트를 정리하기 전에 전용 데이터를 해제함.
	BoneWeightHeatmapData.Reset();

	// Viewer가 다시 초기화되어도 Heatmap을 끈 상태로 시작함.
	bShowBoneWeight = false;

	PendingSequencePath.clear();
	SequenceSwitchError.clear();
	SequenceSaveError.clear();
	bSequenceSavePending = false;
	EndScrubbing();

	SelectedBoneIndex = -1;
	RootBoneIndices.Reset();
	BoneChildren.Reset();

	// AssetManager와 PreviewScene이 소유하는 객체는 직접 삭제하지 않음.
	PreviewMeshComponent = nullptr;
	Sequence = nullptr;
	CameraInput = {};
	ViewportWidth = 0;
	ViewportHeight = 0;
	bViewportVisible = false;
	bFocusPreviewMeshRequested = false;

	FAssetEditor::ShutdownResources();
}

FString FAnimationSequenceEditor::GetCurrentSequencePath() const
{
	return Sequence ? FAssetUtils::GetAssetKey(Sequence->GetPath()) : FString{};
}

void FAnimationSequenceEditor::RequestSequenceSave()
{
	bSequenceSavePending = CanEditNotifies();
}

void FAnimationSequenceEditor::RequestPreviewSequence(const FString& AssetPath)
{
	if (IsCloseRequested())
	{
		return;
	}

	SequenceSwitchError.clear();
	PendingSequencePath = FAssetUtils::GetAssetKey(AssetPath);
	if (PendingSequencePath.empty())
	{
		SequenceSwitchError = "The Animation Asset path is empty or invalid.";
		return;
	}

	// 현재 Sequence를 다시 선택하면 Playback을 초기화하지 않음.
	if (PendingSequencePath == GetCurrentSequencePath())
	{
		PendingSequencePath.clear();
	}
}

void FAnimationSequenceEditor::ProcessPendingSequenceActions()
{
	if (IsCloseRequested())
	{
		return;
	}

	// Details 입력 확정 후, Sequence를 교체하기 전에 저장함.
	if (bSequenceSavePending)
	{
		bSequenceSavePending = false;
		if (!SaveNotifyChanges(SequenceSaveError))
		{
			HTR_LOG(Warning, "Failed to save Animation Sequence: {} ({})", GetCurrentSequencePath(), SequenceSaveError);
		}
	}
	if (!SequenceSaveError.empty() && !IsNotifyAssetDirty())
	{
		SequenceSaveError.clear();
	}
	if (PendingSequencePath.empty())
	{
		return;
	}

	// 먼저 요청을 소비하여 다음 Frame에 반복 적용하지 않음.
	const FString AssetPath = std::move(PendingSequencePath);
	PendingSequencePath.clear();
	SequenceSwitchError.clear();

	if (AssetPath == GetCurrentSequencePath())
	{
		return;
	}

	UAnimSequence* CandidateSequence = UAssetManager::GetAssetByPath<UAnimSequence>(AssetPath);
	if (!CandidateSequence)
	{
		SequenceSwitchError = "Could not load the selected Animation Sequence.";
	}
	else if (SetPreviewSequence(*CandidateSequence, SequenceSwitchError))
	{
		SequenceSaveError.clear();
		HTR_LOG(Info, "Changed Animation Sequence Viewer Sequence: {}", GetCurrentSequencePath());
		return;
	}

	if (SequenceSwitchError.empty())
	{
		SequenceSwitchError = "Could not change the preview Sequence.";
	}
	HTR_LOG(Warning, "Failed to change preview Sequence: {} ({})", AssetPath, SequenceSwitchError);
}

bool FAnimationSequenceEditor::SetPreviewSequence(UAnimSequence& InSequence, FString& OutError)
{
	OutError.clear();
	if (IsCloseRequested() || !PreviewMeshComponent || !PreviewScene.GetWorld())
	{
		OutError = "Preview scene is not available.";
		return false;
	}

	const FString AssetPath = FAssetUtils::GetAssetKey(InSequence.GetPath());
	const UAnimDataModel* Model = InSequence.GetDataModel();
	const USkeleton* Skeleton = InSequence.GetSkeleton();
	const float Length = InSequence.GetPlayLength();
	if (AssetPath.empty() || !Model || Model->GetSampleTimes().IsEmpty() || !Skeleton || !std::isfinite(Length) || Length < 0.0f)
	{
		OutError = "The selected Sequence has unavailable data, path, or Skeleton.";
		return false;
	}

	// 같은 Sequence를 다시 선택하면 Playback과 Mesh 상태를 그대로 유지함.
	if (Sequence == &InSequence)
	{
		return true;
	}

	USkeletalMesh* CurrentMesh = GetPreviewMesh();
	FString CompatibilityError;
	if (CurrentMesh && Skeleton->IsCompatible(*CurrentMesh, CompatibilityError))
	{
		// 호환되는 현재 Mesh가 있으면 수동 선택한 Mesh도 우선 유지함.
		// B의 SetAnimation()은 연결 실패 시 기존 Animation Asset을 유지함.
		if (!PreviewMeshComponent->SetAnimation(&InSequence, OutError))
		{
			return false;
		}

		// 교체가 확정된 뒤 새 Sequence를 연결하고 이전 편집 상태를 비움.
		SetCurrentSequenceReference(&InSequence);
		EndScrubbing();
		CameraInput = {};
		PreviewMeshComponent->Stop();
		PreviewMeshComponent->SetPosition(0.0f);
		PreviewMeshComponent->RefreshBoneTransformsNow();
		// 본 선택의 유효성만 확인하고 Details의 표시 대상은 변경하지 않음.
		SelectedBoneIndex = GetPreviewBones().IsValidIndex(SelectedBoneIndex) ? SelectedBoneIndex : -1;
		return true;
	}

	// 기존 Sequence를 먼저 바꾸지 않고 새 Skeleton의 Mesh 후보를 찾음.
	USkeletalMesh* AutomaticMesh = FindPreviewMeshForSequence(InSequence, OutError);
	if (!AutomaticMesh)
	{
		if (CurrentMesh)
		{
			// 기존 Mesh가 있는 교체 실패는 이전 Sequence·Playback·Pose를 유지함.
			return false;
		}

		// 원래 Mesh가 없었다면 새 Sequence 정보만 표시하고 수동 선택을 허용함.
		HTR_LOG(Warning, "Automatic Preview Mesh is unavailable for {}: {}. Select a Preview Mesh manually.", AssetPath, OutError);
		// 메시가 없어도 실제 Sequence가 바뀌면 이전 편집 상태를 비움.
		SetCurrentSequenceReference(&InSequence);
		EndScrubbing();
		CameraInput = {};
		SelectedBoneIndex = -1;
		BuildBoneHierarchy();
		bFocusPreviewMeshRequested = false;
		OutError.clear();
		return true;
	}

	USkeletalMeshComponent* Candidate = nullptr;
	if (!PreparePreviewComponent(*AutomaticMesh, &InSequence, Candidate, OutError))
	{
		return false;
	}

	// 준비가 끝난 새 Sequence와 Mesh를 함께 확정함.
	// 새 Mesh로 바뀌므로 Bone 선택을 해제하고 Camera Focus를 다시 요청함.
	return ReplacePreviewComponent(*Candidate, &InSequence, OutError);
}

void FAnimationSequenceEditor::SetViewportState(uint32 Width, uint32 Height, const FViewportCameraInput& Input)
{
	// UI 순회 중에는 크기와 입력만 보관하고 렌더 타깃은 변경하지 않음.
	ViewportWidth = Width;
	ViewportHeight = Height;
	bViewportVisible = Width > 0 && Height > 0;
	CameraInput = bViewportVisible ? Input : FViewportCameraInput{};
}

void FAnimationSequenceEditor::Tick(float DeltaTime)
{
	// 선택 대상의 존재 여부만 확인하며 유효한 입력과 드래그는 유지함.
	SynchronizeNotifySelection();

	if (bViewportVisible && ViewportClient)
	{
		FViewportCameraState Camera = {};
		Camera.Location = ViewportClient->GetViewLocation();
		Camera.Rotation = ViewportClient->GetViewRotation();
		Camera.OrthoWidth = ViewportClient->GetOrthoWidth();
		Camera.ViewWidth = static_cast<float>(ViewportWidth);
		Camera.bPerspective = true;

		// Preview Settings의 이동 속도를 사용하며 마우스 회전 감도는 유지함.
		ApplyViewportCameraMovement(Camera, CameraInput, DeltaTime, CameraSpeed, 0.2f);
		ViewportClient->SetViewLocation(Camera.Location);
		ViewportClient->SetViewRotation(Camera.Rotation);
	}

	// 소비한 입력이 다음 Tick에 반복 적용되지 않도록 초기화함.
	CameraInput = {};
	UpdatePreviewAnimation(DeltaTime);
	FAssetEditor::Tick(DeltaTime);
}

USkeletalMesh* FAnimationSequenceEditor::FindPreviewMeshForSequence(const UAnimSequence& InSequence, FString& OutError) const
{
	OutError.clear();
	const USkeleton* Skeleton = InSequence.GetSkeleton();
	if (!Skeleton)
	{
		OutError = "The Sequence has no Skeleton.";
		return nullptr;
	}

	// Animation 파일 위치 대신 참조 중인 Skeleton의 위치를 기준으로 찾음.
	const FString SkeletonFile = FAssetUtils::ResolveAssetFilePath(Skeleton->GetPath());
	if (SkeletonFile.empty())
	{
		OutError = "Could not resolve the Sequence Skeleton path.";
		return nullptr;
	}

	// UTF-8 경로를 filesystem 경로로 변환하여 한글 경로도 처리함.
	const auto SkeletonPath = std::filesystem::path(std::u8string(SkeletonFile.begin(), SkeletonFile.end()));
	if (SkeletonPath.extension() != ".skeleton")
	{
		OutError = "Automatic preview requires a .skeleton Asset path.";
		return nullptr;
	}

	auto CandidatePath = SkeletonPath;
	CandidatePath.replace_extension(".fbx.bin");
	std::error_code FileError;
	bool bCandidateExists = std::filesystem::is_regular_file(CandidatePath, FileError);
	const auto AnimationFolder = SkeletonPath.parent_path();
	const bool bUseEmbeddedFallback = !bCandidateExists && SkeletonPath.filename() == "Embedded.skeleton" && AnimationFolder.filename() == "Animations";
	if (bUseEmbeddedFallback)
	{
		// 임포터는 Embedded.skeleton을 Animations에, 메시를 그 상위 폴더에 저장함.
		const auto MeshFolder = AnimationFolder.parent_path();
		CandidatePath = MeshFolder / MeshFolder.filename();
		CandidatePath += ".fbx.bin";
		FileError.clear();
		bCandidateExists = std::filesystem::is_regular_file(CandidatePath, FileError);
	}

	const auto CandidateBytes = CandidatePath.generic_u8string();
	const FString CandidateFile = FString(CandidateBytes.begin(), CandidateBytes.end());
	if (!bCandidateExists)
	{
		OutError = "Could not find the automatic Preview Mesh candidate: " + CandidateFile;
		if (FileError)
		{
			OutError += " (" + FileError.message() + ")";
		}
		return nullptr;
	}

	// 기존 Loader는 이미 로드한 Asset을 재사용하고 실제 Bake 타입으로 로드함.
	USkeletalMesh* Mesh = Cast<USkeletalMesh>(UAssetManager::LoadFbxMesh(CandidateFile, OutError));
	if (!Mesh)
	{
		if (OutError.empty())
		{
			OutError = "The automatic Preview Mesh candidate is not a Skeletal Mesh: " + CandidateFile;
		}
		return nullptr;
	}

	const USkeleton* MeshSkeleton = Mesh->GetSkeleton();
	if (MeshSkeleton != Skeleton)
	{
		if (!bUseEmbeddedFallback || !MeshSkeleton)
		{
			OutError = "The automatic Preview Mesh candidate references a different Skeleton: " + CandidateFile;
			return nullptr;
		}
		// Embedded와 메시의 Skeleton 파일이 달라도 본 구조와 바인드 포즈가 같아야 함.
		if (!Skeleton->HasSameReferencePose(MeshSkeleton->GetReferenceSkeleton(), OutError))
		{
			return nullptr;
		}
	}

	if (!Skeleton->IsCompatible(*Mesh, OutError))
	{
		return nullptr;
	}

	const auto& LODs = Mesh->GetRenderData().LODRenderData;
	if (LODs.IsEmpty() || LODs[0].BindVertices.IsEmpty() || LODs[0].Indices.IsEmpty())
	{
		OutError = "The automatic Preview Mesh candidate has no valid LOD0 geometry: " + CandidateFile;
		return nullptr;
	}

	// Mesh의 소유권은 AssetManager에 유지됨.
	return Mesh;
}

bool FAnimationSequenceEditor::PreparePreviewComponent(USkeletalMesh& InMesh, UAnimSequence* InSequence, USkeletalMeshComponent*& OutComponent, FString& OutError)
{
	OutError.clear();
	OutComponent = nullptr;
	UWorld* PreviewWorld = PreviewScene.GetWorld();
	if (!PreviewMeshComponent || !PreviewWorld)
	{
		OutError = "Preview scene is not initialized.";
		return false;
	}

	const auto& LODs = InMesh.GetRenderData().LODRenderData;
	if (LODs.IsEmpty() || LODs[0].BindVertices.IsEmpty() || LODs[0].Indices.IsEmpty())
	{
		OutError = "Preview Mesh has no valid LOD0 geometry.";
		return false;
	}

	if (InSequence)
	{
		const UAnimDataModel* Model = InSequence->GetDataModel();
		const USkeleton* Skeleton = InSequence->GetSkeleton();
		const float Length = InSequence->GetPlayLength();
		if (!Model || Model->GetSampleTimes().IsEmpty() || !Skeleton || !std::isfinite(Length) || Length < 0.0f)
		{
			OutError = "Animation Sequence data or Skeleton is unavailable.";
			return false;
		}

		if (!Skeleton->IsCompatible(InMesh, OutError))
		{
			return false;
		}
	}

	// 기존 Preview를 변경하기 전에 현재 설정을 읽음.
	const float PreviousRate = PreviewMeshComponent->GetPlayRate();
	const bool bPreviousLooping = PreviewMeshComponent->IsLooping();
	USkeletalMeshComponent* Candidate = Cast<USkeletalMeshComponent>(PreviewScene.AddComponent(USkeletalMeshComponent::StaticClass()));
	if (!Candidate)
	{
		OutError = "Could not create the preview Component.";
		return false;
	}

	Candidate->SetOnlyAllowAutonomousTickPose(true);
	Candidate->SetRootMotionMode(ERootMotionMode::NoRootMotionExtraction);
	Candidate->SetPlayRate(std::isfinite(PreviousRate) ? PreviousRate : 1.0f);
	Candidate->SetLooping(bPreviousLooping);
	Candidate->SetSkeletalMesh(&InMesh);

	if (InSequence)
	{
		const bool bModeReady = Candidate->SetAnimationMode(EAnimationMode::AnimationSingleNode, OutError);
		if (!bModeReady || !Candidate->SetAnimation(InSequence, OutError))
		{
			if (OutError.empty())
			{
				OutError = "Could not bind the Animation Sequence.";
			}

			// AddComponent()가 만든 전용 Actor를 제거하여 실패한 후보를 정리함.
			PreviewWorld->DestroyActor(Candidate->GetOwner());
			return false;
		}

		// 연결한 새 Sequence는 0초에서 Pause 상태로 시작함.
		Candidate->Stop();
		Candidate->SetPosition(0.0f);
	}

	// SetPosition()의 Evaluate 결과 또는 Sequence 없는 Bind Pose를 반영함.
	Candidate->RefreshBoneTransformsNow();
	OutComponent = Candidate;
	return true;
}

bool FAnimationSequenceEditor::ReplacePreviewComponent(USkeletalMeshComponent& InComponent, UAnimSequence* InSequence, FString& OutError)
{
	OutError.clear();
	UWorld* PreviewWorld = PreviewScene.GetWorld();
	if (!PreviewWorld || !PreviewMeshComponent)
	{
		OutError = "Preview scene is not available for Component replacement.";
		if (PreviewWorld)
		{
			PreviewWorld->DestroyActor(InComponent.GetOwner());
		}
		return false;
	}

	// 이 함수에는 별도로 준비한 Candidate만 전달함.
	if (PreviewMeshComponent == &InComponent)
	{
		OutError = "The replacement Component must differ from the current Component.";
		return false;
	}

	USkeletalMeshComponent* PreviousComponent = PreviewMeshComponent;
	if (!PreviewWorld->DestroyActor(PreviousComponent->GetOwner()))
	{
		PreviewWorld->DestroyActor(InComponent.GetOwner());
		OutError = "Could not release the previous preview Actor.";
		return false;
	}

	// 기존 Component가 삭제된 이후에는 PreviousComponent에 접근하지 않음.
	// 교체가 확정됐으므로 드래그만 취소하고 같은 Sequence의 선택은 유지함.
	EndNotifyDrag();

	PreviewMeshComponent = &InComponent;
	BindPreviewNotifyReceiver(InComponent);
	SetCurrentSequenceReference(InSequence);
	EndScrubbing();

	// 이전 메시의 본 Details는 비우고 Notify Details는 유지함.
	SelectBone(-1);
	BuildBoneHierarchy();
	CameraInput = {};
	bFocusPreviewMeshRequested = true;
	return true;
}

bool FAnimationSequenceEditor::SetPreviewMesh(USkeletalMesh* InMesh, FString& OutError)
{
	OutError.clear();
	if (!PreviewMeshComponent || !PreviewScene.GetWorld())
	{
		OutError = "Preview scene is not initialized.";
		return false;
	}

	if (!InMesh)
	{
		// 명시적인 Clear는 기존대로 적용하며 자동으로 다시 연결하지 않음.
		if (!PreviewMeshComponent->SetAnimation(nullptr, OutError))
		{
			return false;
		}

		EndScrubbing();
		// 메시만 해제하므로 Notify 선택은 유지하고 드래그만 취소함.
		EndNotifyDrag();
		PreviewMeshComponent->SetSkeletalMesh(nullptr);
		SelectBone(-1);
		BuildBoneHierarchy();
		CameraInput = {};
		bFocusPreviewMeshRequested = false;

		return true;
	}

	USkeletalMeshComponent* Candidate = nullptr;
	if (!PreparePreviewComponent(*InMesh, Sequence, Candidate, OutError))
	{
		return false;
	}

	// 현재 Sequence와 준비된 새 Mesh를 함께 확정함.
	return ReplacePreviewComponent(*Candidate, Sequence, OutError);
}

USkeletalMesh* FAnimationSequenceEditor::GetPreviewMesh() const
{
	return PreviewMeshComponent ? PreviewMeshComponent->GetSkeletalMesh() : nullptr;
}

const TArray<FMeshBoneInfo>& FAnimationSequenceEditor::GetPreviewBones() const
{
	// Component의 GetBones()와 같은 타입의 빈 배열로 참조 반환을 유지함.
	static const TArray<FMeshBoneInfo> Empty{};
	return PreviewMeshComponent ? PreviewMeshComponent->GetBones() : Empty;
}

void FAnimationSequenceEditor::BuildBoneHierarchy()
{
	RootBoneIndices.Reset();
	BoneChildren.Reset();
	const TArray<FMeshBoneInfo>& Bones = GetPreviewBones();
	BoneChildren.SetNum(Bones.Num());

	for (int32 BoneIndex = 0; BoneIndex < Bones.Num(); ++BoneIndex)
	{
		const int32 ParentIndex = Bones[BoneIndex].ParentIndex;
		// 기존 메시의 부모 우선 규칙을 사용하여 UI 계층의 순환을 방지함.
		if (ParentIndex >= 0 && ParentIndex < BoneIndex)
		{
			BoneChildren[ParentIndex].Add(BoneIndex);
		}
		else
		{
			// 루트 또는 잘못된 부모를 가진 본도 트리에서 확인할 수 있게 함.
			RootBoneIndices.Add(BoneIndex);
		}
	}
}

const TArray<int32>& FAnimationSequenceEditor::GetChildBoneIndices(int32 BoneIndex) const
{
	static const TArray<int32> Empty{};
	return BoneChildren.IsValidIndex(BoneIndex) ? BoneChildren[BoneIndex] : Empty;
}

void FAnimationSequenceEditor::SelectBone(int32 BoneIndex)
{
	// 종료 중에는 새로운 선택을 받지 않음.
	if (IsCloseRequested())
	{
		return;
	}

	// 현재 Preview Mesh에 존재하는 본만 선택함.
	SelectedBoneIndex = GetPreviewBones().IsValidIndex(BoneIndex) ? BoneIndex : -1;

	if (SelectedBoneIndex >= 0)
	{
		// 실제 본 클릭은 Notify 선택과 드래그를 정리하고
		// Details의 표시 대상을 본으로 전환함.
		NotifyEditState.SelectBoneDetails();
	}
	else if (NotifyEditState.GetDetailsTarget() == EAnimationDetailsTarget::Bone)
	{
		// 본 Details를 표시하던 중 본 선택이 해제되면
		// 표시 대상도 비움. 이 상태에는 Notify 선택이 없음.
		NotifyEditState.Reset();
	}

	// Notify Details를 표시 중인 상태에서 본만 해제하면
	// 기존 Notify 선택과 입력값은 그대로 유지함.
}

// Sequence의 재생 가능 여부와 무관하게 Preview Mesh의 가중치 표시 대상을 조회함.
int32 FAnimationSequenceEditor::GetBoneWeightHeatmapBoneIndex() const
{
	// 실제 프리뷰 컴포넌트에 연결된 메시를 가져옴.
	const USkeletalMesh* Mesh = GetPreviewMesh();
	if (!bShowBoneWeight || !Mesh)
	{
		return -1;
	}

	// 가중치가 속한 메시를 기준으로 기존 선택 본을 확인함.
	if (SelectedBoneIndex < 0 || SelectedBoneIndex >= Mesh->GetNumBones())
	{
		return -1;
	}

	return SelectedBoneIndex;
}

// 프리뷰 렌더 직전에 현재 Preview Mesh의 가중치를 준비함.
void FAnimationSequenceEditor::UpdateBoneWeightHeatmapData()
{
	const int32 BoneIndex = GetBoneWeightHeatmapBoneIndex();

	// 가중치는 Sequence가 아니라 현재 Preview Mesh에서 가져옴.
	// 재생·스크럽으로 포즈만 바뀌면 기존 가중치 데이터를 재사용함.
	BoneWeightHeatmapData.Update(GetPreviewMesh(), BoneIndex, 0);
}

const FBoneWeightHeatmapData& FAnimationSequenceEditor::GetBoneWeightHeatmapData() const
{
	// 현재 Preview Mesh에 대해 준비한 데이터를 제공함.
	return BoneWeightHeatmapData;
}

bool FAnimationSequenceEditor::GetSelectedBoneLocalTransform(FTransform& OutTransform) const
{
	if (!PreviewMeshComponent || !GetPreviewBones().IsValidIndex(SelectedBoneIndex))
	{
		return false;
	}

	// 바인드 포즈의 복사본이 아닌 컴포넌트의 현재 부모 기준 Transform을 반환함.
	OutTransform = PreviewMeshComponent->GetBoneLocalTransform(SelectedBoneIndex);
	return true;
}

void FAnimationSequenceEditor::OnRenderLine(FLineBatcher& LineBatcher)
{
	if (!bShowBoneVisualizer || !PreviewMeshComponent || !GetPreviewMesh())
	{
		return;
	}

	const TArray<FMeshBoneInfo>& Bones = GetPreviewBones();
	// 월드 Bounds에 비례하여 관절 크기를 정하고 최소 반지름을 보장함.
	const FBox Bounds = PreviewMeshComponent->CalcBounds();
	const float JointRadius = std::max((Bounds.Max - Bounds.Min).Size() * 0.0025f, 0.01f);

	for (int32 BoneIndex = 0; BoneIndex < Bones.Num(); ++BoneIndex)
	{
		const FVector Position = PreviewMeshComponent->GetBoneWorldMatrix(BoneIndex).TransformPosition(FVector::ZeroVector);
		const FVector4 Color = BoneIndex == SelectedBoneIndex ? FVector4(1.0f, 0.8f, 0.05f, 1.0f) : BoneVisualizerColor;
		LineBatcher.AddSphere(Position, JointRadius, Color, 8);

		const int32 ParentIndex = Bones[BoneIndex].ParentIndex;
		if (ParentIndex >= 0 && ParentIndex < BoneIndex)
		{
			const FVector ParentPosition = PreviewMeshComponent->GetBoneWorldMatrix(ParentIndex).TransformPosition(FVector::ZeroVector);
			// 선택한 본의 관절과 부모로 이어지는 연결선을 같은 색으로 강조함.
			LineBatcher.AddLine(ParentPosition, Position, Color);
		}
	}
}

void FAnimationSequenceEditor::FocusPreviewMesh()
{
	if (!ViewportClient || !PreviewMeshComponent || !GetPreviewMesh())
	{
		return;
	}

	// 컴포넌트의 월드 변환까지 반영된 Bounds를 기존 카메라 API에 전달함.
	const FBox Box = PreviewMeshComponent->CalcBounds();
	FBoxSphereBounds Bounds = {};
	Bounds.Origin = (Box.Min + Box.Max) * 0.5f;
	Bounds.BoxExtent = (Box.Max - Box.Min) * 0.5f;
	Bounds.SphereRadius = Bounds.BoxExtent.Size();
	ViewportClient->FocusOnBounds(Bounds);
}
