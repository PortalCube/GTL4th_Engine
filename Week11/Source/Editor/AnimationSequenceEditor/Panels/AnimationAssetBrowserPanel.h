#pragma once

#include "AnimationSequenceEditorPanel.h"
#include "Containers/Array.h"
#include <imgui.h>

class FAnimationAssetBrowserPanel : public FAnimationSequenceEditorPanel
{
public:
	explicit FAnimationAssetBrowserPanel(FAnimationSequenceEditor& InEditor);

	// Panel 초기화 시 목록을 한 번 구성함.
	bool Init() override;
	void DrawOpenMenu();

protected:
	// 검색·Refresh·Asset 목록을 표시하고 입력을 처리함.
	void DrawContent() override;

private:
	// 미로드 경로와 로드된 Sequence 경로를 합쳐 캐시함.
	void RefreshAssetList();

	// 경로를 정규화하고 중복을 제거하여 목록에 추가함.
	void AddAssetPath(const FString& AssetPath);

private:
	// AssetManager가 관리하는 Asset의 경로만 보관함.
	TArray<FString> AssetPaths;
	FString SelectedAssetPath;

	// 문자열 검색과 ImGui의 포함·제외 검색 문법에 사용됨.
	ImGuiTextFilter SearchFilter;
};
