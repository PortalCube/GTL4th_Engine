#pragma once

#include "Editor/EditorUI/EditorPanel.h"
#include "Core/EngineString.h"

class FAnimationSequenceEditor;

// 창 생성과 도킹 처리는 공유하고 내용만 파생 패널에서 구현함.
class FAnimationSequenceEditorPanel : public IEditorPanel
{
public:
	FAnimationSequenceEditorPanel(FAnimationSequenceEditor& InEditor, const char* InName);

	bool Init() override;
	void Tick(float DeltaTime) override;
	void OnRender() override;

	const char* GetPanelName() const override { return PanelName.c_str(); }
	const char* GetWindowName() const { return WindowName.c_str(); }
	void SetDockClass(ImGuiID InClassId) { DockClassId = InClassId; }
	bool IsDetached(ImGuiID DockSpaceId) const;

protected:
	virtual void DrawContent() = 0;
	FAnimationSequenceEditor& Editor;

private:
	FString PanelName;
	FString WindowName;
	ImGuiID DockClassId = 0;
};
