#include "EnginePCH.h"
#include "SkeletalMeshSettingsPanel.h"
#include "Editor/SkeletalMeshEditor/SkeletalMeshEditor.h"
#include "Editor/Rendering/BoneWeightHeatmapUI.h"

FSkeletalMeshSettingsPanel::FSkeletalMeshSettingsPanel(FSkeletalMeshEditor& InEditor)
	: FSkeletalMeshEditorPanel(InEditor, "Settings")
{
}

void FSkeletalMeshSettingsPanel::DrawContent()
{
	if (ImGui::Button("Open Animation"))
	{
		Editor.OpenPreviewAnimation();
	}
	if (!Editor.GetPreviewAnimationName().empty())
	{
		ImGui::SameLine();
		if (ImGui::Button("Stop Animation")) Editor.StopPreviewAnimation();
		ImGui::TextUnformatted(Editor.GetPreviewAnimationName().c_str());
	}
	if (!Editor.GetPreviewAnimationError().empty())
	{
		ImGui::TextWrapped("%s", Editor.GetPreviewAnimationError().c_str());
	}
	ImGui::Separator();

	float CameraSpeed = Editor.GetCameraSpeed();
	ImGui::TextUnformatted("Camera Speed");
	ImGui::SetNextItemWidth(-FLT_MIN);
	if (ImGui::SliderFloat("##CameraSpeed", &CameraSpeed, 1.0f, 150.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp))
	{
		Editor.SetCameraSpeed(CameraSpeed);
	}

	if (ImGui::Button("Reset All Transform"))
	{
		Editor.ResetPose();
	}

	if (FEditorViewportClient* Client = Editor.GetViewportClient())
	{
		bool bWireframe = Client->IsWireframe();
		if (ImGui::Checkbox("Wireframe", &bWireframe))
		{
			Client->SetViewportMode(bWireframe ? EViewportMode::Wireframe : EViewportMode::Solid);
		}
	}

	// 본 표시·색상·가중치 표시를 같은 그룹에서 조절함.
	ImGui::SeparatorText("Bone Visualization");

	bool bShowBones = Editor.IsBoneVisualizerVisible();
	if (ImGui::Checkbox("Show Bones", &bShowBones))
	{
		Editor.SetBoneVisualizerVisible(bShowBones);
	}

	// RGB만 편집하여 기존 알파 값은 유지함.
	FVector4 BoneColor = Editor.GetBoneVisualizerColor();
	if (ImGui::ColorEdit3("Bone Color", &BoneColor.X))
	{
		Editor.SetBoneVisualizerColor(BoneColor);
	}

	const int32 BoneIndex = Editor.GetSelectedBoneIndex();
	const TArray<FEditorBoneItem>& BoneItems = Editor.GetBoneItems();

	// Bone Hierarchy에 표시하는 이름을 그대로 사용함.
	const char* SelectedBoneName = nullptr;
	if (BoneItems.IsValidIndex(BoneIndex))
	{
		SelectedBoneName = BoneItems[BoneIndex].Name.c_str();
	}

	// 같은 그룹에서 선택 본의 가중치 표시와 범례를 조작함.
	bool bShowBoneWeight = Editor.IsBoneWeightHeatmapEnabled();
	if (DrawBoneWeightHeatmapSettings(bShowBoneWeight, SelectedBoneName, Editor.GetMesh() != nullptr))
	{
		Editor.SetBoneWeightHeatmapEnabled(bShowBoneWeight);
	}
}
