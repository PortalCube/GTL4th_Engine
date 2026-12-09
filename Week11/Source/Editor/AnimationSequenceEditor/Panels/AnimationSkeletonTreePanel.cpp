#include "EnginePCH.h"
#include "AnimationSkeletonTreePanel.h"
#include "Editor/AnimationSequenceEditor/AnimationSequenceEditor.h"
#include "Animation/Skeleton.h"
#include "Render/SkeletalMesh.h"

FAnimationSkeletonTreePanel::FAnimationSkeletonTreePanel(FAnimationSequenceEditor& InEditor)
	: FAnimationSequenceEditorPanel(InEditor, "Skeleton Tree")
{
}

void FAnimationSkeletonTreePanel::DrawContent()
{
	const USkeletalMesh* Mesh = Editor.GetPreviewMesh();
	if (!Mesh)
	{
		ImGui::TextDisabled("No preview mesh selected.");
		return;
	}

	if (ImGui::Button("Clear Selection"))
	{
		Editor.SelectBone(-1);
	}
	ImGui::Separator();

	// 메시가 교체되면 이전 메시의 트리 펼침 상태와 ID를 공유하지 않음.
	ImGui::PushID(Mesh);
	ImGui::PushStyleVar(ImGuiStyleVar_IndentSpacing, 12.0f);
	for (int32 RootBoneIndex : Editor.GetRootBoneIndices())
	{
		DrawBoneRecursive(RootBoneIndex);
	}
	ImGui::PopStyleVar();
	ImGui::PopID();
}

void FAnimationSkeletonTreePanel::DrawBoneRecursive(int32 BoneIndex)
{
	const TArray<FMeshBoneInfo>& Bones = Editor.GetPreviewBones();
	if (!Bones.IsValidIndex(BoneIndex))
	{
		return;
	}

	const TArray<int32>& Children = Editor.GetChildBoneIndices(BoneIndex);
	ImGuiTreeNodeFlags Flags = ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
	if (Children.IsEmpty())
	{
		Flags |= ImGuiTreeNodeFlags_Leaf;
	}
	if (Editor.GetSelectedBoneIndex() == BoneIndex)
	{
		Flags |= ImGuiTreeNodeFlags_Selected;
	}

	// 표시 이름이 같아도 본 인덱스를 통해 UI ID를 구분함.
	ImGui::PushID(BoneIndex);
	const bool bOpen = ImGui::TreeNodeEx("Bone", Flags, "%s", Bones[BoneIndex].Name.c_str());
	if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen())
	{
		Editor.SelectBone(BoneIndex);
	}

	if (bOpen)
	{
		for (int32 ChildBoneIndex : Children)
		{
			DrawBoneRecursive(ChildBoneIndex);
		}
		// Leaf에서도 NoTreePushOnOpen을 사용하지 않으므로 TreePop이 필요함.
		ImGui::TreePop();
	}
	ImGui::PopID();
}
