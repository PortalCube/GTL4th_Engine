#include "EnginePCH.h"
#include "AnimationPreviewSettingsPanel.h"
#include "Editor/AnimationSequenceEditor/AnimationSequenceEditor.h"
#include "Editor/Rendering/BoneWeightHeatmapUI.h"
#include "Animation/Skeleton.h"

FAnimationPreviewSettingsPanel::FAnimationPreviewSettingsPanel(FAnimationSequenceEditor& InEditor)
	: FAnimationSequenceEditorPanel(InEditor, "Preview Settings")
{
}

void FAnimationPreviewSettingsPanel::DrawContent()
{
	ImGui::TextUnformatted("Camera Speed");
	// UI가 변경한 경우에만 Viewer에 새 설정을 전달함.
	float CameraSpeed = Editor.GetCameraSpeed();
	ImGui::SetNextItemWidth(-1.0f);
	if (ImGui::SliderFloat("##CameraSpeed", &CameraSpeed, 1.0f, 150.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp))
	{
		Editor.SetCameraSpeed(CameraSpeed);
	}

	// 메시가 없는 상태에서 초점 이동을 요청하지 않도록 비활성화함.
	ImGui::BeginDisabled(Editor.GetPreviewMesh() == nullptr);
	if (ImGui::Button("Focus Preview Mesh"))
	{
		Editor.RequestFocusPreviewMesh();
	}
	ImGui::EndDisabled();
	// 본 표시와 가중치 표시를 같은 그룹에서 조절함.
	ImGui::SeparatorText("Bone Visualization");

	bool bShowBones = Editor.IsBoneVisualizerVisible();
	if (ImGui::Checkbox("Show Bones", &bShowBones))
	{
		Editor.SetBoneVisualizerVisible(bShowBones);
	}

	// RGB만 편집하므로 기존 알파 값은 유지됨.
	FVector4 BoneColor = Editor.GetBoneVisualizerColor();
	if (ImGui::ColorEdit3("Bone Color", &BoneColor.X))
	{
		Editor.SetBoneVisualizerColor(BoneColor);
	}

	const int32 BoneIndex = Editor.GetSelectedBoneIndex();
	const TArray<FMeshBoneInfo>& Bones = Editor.GetPreviewBones();

	// Skeleton Tree에 사용하는 현재 프리뷰 본 이름을 가져옴.
	const char* SelectedBoneName = nullptr;
	if (Bones.IsValidIndex(BoneIndex))
	{
		SelectedBoneName = Bones[BoneIndex].Name.c_str();
	}

	// 같은 그룹에서 선택 본의 가중치 표시와 범례를 조작함.
	bool bShowBoneWeight = Editor.IsBoneWeightHeatmapEnabled();
	if (DrawBoneWeightHeatmapSettings(bShowBoneWeight, SelectedBoneName, Editor.GetPreviewMesh() != nullptr))
	{
		Editor.SetBoneWeightHeatmapEnabled(bShowBoneWeight);
	}
}
