#include "EnginePCH.h"
#include "AnimationSequenceEditorTab.h"
#include "AnimationSequenceEditor.h"
#include "Panels/AnimationSequenceViewportPanel.h"
#include "Panels/AnimationSkeletonTreePanel.h"
#include "Panels/AnimationAssetDetailsPanel.h"
#include "Panels/AnimationDetailsPanel.h"
#include "Panels/AnimationPreviewSettingsPanel.h"
#include "Panels/AnimationTimelinePanel.h"
#include "Panels/AnimationAssetBrowserPanel.h"
#include "Asset/AssetManager.h"
#include "Asset/AssetUtils.h"
#include "Render/SkeletalMesh.h"
#include "UObject/UObjectIterator.h"
#include <algorithm>
#include <filesystem>
#include <string>

FAnimationSequenceEditorTab::FAnimationSequenceEditorTab(FAnimationSequenceEditor& InEditor)
	: FAssetEditorTab(InEditor)
	, SequenceEditor(InEditor)
{
	// 기존 인덱스 0~5를 유지함.
	Panels.Add(MakeUnique<FAnimationSequenceViewportPanel>(InEditor));
	Panels.Add(MakeUnique<FAnimationSkeletonTreePanel>(InEditor));
	Panels.Add(MakeUnique<FAnimationAssetDetailsPanel>(InEditor));
	Panels.Add(MakeUnique<FAnimationDetailsPanel>(InEditor));
	Panels.Add(MakeUnique<FAnimationPreviewSettingsPanel>(InEditor));
	Panels.Add(MakeUnique<FAnimationTimelinePanel>(InEditor));

	// Asset Browser는 인덱스 6으로 등록함.
	Panels.Add(MakeUnique<FAnimationAssetBrowserPanel>(InEditor));

	for (auto& Panel : Panels)
	{
		Panel->Init();
	}
}

const char* FAnimationSequenceEditorTab::GetTabName() const
{
	const FString AssetPath = SequenceEditor.GetCurrentSequencePath();
	FString Filename = "Animation Sequence";
	if (!AssetPath.empty())
	{
		const auto FilenameBytes = std::filesystem::path(std::u8string(AssetPath.begin(), AssetPath.end())).filename().u8string();
		Filename = FString(FilenameBytes.begin(), FilenameBytes.end());
	}

	// ### 뒤는 Sequence 경로가 아닌 고정 Viewer ID로 구성함.
	const FString UpdatedName = Filename + " (AnimationSequence)###AnimationSequenceViewer:" + SequenceEditor.GetViewerId();
	if (SequenceTabName != UpdatedName)
	{
		SequenceTabName = UpdatedName;
	}
	return SequenceTabName.c_str();
}

void FAnimationSequenceEditorTab::DrawMenuBar()
{
	if (ImGui::BeginMenu("File"))
	{
		if (ImGui::MenuItem("Save", nullptr, false, SequenceEditor.CanEditNotifies()))
		{
			SequenceEditor.RequestSequenceSave();
		}
		static_cast<FAnimationAssetBrowserPanel*>(Panels[6].get())->DrawOpenMenu();
		ImGui::Separator();
		if (ImGui::MenuItem("Close Editor"))
		{
			FAssetEditorTab::OnCloseRequested();
		}
		ImGui::EndMenu();
	}
	if (ImGui::BeginMenu("Preview"))
	{
		if (ImGui::BeginMenu("Preview Mesh"))
		{
			TArray<FString> MeshPaths = UAssetManager::GetUnloadedAssetPaths(EAssetType::SkeletalMesh);
			for (FString& MeshPath : MeshPaths)
			{
				MeshPath = FAssetUtils::GetAssetKey(MeshPath);
			}

			// 기존 조회 API는 미로드 Asset만 반환하므로 로드된 메시도 함께 표시함.
			// 메시 해제 후에도 이미 사용한 Asset을 다시 선택할 수 있도록 구성함.
			for (TObjectIterator<USkeletalMesh> Mesh; Mesh; ++Mesh)
			{
				const FString MeshPath = FAssetUtils::GetAssetKey(Mesh->GetPath());
				if (!MeshPath.empty() && UAssetManager::FindLoadedAsset(MeshPath) == *Mesh && std::find(MeshPaths.begin(), MeshPaths.end(), MeshPath) == MeshPaths.end())
				{
					MeshPaths.Add(MeshPath);
				}
			}
			std::sort(MeshPaths.begin(), MeshPaths.end());
			for (const FString& MeshPath : MeshPaths)
			{
				if (ImGui::MenuItem(MeshPath.c_str()))
				{
					FString Error;
					USkeletalMesh* Mesh = UAssetManager::GetAssetByPath<USkeletalMesh>(MeshPath);
					// 로드 실패를 nullptr에 의한 메시 해제와 구분함.
					if (!Mesh || !SequenceEditor.SetPreviewMesh(Mesh, Error))
					{
						if (Error.empty())
						{
							Error = "Could not load the selected skeletal mesh.";
						}
						HTR_LOG(Warning, "Failed to set preview mesh: {} ({})", MeshPath, Error);
					}
				}
			}
			ImGui::EndMenu();
		}

		const bool bHasPreviewMesh = SequenceEditor.GetPreviewMesh() != nullptr;
		if (ImGui::MenuItem("Focus Preview Mesh", "F", false, bHasPreviewMesh))
		{
			SequenceEditor.RequestFocusPreviewMesh();
		}
		if (ImGui::MenuItem("Clear Preview Mesh", nullptr, false, bHasPreviewMesh))
		{
			FString Error;
			SequenceEditor.SetPreviewMesh(nullptr, Error);
		}
		ImGui::EndMenu();
	}

	// 패널 객체는 유지하고 열림 상태만 변경하여 닫은 패널을 다시 표시함.
	if (ImGui::BeginMenu("Window"))
	{
		for (auto& Panel : Panels)
		{
			if (ImGui::MenuItem(Panel->GetPanelName(), nullptr, Panel->IsOpen()))
			{
				Panel->SetOpen(!Panel->IsOpen());
			}
		}
		ImGui::EndMenu();
	}
}

void FAnimationSequenceEditorTab::BuildDefaultLayout(ImGuiID InDockSpaceId, const ImVec2& Size)
{
	ImGui::DockBuilderRemoveNode(InDockSpaceId);
	ImGui::DockBuilderAddNode(InDockSpaceId, ImGuiDockNodeFlags_DockSpace);
	ImGui::DockBuilderSetNodeSize(InDockSpaceId, Size);

	ImGuiID ViewportNode = InDockSpaceId;

	// 좌측에는 Skeleton Tree와 Asset Details를 배치함.
	ImGuiID SkeletonNode = ImGui::DockBuilderSplitNode(ViewportNode, ImGuiDir_Left, 0.22f, nullptr, &ViewportNode);
	ImGuiID AssetDetailsNode = ImGui::DockBuilderSplitNode(SkeletonNode, ImGuiDir_Down, 0.35f, nullptr, &SkeletonNode);

	// 우측 아래 45%를 Browser에 할당하고 남은 영역을 다시 나눔.
	ImGuiID DetailsNode = ImGui::DockBuilderSplitNode(ViewportNode, ImGuiDir_Right, 0.28f, nullptr, &ViewportNode);
	ImGuiID AssetBrowserNode = ImGui::DockBuilderSplitNode(DetailsNode, ImGuiDir_Down, 0.45f, nullptr, &DetailsNode);
	ImGuiID PreviewSettingsNode = ImGui::DockBuilderSplitNode(DetailsNode, ImGuiDir_Down, 0.40f, nullptr, &DetailsNode);

	// 중앙에는 Viewport와 Timeline을 배치함.
	ImGuiID TimelineNode = ImGui::DockBuilderSplitNode(ViewportNode, ImGuiDir_Down, 0.35f, nullptr, &ViewportNode);

	// 표시 이름 대신 기존 Asset별 고유 Window 이름으로 대상을 지정함.
	ImGui::DockBuilderDockWindow(Panels[0]->GetWindowName(), ViewportNode);
	ImGui::DockBuilderDockWindow(Panels[1]->GetWindowName(), SkeletonNode);
	ImGui::DockBuilderDockWindow(Panels[2]->GetWindowName(), AssetDetailsNode);
	ImGui::DockBuilderDockWindow(Panels[3]->GetWindowName(), DetailsNode);
	ImGui::DockBuilderDockWindow(Panels[4]->GetWindowName(), PreviewSettingsNode);
	ImGui::DockBuilderDockWindow(Panels[5]->GetWindowName(), TimelineNode);
	ImGui::DockBuilderDockWindow(Panels[6]->GetWindowName(), AssetBrowserNode);
	ImGui::DockBuilderFinish(InDockSpaceId);
}

void FAnimationSequenceEditorTab::OnRender(bool bActive)
{
	// 이번 프레임에 표시되는 Viewport만 다시 크기와 입력을 전달함.
	SequenceEditor.SetViewportState(0, 0, {});
	if (SequenceEditor.IsCloseRequested() || !(ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_DockingEnable))
	{
		SequenceEditor.EndScrubbing();
		static_cast<FAnimationDetailsPanel*>(Panels[3].get())->CancelNotifyDetails();
		static_cast<FAnimationTimelinePanel*>(Panels[5].get())->CancelNotifyInteraction();
		return;
	}

	const ImGuiID ViewerId = ImHashStr(SequenceEditor.GetViewerId().c_str());
	const ImGuiID DockSpaceId = ImHashStr("AnimationSequenceDockSpace", 0, ViewerId);
	ImGuiWindowClass WindowClass;
	WindowClass.ClassId = ImHashStr("AnimationSequencePanelClass", 0, ViewerId);
	WindowClass.DockingAllowUnclassed = false;

	const ImVec2 ContentSize = ImGui::GetContentRegionAvail();
	const bool bVisible = bActive && ContentSize.x > 0.0f && ContentSize.y > 0.0f;
	if (bVisible)
	{
		const FString& SaveError = SequenceEditor.GetSequenceSaveError();
		const FString& SwitchError = SequenceEditor.GetSequenceSwitchError();
		if (!SaveError.empty())
		{
			ImGui::TextWrapped("Could not save Sequence: %s", SaveError.c_str());
		}
		if (!SwitchError.empty())
		{
			ImGui::TextWrapped("Could not open Sequence: %s", SwitchError.c_str());
		}
	}

	const ImVec2 AvailableSize = ImGui::GetContentRegionAvail();
	// 매 프레임 재구성하지 않아 사용자의 도킹 이동과 분리 상태를 유지함.
	if (bVisible && (!bLayoutInitialized || !ImGui::DockBuilderGetNode(DockSpaceId)))
	{
		BuildDefaultLayout(DockSpaceId, AvailableSize);
		bLayoutInitialized = true;
	}

	// 부모 탭이 가려져도 도킹 트리를 유지하여 분리된 패널의 소속을 보존함.
	const ImGuiDockNodeFlags DockFlags = bVisible ? ImGuiDockNodeFlags_None : ImGuiDockNodeFlags_KeepAliveOnly;
	ImGui::DockSpace(DockSpaceId, ImVec2(0.0f, 0.0f), DockFlags, &WindowClass);

	FAnimationDetailsPanel* DetailsPanel = static_cast<FAnimationDetailsPanel*>(Panels[3].get());
	FAnimationTimelinePanel* TimelinePanel = static_cast<FAnimationTimelinePanel*>(Panels[5].get());
	bool bDetailsSubmitted = false;
	bool bTimelineSubmitted = false;

	// 선택 변경을 처리하기 전에 포커스가 해제된 속성 입력을 확정함.
	if (DetailsPanel->IsOpen() && (bVisible || DetailsPanel->IsDetached(DockSpaceId)))
	{
		DetailsPanel->SetDockClass(WindowClass.ClassId);
		DetailsPanel->OnRender();
		bDetailsSubmitted = true;
	}

	for (auto& Panel : Panels)
	{
		if (Panel.get() == DetailsPanel)
		{
			continue;
		}

		if (Panel->IsOpen() && (bVisible || Panel->IsDetached(DockSpaceId)))
		{
			Panel->SetDockClass(WindowClass.ClassId);
			// 초기 위치는 BuildDefaultLayout에서 지정하며 중앙 강제 도킹을 하지 않음.
			Panel->OnRender();
			if (Panel.get() == TimelinePanel)
			{
				bTimelineSubmitted = true;
			}
		}
	}

	// OnRender가 호출되어도 Hidden·Collapsed 상태이면 Content는 표시되지 않음.
	const ImGuiWindow* TimelineWindow = ImGui::FindWindowByName(TimelinePanel->GetWindowName());
	const bool bWindowContentVisible = TimelineWindow && !TimelineWindow->SkipItems;
	const bool bTimelineVisible = bTimelineSubmitted && TimelinePanel->IsOpen() && bWindowContentVisible;
	const ImGuiIO& IO = ImGui::GetIO();
	const bool bMouseDown = ImGui::IsMouseDown(ImGuiMouseButton_Left);
	const ImGuiWindow* DetailsWindow = ImGui::FindWindowByName(DetailsPanel->GetWindowName());
	const bool bDetailsVisible = bDetailsSubmitted && DetailsPanel->IsOpen() && DetailsWindow && !DetailsWindow->SkipItems;

	if (!bDetailsVisible || IO.AppFocusLost)
	{
		DetailsPanel->CancelNotifyDetails();
	}

	// Panel Input 처리 뒤에 종료하여 Release Frame의 마지막 Seek를 보존함.
	if (SequenceEditor.IsScrubbing() && (!bTimelineVisible || IO.AppFocusLost || !bMouseDown))
	{
		SequenceEditor.EndScrubbing();
	}

	// 숨김·포커스 상실·놓친 마우스 해제는 확정하지 않고 취소함.
	if (!bTimelineVisible || IO.AppFocusLost || (SequenceEditor.GetNotifyEditState().IsDragging() && !bMouseDown))
	{
		TimelinePanel->CancelNotifyInteraction();
	}
}
