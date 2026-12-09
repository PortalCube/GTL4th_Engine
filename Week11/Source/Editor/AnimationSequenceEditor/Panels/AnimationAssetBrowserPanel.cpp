#include "EnginePCH.h"
#include "AnimationAssetBrowserPanel.h"
#include "Editor/AnimationSequenceEditor/AnimationSequenceEditor.h"
#include "Animation/AnimSequence.h"
#include "Asset/AssetManager.h"
#include "Asset/AssetUtils.h"
#include "UObject/UObjectIterator.h"
#include <algorithm>
#include <filesystem>
#include <string>

FAnimationAssetBrowserPanel::FAnimationAssetBrowserPanel(FAnimationSequenceEditor& InEditor)
	: FAnimationSequenceEditorPanel(InEditor, "Asset Browser")
	, SelectedAssetPath(InEditor.GetCurrentSequencePath())
{
}

bool FAnimationAssetBrowserPanel::Init()
{
	if (!FAnimationSequenceEditorPanel::Init())
	{
		return false;
	}

	RefreshAssetList();
	return true;
}

void FAnimationAssetBrowserPanel::AddAssetPath(const FString& AssetPath)
{
	// Assets 접두사와 경로 표기의 차이를 기존 규칙으로 정규화함.
	const FString Key = FAssetUtils::GetAssetKey(AssetPath);
	if (Key.empty())
	{
		return;
	}

	if (std::find(AssetPaths.begin(), AssetPaths.end(), Key) == AssetPaths.end())
	{
		AssetPaths.Add(Key);
	}
}

void FAnimationAssetBrowserPanel::RefreshAssetList()
{
	AssetPaths.Reset();

	// 등록된 미로드 Sequence의 경로만 조회하며 실제 로드는 하지 않음.
	const TArray<FString> UnloadedPaths = UAssetManager::GetUnloadedAssetPaths(EAssetType::AnimSequence);
	for (const FString& AssetPath : UnloadedPaths)
	{
		AddAssetPath(AssetPath);
	}

	// 이미 로드된 Sequence도 포함하여 Viewer를 연 뒤에도 목록을 유지함.
	for (TObjectIterator<UAnimSequence> Sequence; Sequence; ++Sequence)
	{
		const FString AssetPath = FAssetUtils::GetAssetKey(Sequence->GetPath());
		if (!AssetPath.empty() && UAssetManager::FindLoadedAsset(AssetPath) == *Sequence)
		{
			AddAssetPath(AssetPath);
		}
	}

	std::sort(AssetPaths.begin(), AssetPaths.end());

	// 등록 목록에 없는 선택 경로는 해제함.
	// 검색으로 잠시 가려진 항목의 선택은 유지됨.
	if (std::find(AssetPaths.begin(), AssetPaths.end(), SelectedAssetPath) == AssetPaths.end())
	{
		SelectedAssetPath.clear();
	}
}

void FAnimationAssetBrowserPanel::DrawOpenMenu()
{
	if (!ImGui::BeginMenu("Open"))
	{
		return;
	}

	if (ImGui::IsWindowAppearing())
	{
		RefreshAssetList();
	}

	const FString CurrentPath = Editor.GetCurrentSequencePath();
	for (const FString& AssetPath : AssetPaths)
	{
		if (ImGui::MenuItem(AssetPath.c_str(), nullptr, AssetPath == CurrentPath))
		{
			SelectedAssetPath = AssetPath;
			Editor.RequestPreviewSequence(AssetPath);
		}
	}
	if (AssetPaths.IsEmpty())
	{
		ImGui::TextDisabled("No registered Animation Assets.");
	}
	ImGui::EndMenu();
}

void FAnimationAssetBrowserPanel::DrawContent()
{
	if (ImGui::Button("Refresh"))
	{
		RefreshAssetList();
	}

	ImGui::Text("Animation Assets: %d", AssetPaths.Num());
	const FString CurrentPath = Editor.GetCurrentSequencePath();
	if (!CurrentPath.empty())
	{
		ImGui::TextWrapped("Current: %s", CurrentPath.c_str());
	}
	else
	{
		ImGui::TextDisabled("No current Sequence.");
	}

	ImGui::TextUnformatted("Search");
	SearchFilter.Draw("##AnimationAssetSearch", -1.0f);
	if (!SelectedAssetPath.empty())
	{
		ImGui::TextWrapped("Selected: %s", SelectedAssetPath.c_str());
	}
	ImGui::Separator();

	if (ImGui::BeginChild("##AnimationAssetList", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders))
	{
		bool bHasVisibleAsset = false;
		for (const FString& AssetPath : AssetPaths)
		{
			if (!SearchFilter.PassFilter(AssetPath.c_str()))
			{
				continue;
			}

			bHasVisibleAsset = true;
			const auto FilenameBytes = std::filesystem::path(std::u8string(AssetPath.begin(), AssetPath.end())).filename().u8string();
			const FString DisplayName = FString(FilenameBytes.begin(), FilenameBytes.end());
			const bool bSelected = SelectedAssetPath == AssetPath;

			ImGui::PushID(AssetPath.c_str());
			if (ImGui::Selectable(DisplayName.c_str(), bSelected, ImGuiSelectableFlags_AllowDoubleClick))
			{
				SelectedAssetPath = AssetPath;
				if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
				{
					// 새 Tab을 만들지 않고 현재 Viewer의 Sequence 교체를 요청함.
					Editor.RequestPreviewSequence(AssetPath);
				}
			}

			if (ImGui::IsItemHovered())
			{
				ImGui::BeginTooltip();
				ImGui::PushTextWrapPos(ImGui::GetFontSize() * 35.0f);
				ImGui::TextUnformatted(AssetPath.c_str());
				ImGui::PopTextWrapPos();
				ImGui::EndTooltip();
			}
			ImGui::PopID();
		}

		if (!bHasVisibleAsset)
		{
			const char* Message = AssetPaths.Num() == 0 ? "No registered Animation Assets." : "No matching Animation Assets.";
			ImGui::TextDisabled("%s", Message);
		}
	}
	ImGui::EndChild();
}
