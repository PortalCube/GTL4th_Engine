#pragma once

#include "AnimationSequenceEditorPanel.h"

// 프리뷰 메시의 본 계층을 표시하고 선택을 Viewer에 전달함.
class FAnimationSkeletonTreePanel : public FAnimationSequenceEditorPanel
{
public:
	explicit FAnimationSkeletonTreePanel(FAnimationSequenceEditor& InEditor);

protected:
	void DrawContent() override;

private:
	// 자식 본을 재귀적으로 그리는 함수에는 Recursive 접미사를 사용함.
	void DrawBoneRecursive(int32 BoneIndex);
};
