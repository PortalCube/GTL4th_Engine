#pragma once

#include "AnimationSequenceEditorPanel.h"

class FAnimationSequenceViewportPanel : public FAnimationSequenceEditorPanel
{
public:
	explicit FAnimationSequenceViewportPanel(FAnimationSequenceEditor& InEditor);

protected:
	void DrawContent() override;
};
