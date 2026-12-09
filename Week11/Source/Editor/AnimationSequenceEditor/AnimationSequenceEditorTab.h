#pragma once

#include "Editor/AssetEditor/AssetEditorTab.h"
#include "Containers/Array.h"
#include "Core/Types.h"
#include "Panels/AnimationSequenceEditorPanel.h"

class FAnimationSequenceEditor;

class FAnimationSequenceEditorTab : public FAssetEditorTab
{
public:
	explicit FAnimationSequenceEditorTab(FAnimationSequenceEditor& InEditor);

	const char* GetTabName() const override;

	void DrawMenuBar() override;
	void OnRender(bool bActive) override;

private:
	void BuildDefaultLayout(ImGuiID InDockSpaceId, const ImVec2& Size);
	bool bLayoutInitialized = false;

	// const GetTabName()에서 현재 Sequence 제목을 갱신하기 위한 표시 문자열임.
	mutable FString SequenceTabName;

	// Viewer보다 먼저 파괴되는 탭과 패널은 Viewer를 참조만 함.
	FAnimationSequenceEditor& SequenceEditor;
	TArray<TUniquePtr<FAnimationSequenceEditorPanel>> Panels;
};
