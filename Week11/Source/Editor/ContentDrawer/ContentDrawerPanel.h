#pragma once

#include "Editor/EditorUI/EditorPanel.h"

#include <filesystem>
#include <functional>

namespace fs = std::filesystem;

class FContentDrawerPanel : public IEditorPanel
{
public:
	bool Init() override;
	void Tick(float DeltaTime) override;
	void OnRender() override;
	const char* GetPanelName() const override { return "Content Drawer"; }
	void RenderFolderTree(const fs::path& Path, fs::path& SelectedPath);

	// .widget 파일을 더블클릭하면 불린다 (UI 에디터가 연다).
	void SetOpenWidgetCallback(std::function<void(const FString&)> InCallback) { OnOpenWidget = std::move(InCallback); }
	void SetCreateWidgetCallback(std::function<void(const FString&)> InCallback) { OnCreateWidget = std::move(InCallback); }
	// OBJ 또는 베이크된 FBX 메시를 더블클릭하면 Viewer를 엽니다.
	void SetOpenMeshCallback(std::function<void(const FString&)> InCallback) { OnOpenMesh = std::move(InCallback); }
	// .blendspace1d 파일 생성/더블클릭 시 불린다 (BlendSpace 에디터가 연다).
	void SetCreateBlendSpaceCallback(std::function<void(const FString&)> InCallback) { OnCreateBlendSpace = std::move(InCallback); }
	void SetOpenBlendSpaceCallback(std::function<void(const FString&)> InCallback) { OnOpenBlendSpace = std::move(InCallback); }

private:
	std::function<void(const FString&)> OnOpenWidget;
	std::function<void(const FString&)> OnCreateWidget;
	std::function<void(const FString&)> OnOpenMesh;
	std::function<void(const FString&)> OnCreateBlendSpace;
	std::function<void(const FString&)> OnOpenBlendSpace;
	char NewAssetName[64] = "NewWidget";
	// 우클릭 메뉴에서 고른 생성 종류(ContentDrawerPanel.cpp의 CreateKinds 인덱스). 이름 입력 모달을 같이 쓴다.
	int32 PendingCreate = -1;   // 메뉴 팝업 안에서 바로 모달을 열 수 없어 다음 줄에서 연다
	int32 ActiveCreate = -1;    // 지금 열려 있는 생성 모달

	fs::path AssetRootPath = "Assets";
	fs::path CurrentPath = "Assets";

	const FString FolderIconPath = "Assets/Icons/Folder.png";
	const FString FileIconPath = "Assets/Icons/File.png";
	
};
