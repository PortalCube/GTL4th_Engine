#include "EnginePCH.h"
#include "Editor/AssetEditor/EditorManager.h"
#include "Editor/StaticMeshEditor/StaticMeshEditor.h"
#include "Editor/SkeletalMeshEditor/SkeletalMeshEditor.h"
#include "Editor/AnimationSequenceEditor/AnimationSequenceEditor.h"
#include "Editor/AnimationSequenceEditor/AnimationSequenceViewerTest.h"
#include "Asset/AssetManager.h"
#include "Asset/AssetUtils.h"
#include "Asset/FbxImporter/FbxMeshBake.h"
#include "Animation/AnimSequence.h"
#include "Render/Mesh.h"
#include "Render/SkeletalMesh.h"
#include <filesystem>
#include <cstring>

static FString GetManagedEditorAssetPath(const FAssetEditor& Editor)
{
	if (std::strcmp(Editor.GetEditorTypeName(), "AnimationSequence") == 0)
	{
		const auto& SequenceEditor = static_cast<const FAnimationSequenceEditor&>(Editor);
		return SequenceEditor.GetCurrentSequencePath();
	}
	return Editor.GetAssetPath();
}

FEditorManager::FEditorManager(UEditorEngine& InEditorEngine)
	: EditorEngine(InEditorEngine)
	, LevelEditorTab(MakeUnique<FLevelEditorTab>())
{
	TabContainer.AddTab(LevelEditorTab.get());
}

void FEditorManager::OpenEditor(const FString& AssetPath)
{
	if (bShuttingDown)
	{
		return;
	}

	const FString Path = FAssetUtils::GetAssetKey(AssetPath);
	if (Path.empty())
	{
		HTR_LOG(Warning, "Cannot open an editor for an empty or invalid asset path.");
		return;
	}

	PendingOpens.Add(Path);
}

FAssetEditor* FEditorManager::FindEditor(const FString& Path) const
{
	const FString AssetKey = FAssetUtils::GetAssetKey(Path);
	if (AssetKey.empty())
	{
		return nullptr;
	}

	for (const auto& Editor : Editors)
	{
		if (!Editor->IsCloseRequested() && GetManagedEditorAssetPath(*Editor) == AssetKey)
		{
			return Editor.get();
		}
	}
	return nullptr;
}

void FEditorManager::CreateEditor(const FString& AssetPath)
{
	// 테스트 요청도 현재 Sequence의 실제 경로를 기준으로 기존 Viewer를 찾음.
	const bool bTestRequest = AssetPath == AnimationSequenceViewerTest::AssetKey;
	const FString LookupPath = bTestRequest ? FAssetUtils::GetAssetKey(AnimationSequenceViewerTest::SequencePath) : AssetPath;
	if (FAssetEditor* Existing = FindEditor(LookupPath))
	{
		Existing->Activate();
		return;
	}

	// 테스트 Viewer도 기존 관리 배열과 지연 생성 경로를 사용함.
	if (AssetPath == AnimationSequenceViewerTest::AssetKey)
	{
		FString Error;
		USkeletalMesh* Mesh = Cast<USkeletalMesh>(UAssetManager::LoadFbxMesh(AnimationSequenceViewerTest::MeshPath, Error));
		if (!Mesh)
		{
			if (Error.empty())
			{
				Error = "The test Asset is not a skeletal mesh.";
			}
			HTR_LOG(Warning, "Failed to load Animation Sequence Viewer test mesh: {}", Error);
			return;
		}

		// 기존 AssetManager에서 실제 Sequence를 로드하여 Viewer에 전달함.
		UAnimSequence* Sequence = UAssetManager::GetAssetByPath<UAnimSequence>(AnimationSequenceViewerTest::SequencePath);
		if (!Sequence)
		{
			HTR_LOG(Warning, "Failed to load Animation Sequence Viewer test Sequence: {}", AnimationSequenceViewerTest::SequencePath);
			return;
		}
		auto Viewer = MakeUnique<FAnimationSequenceEditor>(EditorEngine, *this, AssetPath, *Sequence);
		if (!Viewer->Initialize())
		{
			HTR_LOG(Warning, "Failed to initialize Animation Sequence Viewer test.");
			return;
		}
		if (!Viewer->SetPreviewMesh(Mesh, Error))
		{
			Viewer->Shutdown();
			HTR_LOG(Warning, "Failed to connect Animation Sequence Viewer test mesh: {}", Error);
			return;
		}

		Editors.Add(std::move(Viewer));
		return;
	}

	// 애셋을 불러온다
	URenderAsset* Asset = UAssetManager::GetAssetByPath<URenderAsset>(AssetPath);
	
	// AssetPath가 제각각인 경우가 있으므로, 실패해도 여러가지 Key로 재시도한다.
	const FString FilePath = FAssetUtils::ResolveAssetFilePath(AssetPath);
	if (!Asset && !FilePath.empty())
	{
		// 프로젝트 상대 경로로 시도
		const auto ProjectPathBytes = std::filesystem::path(std::u8string(FilePath.begin(), FilePath.end()))
			.lexically_relative(std::filesystem::current_path()).generic_u8string();
		const FString ProjectPath(ProjectPathBytes.begin(), ProjectPathBytes.end());
		Asset = UAssetManager::GetAssetByPath<URenderAsset>(ProjectPath);
		
		if (!Asset)
		{
			// 절대 경로로 시도
			Asset = UAssetManager::GetAssetByPath<URenderAsset>(FilePath);
		}
	}
	
	// obj 파일은 AssetManager에 등록되지 않으므로 직접 로드
	if (!Asset && std::filesystem::path(std::u8string(AssetPath.begin(), AssetPath.end())).extension() == ".obj")
	{
		Asset = UAssetManager::LoadObjStaticMesh(FilePath);
	}

	// 베이크된 FBX는 파일에 기록된 실제 메시 타입으로 로드합니다.
	if (!Asset && FFbxMeshBake::IsBakedPath(FilePath))
	{
		FString Error;
		Asset = UAssetManager::LoadFbxMesh(FilePath, Error);
		if (!Asset)
		{
			HTR_LOG(Warning, "Failed to load mesh preview: {} ({})", AssetPath, Error);
			return;
		}
	}

	if (!Asset)
	{
		HTR_LOG(Warning, "Asset is not loaded or could not be loaded: {}", AssetPath.c_str());
		return;
	}


	// 로드된 Asset의 실제 타입에 맞는 Editor를 생성함.
	TUniquePtr<FAssetEditor> Editor = nullptr;

	if (Asset->IsA<UAnimSequence>())
	{
		UAnimSequence* SequenceAsset = Cast<UAnimSequence>(Asset);
		auto SequenceEditor = MakeUnique<FAnimationSequenceEditor>(EditorEngine, *this, AssetPath, *SequenceAsset);

		// Viewer의 기존 검사 함수를 사용하여 Sequence 데이터와 Skeleton을 확인함.
		// 아직 Initialize() 전이므로 실패 시 PreviewScene이나 Tab이 생성되지 않음.
		if (!SequenceEditor->HasSequenceData() || !SequenceAsset->GetSkeleton())
		{
			HTR_LOG(Warning, "Cannot open animation sequence with unavailable data or Skeleton: {}", AssetPath.c_str());
			return;
		}

		// Sequence는 AssetManager가 소유하며 Viewer는 참조만 유지함.
		Editor = std::move(SequenceEditor);
	}
	else if (Asset->IsA<UStaticMesh>())
	{
		UStaticMesh* MeshAsset = Cast<UStaticMesh>(Asset);
		Editor = MakeUnique<FStaticMeshEditor>(EditorEngine, *this, AssetPath, *MeshAsset);
	}
	else if (Asset->IsA<USkeletalMesh>())
	{
		USkeletalMesh* MeshAsset = Cast<USkeletalMesh>(Asset);
		Editor = MakeUnique<FSkeletalMeshEditor>(EditorEngine, *this, AssetPath, *MeshAsset);
	}

	if (!Editor)
	{
		HTR_LOG(Warning, "Unsupported asset editor type: {}", AssetPath.c_str());
		return;
	}

	// Sequence Viewer는 Preview Mesh 없이도 Asset 정보와 Browser를 표시할 수 있음.
	if (!Editor->Initialize())
	{
		Editor->Shutdown();
		HTR_LOG(Warning, "Asset editor initialization failed: {}", AssetPath.c_str());
		return;
	}

	Editors.Add(std::move(Editor));
	HTR_LOG(Info, "Opened asset editor: {}", AssetPath.c_str());
}

void FEditorManager::Tick(float DeltaTime)
{
	if (bShuttingDown)
	{
		return;
	}

	LevelEditorTab->Tick(DeltaTime);

	for (auto& Editor : Editors)
	{
		if (!Editor->IsCloseRequested())
		{
			Editor->Tick(DeltaTime);
		}
	}
}

void FEditorManager::RenderPreview()
{
	for (auto& Editor : Editors)
	{
		if (!Editor->IsCloseRequested())
		{
			Editor->OnRenderPreview();
		}
	}
}

void FEditorManager::LateTick()
{
	if (bShuttingDown)
	{
		return;
	}

	// 모든 ImGui Window 렌더링이 끝난 시점에 닫힌 Editor를 정리함.
	for (int32 Index = Editors.Num() - 1; Index >= 0; --Index)
	{
		if (Editors[Index]->IsCloseRequested())
		{
			HTR_LOG(Info, "Closed asset editor: {}", GetManagedEditorAssetPath(*Editors[Index]));
			Editors[Index]->Shutdown();
			Editors.RemoveAt(Index);
		}
	}

	// 새 Editor를 열기 전에 현재 Viewer의 저장과 교체 요청을 처리함.
	for (auto& Editor : Editors)
	{
		if (std::strcmp(Editor->GetEditorTypeName(), "AnimationSequence") == 0)
		{
			auto* SequenceEditor = static_cast<FAnimationSequenceEditor*>(Editor.get());
			SequenceEditor->ProcessPendingSequenceActions();
		}
	}

	// 기존 테스트 메뉴 요청을 유지함.
	if (AnimationSequenceViewerTest::bOpenRequested)
	{
		AnimationSequenceViewerTest::bOpenRequested = false;
		OpenEditor(AnimationSequenceViewerTest::AssetKey);
	}

	TArray<FString> Requests = std::move(PendingOpens);
	PendingOpens = {};
	for (const FString& Path : Requests)
	{
		CreateEditor(Path);
	}
}

void FEditorManager::Shutdown()
{
	if (bShuttingDown)
	{
		return;
	}

	bShuttingDown = true;
	AnimationSequenceViewerTest::bOpenRequested = false;
	
	PendingOpens.Empty();

	for (auto& Editor : Editors)
	{
		Editor->Shutdown();
	}
	Editors.Empty();

	TabContainer.RemoveTab(LevelEditorTab.get());
	LevelEditorTab.reset();
}

void FEditorManager::DrawEditorUI()
{
	TabContainer.OnRender();
}
