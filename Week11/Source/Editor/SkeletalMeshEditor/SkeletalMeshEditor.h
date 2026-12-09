#pragma once

#include "Editor/AssetEditor/AssetEditor.h"
#include "Editor/Rendering/BoneWeightHeatmapData.h"
#include "Editor/Rendering/BoneWeightHeatmapRenderer.h"
#include "Editor/Gizmo/Gizmo.h"
#include "Editor/Viewports/EditorViewportClient.h"
#include "Camera/ViewportCameraMovement.h"
#include "Animation/AnimationTypes.h"

class UAnimSequence;
struct FSceneView;

struct FEditorBoneItem
{
	int32 BoneIndex;
	FString Name;
	
	// 자식 Bone Index 배열. 계층 구조 그릴 때 사용
	TArray<int32> ChildBoneIndices;

	// BindPose 행렬의 역행렬. Gizmo 그릴 때 사용
	FMatrix InverseBindPose;
};

struct FBoneGizmoInput
{
	// 이미지 크기에 대한 비율로 저장하여 분리 창과 렌더 타깃의 좌표를 일치시킵니다.
	FVector2 MouseUV = FVector2(0.0f, 0.0f);
	bool bHovered = false;
	bool bFocused = false;
	bool bMousePressed = false;
	bool bMouseDown = false;
	bool bCancel = false;
};

class FSkeletalMeshEditor : public FAssetEditor
{
public:
	FSkeletalMeshEditor(
		class UEditorEngine& InEditorEngine,
		class FEditorManager& InEditorManager,
		const FString& InAssetPath,
		class USkeletalMesh& InMesh
	);
	~FSkeletalMeshEditor() override;

	////////////////////////////////////////////////////////////
	// 에디터 공통 인터페이스
	////////////////////////////////////////////////////////////

	// 틱을 돌립니다.
	void Tick(float DeltaTime) override;

	// 현재 상태를 렌더링합니다.
	void OnRenderPreview() override;

	// 현재 상태에서 라인을 렌더링합니다. (Gizmo, BoneHierarchy 등)
	void OnRenderLine(class FLineBatcher& LineBatcher) override;

	////////////////////////////////////////////////////////////
	// 에디터 전용 함수
	////////////////////////////////////////////////////////////

	// 카메라를 메시에 포커싱합니다.
	void FocusMesh();

	// 프리뷰 카메라 이동 속도를 1.0~150.0 범위로 설정합니다.
	void SetCameraSpeed(float Speed) { CameraSpeed = FMath::Clamp(Speed, 1.0f, 150.0f); }

	// 본을 선택합니다. -1은 선택을 해제합니다.
	void SelectBone(int32 BoneIndex);

	// 선택한 본의 프리뷰 포즈를 부모 기준 로컬 변환으로 조회·수정합니다.
	bool GetSelectedBoneLocalTransform(FTransform& OutTransform) const;
	void SetSelectedBoneLocalTransform(const FTransform& Transform);

	// 스켈레톤의 상태를 초기화합니다.
	void ResetPose();
	void OpenPreviewAnimation();
	void StopPreviewAnimation();
	const FString& GetPreviewAnimationName() const { return PreviewAnimationName; }
	const FString& GetPreviewAnimationError() const { return PreviewAnimationError; }

	// 본의 상태를 초기화합니다.
	void ResetBone(int32 BoneIndex);

	// 본 시각화의 표시 여부를 설정합니다.
	void SetBoneVisualizerVisible(bool bVisible) { bShowBoneVisualizer = bVisible; }

	// 본 시각화의 기본 색상을 설정합니다.
	void SetBoneVisualizerColor(const FVector4& Color) { BoneVisualizerColor = Color; }

	// 뷰포트 상태를 설정합니다. (뷰포트가 보이지 않으면 입력을 무시합니다)
	void SetViewportState(uint32 Width, uint32 Height, const FViewportCameraInput& Input,
		const FBoneGizmoInput& InGizmoInput = {});

	void SetGizmoMode(EGizmoMode Mode);
	void SetGizmoSpace(EGizmoSpace Space);


	////////////////////////////////////////////////////////////
	// Getter
	////////////////////////////////////////////////////////////

	const char* GetEditorTypeName() const override { return "SkeletalMesh"; }
	USkeletalMesh* GetMesh() const { return Mesh; }
	const FGizmo* GetPreviewGizmo() const override { return BoneGizmo.GetTarget() ? &BoneGizmo : nullptr; }
	EGizmoMode GetGizmoMode() const { return BoneGizmo.GetMode(); }
	EGizmoSpace GetGizmoSpace() const { return BoneGizmo.GetSpace(); }
	bool IsGizmoDragging() const { return BoneGizmo.IsUsing(); }
	float GetCameraSpeed() const { return CameraSpeed; }

	const TArray<int32>& GetRootBoneIndices() const { return RootBoneIndices; }
	const TArray<FEditorBoneItem>& GetBoneItems() const { return BoneItems; }
	int32 GetSelectedBoneIndex() const { return SelectedBoneIndex; }

	// 사용자가 설정한 Heatmap 표시 여부를 반환함.
	// 실제 표시할 메시와 본이 유효한지는 별도로 확인함.
	bool IsBoneWeightHeatmapEnabled() const
	{
		return bShowBoneWeight;
	}

	// 표시 설정만 변경하고 기존 본 선택과 애니메이션 재생 상태는 유지함.
	void SetBoneWeightHeatmapEnabled(bool bEnabled)
	{
		bShowBoneWeight = bEnabled;
	}

	// 현재 프리뷰 메시와 선택 본을 검증하여 표시할 본을 반환함.
	// 표시 대상이 없으면 -1을 반환함.
	int32 GetBoneWeightHeatmapBoneIndex() const;

	// 렌더러가 이 Viewer에서 준비한 데이터를 복사 없이 조회할 때 사용함.
	const FBoneWeightHeatmapData& GetBoneWeightHeatmapData() const;

	// 장면 깊이가 유지되는 프리뷰 콜백에서 현재 컴포넌트의 Heatmap을 그림.
	bool RenderBoneWeightHeatmap(const FSceneView& View);

	bool IsBoneVisualizerVisible() const { return bShowBoneVisualizer; }
	const FVector4& GetBoneVisualizerColor() const { return BoneVisualizerColor; }

protected:
	// 이 에디터에 연결된 탭을 생성합니다.
	TUniquePtr<IEditorTab> CreateTab() override;

	// 리소스를 초기화합니다.
	bool InitializeResources() override;

	// 리소스를 정리합니다.
	void ShutdownResources() override;

	// UI, 에디터에서 사용할 수 있도록 BoneItems를 빌드합니다.
	void BuildBoneItems();

private:
	// 현재 프리뷰 메시와 선택 본을 데이터 준비 객체에 전달함.
	void UpdateBoneWeightHeatmapData();

	// 기즈모 조작과 본 피킹에 공통으로 필요한 뷰포트 입력 상태를 확인합니다.
	bool CanProcessViewportInput() const;

	// 현재 포즈의 본 월드 변환을 Gizmo 대상에 반영합니다.
	void SyncBoneGizmo();
	// 기즈모가 입력을 소비했으면 true를 반환합니다.
	bool UpdateBoneGizmo();
	void UpdateBonePicking();
	int32 PickBone(const FVector2& MousePosition) const;
	void ApplyBoneGizmoTransform();
	FQuat GetBoneWorldRotation(int32 BoneIndex) const;

	void TickPreviewAnimation(float DeltaTime);

	TUniquePtr<UAnimSequence> PreviewAnimation;
	FLocalPose PreviewPose;
	FString PreviewAnimationName;
	FString PreviewAnimationError;
	double PreviewAnimationTime = 0.0;

	class USkeletalMesh* Mesh = nullptr;
	class USkeletalMeshComponent* MeshComponent = nullptr;
	USceneComponent* BoneGizmoTarget = nullptr;
	FGizmo BoneGizmo;
	FBoneGizmoInput GizmoInput;
	FTransform DragStartBoneTransform;
	FMatrix DragParentInverse;
	FQuat DragParentRotation;

	FViewportCameraInput CameraInput;
	float CameraSpeed = 5.0f;

	uint32 ViewportWidth = 0;
	uint32 ViewportHeight = 0;

	TArray<FEditorBoneItem> BoneItems;
	TArray<int32> RootBoneIndices;
	int32 SelectedBoneIndex = -1;

	// Viewer마다 독립적으로 관리하며 자산에는 저장하지 않는 표시 설정임.
	bool bShowBoneWeight = false;

	// 이 Viewer만 사용하는 CPU 가중치 배열과 GPU 버퍼임.
	FBoneWeightHeatmapData BoneWeightHeatmapData;

	// 이 Viewer의 표시 수명에 맞춰 전용 렌더 리소스를 관리함.
	FBoneWeightHeatmapRenderer BoneWeightHeatmapRenderer;

	FBox MeshBox;
	float BoneSphereSize = 0.0f;
	FVector4 BoneVisualizerColor = FVector4(0.0f, 0.0f, 0.0f, 1.0f);

	bool bShowBoneVisualizer = true;
	bool bViewportVisible = false;
	bool bInitialFocusPending = true;
};
