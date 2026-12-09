#pragma once

#include "AnimationSequenceEditorPanel.h"

class UAnimSequence;

// Animation Sequence와 프리뷰 메시의 Asset 정보를 표시함.
// Sequence 자산 설정(Root Motion)은 여기서 편집하고 File > Save로 저장함.
class FAnimationAssetDetailsPanel : public FAnimationSequenceEditorPanel
{
public:
	explicit FAnimationAssetDetailsPanel(FAnimationSequenceEditor& InEditor);

protected:
	void DrawContent() override;

private:
	void DrawRootMotionSettings(const UAnimSequence& Sequence);
};
