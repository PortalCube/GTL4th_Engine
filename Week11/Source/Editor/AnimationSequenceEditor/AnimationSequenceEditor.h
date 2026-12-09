#pragma once

#include "Editor/AssetEditor/AssetEditor.h"
#include "AnimationNotifyEditState.h"
#include "Animation/AnimNotifies/AnimNotifyContext.h"
#include "Animation/AnimationTypes.h"
#include "Editor/Rendering/BoneWeightHeatmapData.h"
#include "Editor/Rendering/BoneWeightHeatmapRenderer.h"
#include "Camera/ViewportCameraMovement.h"
#include "Containers/Array.h"
#include "Math/Vector4.h"
#include <algorithm>

class UAnimSequence;
class USkeletalMesh;
class USkeletalMeshComponent;
struct FMeshBoneInfo;
struct FTransform;
struct FSceneView;

// 기존 AssetEditor의 수명 관리와 PreviewScene을 사용하는 Sequence Viewer임.
class FAnimationSequenceEditor : public FAssetEditor
{
public:
	// 시퀀스 없이 메시의 바인드 포즈를 확인하는 테스트에도 사용됨.
	FAnimationSequenceEditor(UEditorEngine& InEditorEngine, FEditorManager& InEditorManager, const FString& InAssetPath);
	FAnimationSequenceEditor(UEditorEngine& InEditorEngine, FEditorManager& InEditorManager, const FString& InAssetPath, UAnimSequence& InSequence);

	void Tick(float DeltaTime) override;
	void OnRenderPreview() override;
	void OnRenderLine(class FLineBatcher& LineBatcher) override;

	const char* GetEditorTypeName() const override { return "AnimationSequence"; }
	UAnimSequence* GetSequence() const { return Sequence; }

	// 현재 Sequence 경로와 Viewer 자체의 고정 식별자를 분리함.
	const FString& GetViewerId() const { return ViewerId; }
	FString GetCurrentSequencePath() const;
	const FString& GetSequenceSwitchError() const { return SequenceSwitchError; }
	const FString& GetSequenceSaveError() const { return SequenceSaveError; }

	// 저장과 교체 요청은 UI 렌더링이 끝난 뒤 처리함.
	void RequestSequenceSave();
	void RequestPreviewSequence(const FString& AssetPath);
	void ProcessPendingSequenceActions();

	void SetViewportState(uint32 Width, uint32 Height, const FViewportCameraInput& Input);
	// nullptr은 메시 해제이며, 검사 실패 시 기존 메시가 유지됨.
	bool SetPreviewMesh(USkeletalMesh* InMesh, FString& OutError);
	USkeletalMesh* GetPreviewMesh() const;
	void RequestFocusPreviewMesh() { bFocusPreviewMeshRequested = true; }

	// 본 정보는 프리뷰 컴포넌트에서 참조하고, 계층과 선택 상태만 Viewer에서 관리함.
	const TArray<FMeshBoneInfo>& GetPreviewBones() const;
	const TArray<int32>& GetRootBoneIndices() const { return RootBoneIndices; }
	const TArray<int32>& GetChildBoneIndices(int32 BoneIndex) const;
	void SelectBone(int32 BoneIndex);
	int32 GetSelectedBoneIndex() const { return SelectedBoneIndex; }

	// Timeline과 Details에 읽기 전용 편집 상태를 제공함.
	const FAnimationNotifyEditState& GetNotifyEditState() const { return NotifyEditState; }
	const TArray<FAnimNotifyContext>& GetPreviewNotifyHistory() const { return PreviewNotifyHistory; }

	// 현재 Sequence에서 ID를 찾아 값을 복사함.
	// 배열 변경으로 무효화될 수 있는 포인터는 반환하지 않음.
	bool TryGetNotifyEvent(uint32 EventId, FAnimNotifyEvent& OutEvent) const;

	// 실제 자산에서 찾은 이벤트로 선택과 Details를 갱신함.
	// 기존 본 선택은 유지하여 Heatmap 표시가 바뀌지 않게 함.
	bool SelectNotify(uint32 EventId);

	// Notify 선택과 관련된 임시 편집 상태를 정리함.
	void ClearNotifySelection();

	// 입력 복사본만 갱신하며 자산 반영은 UpdateSelectedNotify에서 수행함.
	bool UpdateNotifyDraft(const FAnimNotifyEvent& Event);

	// 자산에서 원본을 조회하고 드래그 시작 상태를 준비함.
	// 시작에 성공하면 재생과 스크럽을 멈춰 편집 대상을 고정함.
	bool BeginNotifyDrag(uint32 EventId, EAnimationNotifyDragMode Mode, float MouseX);

	// 선택한 이벤트의 드래그 표시값만 갱신함.
	bool UpdateNotifyDragPreview(const FAnimNotifyEvent& Event);

	// 자산 반영 또는 취소 처리가 끝난 드래그 정보를 정리함.
	void EndNotifyDrag();

	// Sequence 데이터와 PIE 상태를 확인함. 메시 유무와는 분리함.
	bool CanEditNotifies() const;

	// 현재 Sequence의 공유 Dirty 상태를 조회함.
	bool IsNotifyAssetDirty() const;

	// Sequence 자산의 Root Motion 설정을 바꿈. Notify와 같은 자산별 Dirty로 기록하고 File > Save에서 함께 저장함.
	// PIE 중이거나 Sequence가 없으면 false.
	bool SetSequenceRootMotionEnabled(bool bEnabled);
	bool SetSequenceRootMotionRootLock(ERootMotionRootLock Lock);

	// 자산에 추가하고 반환된 EventId를 선택함.
	bool AddNotify(FAnimNotifyEvent Event);

	// 선택한 이벤트를 수정함. 값이 같으면 자산 변경을 생략함.
	bool UpdateSelectedNotify(const FAnimNotifyEvent& Event);

	// Details 입력을 시작한 원본과 비교하여 수정함.
	bool UpdateSelectedNotify(const FAnimNotifyEvent& Event, const FAnimNotifyEvent& ExpectedEvent);

	// 선택 EventId로 삭제하고 성공하면 선택을 해제함.
	bool DeleteSelectedNotify();

	// 드래그 원본과 현재 자산을 비교한 뒤 임시 결과를 확정함.
	bool CommitNotifyDrag();

	// 이 Viewer에서 사용자가 설정한 Heatmap 표시 여부를 반환함.
	// 실제 표시할 메시와 본이 유효한지는 별도로 확인함.
	bool IsBoneWeightHeatmapEnabled() const
	{
		return bShowBoneWeight;
	}

	// 표시 설정만 변경하고 기존 Sequence와 본 선택, 재생 상태는 유지함.
	void SetBoneWeightHeatmapEnabled(bool bEnabled)
	{
		bShowBoneWeight = bEnabled;
	}

	// 현재 Preview Mesh와 선택 본을 검증하여 표시할 본을 반환함.
	// 표시 대상이 없으면 -1을 반환함.
	int32 GetBoneWeightHeatmapBoneIndex() const;

	// 현재 Preview Mesh에 대해 준비한 데이터를 복사 없이 제공함.
	const FBoneWeightHeatmapData& GetBoneWeightHeatmapData() const;

	// 현재 Preview Mesh의 Heatmap을 전달받은 카메라 기준으로 그림.
	bool RenderBoneWeightHeatmap(const FSceneView& View);

	bool GetSelectedBoneLocalTransform(FTransform& OutTransform) const;

	float GetCameraSpeed() const { return CameraSpeed; }
	void SetCameraSpeed(float InCameraSpeed)
	{
		// 패널 이외의 호출에서도 허용 범위를 유지함.
		CameraSpeed = std::clamp(InCameraSpeed, 1.0f, 150.0f);
	}

	bool IsBoneVisualizerVisible() const { return bShowBoneVisualizer; }
	void SetBoneVisualizerVisible(bool bInVisible) { bShowBoneVisualizer = bInVisible; }
	const FVector4& GetBoneVisualizerColor() const { return BoneVisualizerColor; }
	void SetBoneVisualizerColor(const FVector4& InColor) { BoneVisualizerColor = InColor; }

	// A의 DataModel 가용 여부와 B의 Playback 연결 여부를 구분함.
	bool HasSequenceData() const;
	bool CanControlPlayback() const;
	bool IsPreviewPlaying() const;
	float GetPlaybackTime() const;
	float GetPlaybackLength() const;
	float GetPlaybackRate() const;
	bool IsPlaybackLooping() const;
	int32 GetCurrentFrameIndex() const;
	int32 GetPlaybackFrameCount() const;

	// 실제 Component API를 통해 Playback을 제어하고 Pose를 갱신함.
	void PlayPreview();
	void PausePreview();
	void SeekPlayback(float Time);
	void JumpToStart();
	void JumpToEnd();
	void StepPreviewFrame(int32 Direction);
	void SetPlaybackRate(float Rate);
	void SetPlaybackLooping(bool bLooping);
	void BeginScrubbing();
	void EndScrubbing();
	bool IsScrubbing() const { return bIsScrubbing; }

protected:
	TUniquePtr<IEditorTab> CreateTab() override;
	bool InitializeResources() override;
	void ShutdownResources() override;

private:
	// Sequence가 아닌 실제 Preview Mesh를 기준으로 가중치를 갱신함.
	void UpdateBoneWeightHeatmapData();

	void FocusPreviewMesh();
	void BuildBoneHierarchy();
	void UpdatePreviewAnimation(float DeltaTime);
	void BindPreviewNotifyReceiver(USkeletalMeshComponent& Component);
	void RecordPreviewNotify(const FAnimNotifyContext& Context);
	bool SetPreviewSequence(UAnimSequence& InSequence, FString& OutError);

	// 다른 Sequence로 교체가 확정됐을 때만 편집 상태를 초기화함.
	// 같은 Sequence의 메시만 바꾸는 경우에는 Notify 선택을 유지함.
	void SetCurrentSequenceReference(UAnimSequence* InSequence);

	// 다른 편집 경로에서 선택 이벤트가 삭제됐는지 확인함.
	// 유효한 선택의 입력 복사본은 매 프레임 덮어쓰지 않음.
	void SynchronizeNotifySelection();

	// 편집 가능 여부를 확인하고 프리뷰 재생과 스크럽을 멈춤.
	bool PrepareNotifyEdit();

	// 변경 여부와 드래그 중 외부 수정 여부를 비교함.
	bool AreNotifyEventsEqual(const FAnimNotifyEvent& Left, const FAnimNotifyEvent& Right) const;

	// 예상 원본과 현재 값이 일치할 때만 수정하고 선택을 갱신함.
	bool ApplyNotifyUpdate(const FAnimNotifyEvent& Event, const FAnimNotifyEvent& ExpectedEvent);

	// 성공한 자산 변경을 공유 편집 세션에 기록함.
	void MarkNotifyAssetDirty();
	bool SaveNotifyChanges(FString& OutError);

	// Skeleton 경로 기반 Mesh 조회와 Candidate 준비·교체에 사용됨.
	USkeletalMesh* FindPreviewMeshForSequence(const UAnimSequence& InSequence, FString& OutError) const;
	bool PreparePreviewComponent(USkeletalMesh& InMesh, UAnimSequence* InSequence, USkeletalMeshComponent*& OutComponent, FString& OutError);
	bool ReplacePreviewComponent(USkeletalMeshComponent& InComponent, UAnimSequence* InSequence, FString& OutError);

private:
	// 본 배열의 인덱스를 사용하여 원본 FMeshBoneInfo의 복사 없이 계층을 구성함.
	TArray<int32> RootBoneIndices;
	TArray<TArray<int32>> BoneChildren;
	int32 SelectedBoneIndex = -1;

	// 선택과 드래그는 자산이 아닌 각 Viewer에 속함.
	// 자산별 Dirty 상태와 분리하여 창 사이의 입력 간섭을 방지함.
	FAnimationNotifyEditState NotifyEditState;
	TArray<FAnimNotifyContext> PreviewNotifyHistory;

	// Sequence 자산에는 저장하지 않고 Viewer마다 독립적으로 관리함.
	bool bShowBoneWeight = false;

	// 다른 Viewer와 공유하지 않는 전용 가중치 데이터임.
	FBoneWeightHeatmapData BoneWeightHeatmapData;

	// 다른 Viewer와 독립적으로 관리하는 전용 렌더러임.
	FBoneWeightHeatmapRenderer BoneWeightHeatmapRenderer;

	float CameraSpeed = 5.0f;
	bool bShowBoneVisualizer = true;
	FVector4 BoneVisualizerColor = FVector4(0.9f, 0.9f, 0.9f, 1.0f);
	bool bIsScrubbing = false;

	// 현재 Animation 경로가 바뀌어도 Window와 Docking 식별자는 유지함.
	FString ViewerId;

	// UI 렌더링이 끝난 뒤 처리할 경로와 사용자에게 표시할 실패 이유임.
	FString PendingSequencePath;
	FString SequenceSwitchError;
	FString SequenceSaveError;
	bool bSequenceSavePending = false;

	// AssetManager가 관리하는 Asset을 참조하며 직접 삭제하지 않음.
	UAnimSequence* Sequence = nullptr;
	// PreviewScene의 월드가 소유하는 컴포넌트를 참조함.
	USkeletalMeshComponent* PreviewMeshComponent = nullptr;
	FViewportCameraInput CameraInput = {};
	uint32 ViewportWidth = 0;
	uint32 ViewportHeight = 0;
	bool bViewportVisible = false;
	bool bFocusPreviewMeshRequested = false;
};
