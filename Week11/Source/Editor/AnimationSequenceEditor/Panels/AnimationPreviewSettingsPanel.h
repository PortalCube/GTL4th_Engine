#pragma once

#include "AnimationSequenceEditorPanel.h"

// 카메라와 본 시각화 설정을 조작하며 실제 값은 Viewer에서 관리함.
class FAnimationPreviewSettingsPanel : public FAnimationSequenceEditorPanel
{
public:
	explicit FAnimationPreviewSettingsPanel(FAnimationSequenceEditor& InEditor);

protected:
	void DrawContent() override;
};
