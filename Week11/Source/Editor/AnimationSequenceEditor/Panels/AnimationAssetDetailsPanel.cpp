#include "EnginePCH.h"
#include "AnimationAssetDetailsPanel.h"
#include "Editor/AnimationSequenceEditor/AnimationSequenceEditor.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimDataModel.h"
#include "Animation/Skeleton.h"
#include "Render/SkeletalMesh.h"

// Animation 타입을 사용하는 이 파일에는 EditorEngine.h를 포함하지 않음.
FAnimationAssetDetailsPanel::FAnimationAssetDetailsPanel(FAnimationSequenceEditor& InEditor)
	: FAnimationSequenceEditorPanel(InEditor, "Asset Details")
{
}

namespace
{
	struct FRootLockItem
	{
		ERootMotionRootLock Value;
		const char* Label;
		const char* Tooltip;
	};

	constexpr FRootLockItem RootLockItems[] = {
		{ ERootMotionRootLock::RefPose, "RefPose", "Locks the root bone to the skeleton bind pose root (default)." },
		{ ERootMotionRootLock::AnimFirstFrame, "AnimFirstFrame", "Locks the root bone to this animation's root at time 0." },
		{ ERootMotionRootLock::Zero, "Zero", "Locks the root bone to identity (origin, no rotation)." },
	};
}

// Sequence 자산의 Root Motion 설정. 바꾸면 자산이 미저장 상태가 되고 File > Save에서 .anim에 저장됨.
void FAnimationAssetDetailsPanel::DrawRootMotionSettings(const UAnimSequence& Sequence)
{
	ImGui::Separator();
	ImGui::TextUnformatted("Root Motion");

	// PIE 중에는 자산 편집을 막음 (Notify 편집과 같은 규칙)
	ImGui::BeginDisabled(!Editor.CanEditNotifies());

	bool bEnabled = Sequence.IsRootMotionEnabled();
	if (ImGui::Checkbox("Enable Root Motion", &bEnabled))
	{
		Editor.SetSequenceRootMotionEnabled(bEnabled);
	}
	if (ImGui::IsItemHovered())
	{
		ImGui::SetTooltip(
			"Allows this sequence's root movement to be extracted as Root Motion.\n"
			"Extraction only happens when the AnimInstance RootMotionMode also extracts.");
	}

	// Root Lock은 추출할 때만 쓰이므로 꺼져 있으면 비활성으로 보여 줌
	ImGui::BeginDisabled(!Sequence.IsRootMotionEnabled());
	const ERootMotionRootLock Current = Sequence.GetRootMotionRootLock();
	const char* Preview = RootLockItems[0].Label;
	for (const FRootLockItem& Item : RootLockItems)
	{
		if (Item.Value == Current) Preview = Item.Label;
	}
	if (ImGui::BeginCombo("Root Lock", Preview))
	{
		for (const FRootLockItem& Item : RootLockItems)
		{
			const bool bSelected = Item.Value == Current;
			if (ImGui::Selectable(Item.Label, bSelected) && !bSelected)
			{
				Editor.SetSequenceRootMotionRootLock(Item.Value);
			}
			if (ImGui::IsItemHovered())
			{
				ImGui::SetTooltip("%s", Item.Tooltip);
			}
			if (bSelected)
			{
				ImGui::SetItemDefaultFocus();
			}
		}
		ImGui::EndCombo();
	}
	else if (ImGui::IsItemHovered())
	{
		ImGui::SetTooltip("Where the pose's root bone is locked while Root Motion is extracted.");
	}
	ImGui::EndDisabled();

	ImGui::EndDisabled();

	if (Editor.IsNotifyAssetDirty())
	{
		ImGui::TextDisabled("Unsaved changes (File > Save)");
	}
}

void FAnimationAssetDetailsPanel::DrawContent()
{
	ImGui::TextUnformatted("Animation Sequence");
	const UAnimSequence* Sequence = Editor.GetSequence();
	if (Sequence)
	{
		ImGui::TextWrapped("Path: %s", Sequence->GetPath().c_str());
		ImGui::Text("Length: %.3f s", Sequence->GetPlayLength());
		const USkeleton* Skeleton = Sequence->GetSkeleton();
		ImGui::TextWrapped("Skeleton: %s", Skeleton ? Skeleton->GetPath().c_str() : "None");
		DrawRootMotionSettings(*Sequence);
		ImGui::Separator();

		const UAnimDataModel* Model = Sequence->GetDataModel();
		if (Model)
		{
			// 공통 FFrameRate를 새로 정의하지 않고 기존 Animation API의 값을 사용함.
			const auto FrameRate = Model->GetFrameRate();
			if (FrameRate.Numerator > 0 && FrameRate.Denominator > 0)
			{
				const double FramesPerSecond = static_cast<double>(FrameRate.Numerator) / static_cast<double>(FrameRate.Denominator);
				ImGui::Text("Frame Rate: %.3f (%d/%d)", FramesPerSecond, FrameRate.Numerator, FrameRate.Denominator);
			}
			else
			{
				ImGui::TextDisabled("Frame Rate: Unavailable");
			}
			ImGui::Text("Frames: %d", Model->GetNumberOfFrames());
			ImGui::Text("Keys: %d", Model->GetNumberOfKeys());
			ImGui::Text("Bone Tracks: %d", Model->GetBoneAnimationTracks().Num());
		}
		else
		{
			ImGui::TextDisabled("Animation Data: Unavailable");
		}
	}
	else
	{
		// 기존 테스트 진입점은 Sequence 없이 메시만 표시하므로 실제 상태를 안내함.
		ImGui::TextDisabled("No animation sequence selected.");
	}

	ImGui::Separator();
	ImGui::TextUnformatted("Preview Mesh");
	const USkeletalMesh* Mesh = Editor.GetPreviewMesh();
	if (!Mesh)
	{
		ImGui::TextDisabled("No preview mesh selected.");
		return;
	}

	ImGui::TextWrapped("Path: %s", Mesh->GetPath().c_str());
	ImGui::Text("Bones: %d", Mesh->GetNumBones());
	ImGui::Text("Material Slots: %d", Mesh->GetMaterialSlots().Num());
	const auto& LODs = Mesh->GetRenderData().LODRenderData;
	if (!LODs.IsEmpty())
	{
		ImGui::Text("LOD0 Vertices: %d", LODs[0].BindVertices.Num());
		ImGui::Text("LOD0 Triangles: %d", LODs[0].Indices.Num() / 3);
	}
}
