#include "EnginePCH.h"
#include "AnimationSequenceEditor.h"
#include "Components/SkeletalMeshComponent.h"
#include "Editor/HitoriEd/EditorEngine.h"
#include "Editor/Viewports/EditorViewportClient.h"

// Preview Rendering은 별도 파일에서 관리함.
// Animation Step은 Viewer의 Tick()에서만 수행하며 여기서는 화면을 출력함.
void FAnimationSequenceEditor::OnRenderPreview()
{
	const bool bRender = bViewportVisible;
	bViewportVisible = false;
	if (!bRender || !ViewportClient || !ViewportClient->GetWorld())
	{
		return;
	}

	ViewportClient->Resize(ViewportWidth, ViewportHeight);
	if (!ViewportClient->GetViewTargets().IsValidFor(ViewportWidth, ViewportHeight))
	{
		return;
	}

	// 실제 종횡비가 확정된 뒤 포커스를 계산하여 최초 화면 잘림을 방지함.
	if (bFocusPreviewMeshRequested)
	{
		FocusPreviewMesh();
		bFocusPreviewMeshRequested = false;
	}

	// Sequence·메시 교체와 UI의 본 선택이 반영된 상태로 준비함.
	UpdateBoneWeightHeatmapData();

	// 이후 렌더 과정에서 준비된 데이터를 사용할 수 있음.
	EditorEngine.RenderAssetEditor(*this);
}

// 엔진의 프리뷰 콜백에 현재 Preview Mesh의 Heatmap 그리기를 제공함.
bool FAnimationSequenceEditor::RenderBoneWeightHeatmap(const FSceneView& View)
{
	// 현재 Preview Mesh와 선택 본이 표시 가능한 상태인지 확인함.
	if (IsCloseRequested() || !PreviewMeshComponent || GetBoneWeightHeatmapBoneIndex() < 0)
	{
		return false;
	}

	// 실제 프리뷰 카메라와 현재 포즈의 컴포넌트를 렌더러에 전달함.
	return BoneWeightHeatmapRenderer.Render(View, *PreviewMeshComponent, BoneWeightHeatmapData);
}
