#include "EnginePCH.h"
#include "AnimationDetailsPanel.h"
#include "Editor/AnimationSequenceEditor/AnimationSequenceEditor.h"
#include "Animation/AnimationAssetIO.h"
#include "Animation/Skeleton.h"
#include "Math/Transform.h"
#include "Render/SkeletalMesh.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>

int ResizeAnimationNotifyDetailsNameBuffer(ImGuiInputTextCallbackData* Data)
{
	if (Data->EventFlag == ImGuiInputTextFlags_CallbackResize)
	{
		TArray<char>* Buffer = static_cast<TArray<char>*>(Data->UserData);
		Buffer->SetNum(Data->BufSize, false);
		Data->Buf = Buffer->GetData();
	}

	return 0;
}

FAnimationDetailsPanel::FAnimationDetailsPanel(FAnimationSequenceEditor& InEditor)
	: FAnimationSequenceEditorPanel(InEditor, "Details")
{
}

void FAnimationDetailsPanel::DrawContent()
{
	if (Editor.IsCloseRequested() || ImGui::GetIO().AppFocusLost)
	{
		CancelNotifyDetails();
		return;
	}

	switch (Editor.GetNotifyEditState().GetDetailsTarget())
	{
	case EAnimationDetailsTarget::Bone:
		CancelNotifyDetails();
		DrawBoneDetails();
		break;

	case EAnimationDetailsTarget::Notify:
		DrawNotifyDetails();
		break;

	default:
		CancelNotifyDetails();
		ImGui::TextDisabled("Select a bone or Notify.");
		break;
	}
}

void FAnimationDetailsPanel::CancelNotifyDetails()
{
	NotifySequencePath.clear();
	NotifyEventId = 0;
	NotifyOriginalEvent = FAnimNotifyEvent{};
	ActiveNotifyField = ENotifyDetailsField::None;
	NotifyNameBuffer.Reset();
	NotifyTriggerTime = 0.0f;
	NotifyDuration = 0.0f;
	NotifyDetailsError.clear();
}

void FAnimationDetailsPanel::LoadNotifyDetails(const FAnimNotifyEvent& Event)
{
	NotifyOriginalEvent = Event;
	ActiveNotifyField = ENotifyDetailsField::None;
	NotifyDetailsError.clear();
	SynchronizeNotifyFields(Event);
}

void FAnimationDetailsPanel::SynchronizeNotifyFields(const FAnimNotifyEvent& Event)
{
	// 입력 중인 필드는 덮어쓰지 않고 나머지만 현재 값에 맞춤.
	if (ActiveNotifyField != ENotifyDetailsField::Name)
	{
		const FString Name = Event.NotifyName.ToString();
		const int32 BufferSize = std::max(256, static_cast<int32>(Name.size() + 1));
		NotifyNameBuffer.SetNum(BufferSize, false);
		std::memcpy(NotifyNameBuffer.GetData(), Name.c_str(), Name.size() + 1);
	}

	if (ActiveNotifyField != ENotifyDetailsField::TriggerTime)
	{
		NotifyTriggerTime = Event.TriggerTime;
	}

	if (ActiveNotifyField != ENotifyDetailsField::Duration)
	{
		NotifyDuration = Event.Duration;
	}
	NotifySound.AssetPath = Event.Sound.AssetPath;
	if (ActiveNotifyField != ENotifyDetailsField::SoundVolume) NotifySound.Volume = Event.Sound.Volume;
	if (ActiveNotifyField != ENotifyDetailsField::SoundPitch) NotifySound.Pitch = Event.Sound.Pitch;
	if (ActiveNotifyField != ENotifyDetailsField::ShakeStrength) NotifyCameraShake.Strength = Event.CameraShake.Strength;
	if (ActiveNotifyField != ENotifyDetailsField::ShakeDuration) NotifyCameraShake.Duration = Event.CameraShake.Duration;
}

bool FAnimationDetailsPanel::CommitNotifyField(ENotifyDetailsField Field)
{
	if (!Editor.CanEditNotifies() || Editor.GetNotifyEditState().IsDragging())
	{
		NotifyDetailsError = "Notify editing is currently unavailable.";
		return false;
	}

	if (NotifySequencePath != Editor.GetCurrentSequencePath() || NotifyEventId != Editor.GetNotifyEditState().GetSelectedEventId())
	{
		NotifyDetailsError = "The Notify selection changed during editing.";
		return false;
	}

	// 확정한 필드만 원본 복사본에 반영함.
	FAnimNotifyEvent Event = NotifyOriginalEvent;

	switch (Field)
	{
	case ENotifyDetailsField::Name:
		if (NotifyNameBuffer.IsEmpty() || NotifyNameBuffer[0] == '\0')
		{
			NotifyDetailsError = "Notify name cannot be empty.";
			return false;
		}

		Event.NotifyName = FName(NotifyNameBuffer.GetData());
		break;

	case ENotifyDetailsField::TriggerTime:
		Event.TriggerTime = NotifyTriggerTime;
		break;

	case ENotifyDetailsField::Duration:
		Event.Duration = NotifyDuration;
		break;

	case ENotifyDetailsField::SoundAsset:
		Event.Sound.AssetPath = NotifySound.AssetPath;
		break;

	case ENotifyDetailsField::SoundVolume:
		Event.Sound.Volume = NotifySound.Volume;
		break;

	case ENotifyDetailsField::SoundPitch:
		Event.Sound.Pitch = NotifySound.Pitch;
		break;

	case ENotifyDetailsField::ShakeStrength:
		Event.CameraShake.Strength = NotifyCameraShake.Strength;
		break;

	case ENotifyDetailsField::ShakeDuration:
		Event.CameraShake.Duration = NotifyCameraShake.Duration;
		break;

	default:
		return false;
	}

	const float Length = Editor.GetPlaybackLength();
	const float EndTime = Event.TriggerTime + Event.Duration;

	if (Event.NotifyName.IsNone())
	{
		NotifyDetailsError = "Notify name cannot be None.";
		return false;
	}

	if (!std::isfinite(Event.TriggerTime) || !std::isfinite(Event.Duration) || !std::isfinite(EndTime) || Event.TriggerTime < 0.0f || Event.Duration < 0.0f || EndTime > Length)
	{
		NotifyDetailsError = "Notify time and duration must fit within the Sequence.";
		return false;
	}

	// 입력 시작 원본과 비교하여 다른 경로의 변경을 덮어쓰지 않음.
	if (!Editor.UpdateSelectedNotify(Event, NotifyOriginalEvent))
	{
		NotifyDetailsError = Editor.GetNotifyEditState().GetErrorMessage();
		return false;
	}

	NotifyOriginalEvent = Event;
	NotifyDetailsError.clear();
	return true;
}

bool FAnimationDetailsPanel::DrawNotifySoundPicker()
{
	const char* CurrentSound = NotifySound.AssetPath.empty() ? "None" : NotifySound.AssetPath.c_str();
	if (!ImGui::BeginCombo("Sound", CurrentSound))
	{
		return false;
	}

	if (ImGui::IsWindowAppearing())
	{
		NotifySoundPaths.Reset();
		const std::filesystem::path AssetRoot = "Assets";
		std::error_code Error;
		for (std::filesystem::recursive_directory_iterator It(AssetRoot, std::filesystem::directory_options::skip_permission_denied, Error), End; !Error && It != End; It.increment(Error))
		{
			std::error_code FileError;
			if (!It->is_regular_file(FileError)) continue;
			const auto Bytes = It->path().lexically_relative(AssetRoot).generic_u8string();
			const FString AssetPath(Bytes.begin(), Bytes.end());
			if (FAnimationAssetIO::IsAssetReference(AssetPath, ".wav") || FAnimationAssetIO::IsAssetReference(AssetPath, ".mp3"))
			{
				NotifySoundPaths.Add(AssetPath);
			}
		}
		std::sort(NotifySoundPaths.begin(), NotifySoundPaths.end());
	}

	bool bChanged = ImGui::Selectable("None", NotifySound.AssetPath.empty()) && !NotifySound.AssetPath.empty();
	if (bChanged) NotifySound.AssetPath.clear();
	for (const FString& AssetPath : NotifySoundPaths)
	{
		const bool bSelected = NotifySound.AssetPath == AssetPath;
		if (ImGui::Selectable(AssetPath.c_str(), bSelected) && !bSelected)
		{
			NotifySound.AssetPath = AssetPath;
			bChanged = true;
		}
		if (bSelected) ImGui::SetItemDefaultFocus();
	}
	ImGui::EndCombo();
	return bChanged;
}

void FAnimationDetailsPanel::DrawNotifyDetails()
{
	const FAnimationNotifyEditState& State = Editor.GetNotifyEditState();
	const uint32 SelectedEventId = State.GetSelectedEventId();
	FAnimNotifyEvent CurrentEvent{};

	if (!Editor.TryGetNotifyEvent(SelectedEventId, CurrentEvent))
	{
		Editor.ClearNotifySelection();
		CancelNotifyDetails();
		ImGui::TextDisabled("The selected Notify is no longer available.");
		return;
	}

	const FString SequencePath = Editor.GetCurrentSequencePath();

	if (NotifySequencePath != SequencePath || NotifyEventId != SelectedEventId || NotifyNameBuffer.IsEmpty())
	{
		NotifySequencePath = SequencePath;
		NotifyEventId = SelectedEventId;
		LoadNotifyDetails(CurrentEvent);
	}

	const bool bCanEdit = Editor.CanEditNotifies() && !State.IsDragging();

	if (!bCanEdit)
	{
		ActiveNotifyField = ENotifyDetailsField::None;
	}

	if (ActiveNotifyField == ENotifyDetailsField::None)
	{
		NotifyOriginalEvent = CurrentEvent;
	}

	const FAnimNotifyEvent DisplayEvent = State.IsDragging() ? State.GetDragPreviewEvent() : CurrentEvent;
	SynchronizeNotifyFields(DisplayEvent);

	ImGui::PushID(NotifySequencePath.c_str());
	ImGui::PushID(static_cast<int>(NotifyEventId));
	ImGui::BeginDisabled(!bCanEdit);

	ENotifyDetailsField NextActiveField = ENotifyDetailsField::None;
	TArray<ENotifyDetailsField> CommittedFields;
	const auto TrackInput = [&NextActiveField, &CommittedFields](ENotifyDetailsField Field, bool bEntered = false)
	{
		if (ImGui::IsItemActive()) NextActiveField = Field;
		if (bEntered || ImGui::IsItemDeactivatedAfterEdit()) CommittedFields.Add(Field);
	};

	const bool bNameEntered = ImGui::InputText("Name", NotifyNameBuffer.GetData(), NotifyNameBuffer.Num(), ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackResize, ResizeAnimationNotifyDetailsNameBuffer, &NotifyNameBuffer);
	TrackInput(ENotifyDetailsField::Name, bNameEntered);

	ImGui::InputFloat("Start Time (s)", &NotifyTriggerTime, 0.01f, 0.1f, "%.3f");
	TrackInput(ENotifyDetailsField::TriggerTime);

	const char* NotifyType = "Named Event";
	if (CurrentEvent.Kind == EAnimNotifyKind::PlaySound)
	{
		NotifyType = "Play Sound";
		if (DrawNotifySoundPicker()) CommittedFields.Add(ENotifyDetailsField::SoundAsset);
		ImGui::InputFloat("Volume", &NotifySound.Volume, 0.1f);
		TrackInput(ENotifyDetailsField::SoundVolume);
		ImGui::InputFloat("Pitch", &NotifySound.Pitch, 0.1f);
		TrackInput(ENotifyDetailsField::SoundPitch);
	}
	else if (CurrentEvent.Kind == EAnimNotifyKind::CameraShake)
	{
		NotifyType = "Camera Shake";
		ImGui::InputFloat("Strength", &NotifyCameraShake.Strength, 0.1f);
		TrackInput(ENotifyDetailsField::ShakeStrength);
		ImGui::InputFloat("Shake Duration (s)", &NotifyCameraShake.Duration, 0.05f);
		TrackInput(ENotifyDetailsField::ShakeDuration);
	}
	else
	{
		ImGui::InputFloat("Duration (s)", &NotifyDuration, 0.01f, 0.1f, "%.3f");
		TrackInput(ENotifyDetailsField::Duration);
		if (NotifyDuration > 0.0f) NotifyType = "Named Event State";
	}

	ImGui::EndDisabled();
	ImGui::PopID();
	ImGui::PopID();

	const bool bEscapePressed = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && ImGui::IsKeyPressed(ImGuiKey_Escape, false);

	if (bCanEdit && bEscapePressed && (ActiveNotifyField != ENotifyDetailsField::None || NextActiveField != ENotifyDetailsField::None))
	{
		LoadNotifyDetails(CurrentEvent);
	}
	else if (bCanEdit)
	{
		// 위젯을 모두 그린 뒤 입력이 확정된 필드만 반영함.
		for (ENotifyDetailsField Field : CommittedFields)
		{
			if (!CommitNotifyField(Field)) break;
		}

		if (!CommittedFields.IsEmpty() && NextActiveField != ENotifyDetailsField::None)
		{
			FAnimNotifyEvent LatestEvent{};

			if (Editor.TryGetNotifyEvent(NotifyEventId, LatestEvent))
			{
				NotifyOriginalEvent = LatestEvent;
			}
		}

		ActiveNotifyField = NextActiveField;
	}

	const float EndTime = NotifyTriggerTime + NotifyDuration;
	ImGui::Text("Type: %s", NotifyType);

	if (std::isfinite(EndTime))
	{
		ImGui::Text("End Time: %.3f s", EndTime);
	}
	else
	{
		ImGui::TextDisabled("End Time: invalid");
	}

	ImGui::TextDisabled("Sequence Length: %.3f s", Editor.GetPlaybackLength());

	if (!bCanEdit)
	{
		ImGui::TextDisabled("Read Only");
	}

	if (!NotifyDetailsError.empty())
	{
		ImGui::TextWrapped("%s", NotifyDetailsError.c_str());
	}
}

void FAnimationDetailsPanel::DrawBoneDetails()
{
	const int32 BoneIndex = Editor.GetSelectedBoneIndex();
	const TArray<FMeshBoneInfo>& Bones = Editor.GetPreviewBones();
	if (!Bones.IsValidIndex(BoneIndex))
	{
		ImGui::TextDisabled("Select a bone in Skeleton Tree.");
		return;
	}

	const FMeshBoneInfo& Bone = Bones[BoneIndex];
	ImGui::Text("Name: %s", Bone.Name.c_str());
	ImGui::Text("Index: %d", BoneIndex);
	if (Bones.IsValidIndex(Bone.ParentIndex))
	{
		ImGui::Text("Parent: %s", Bones[Bone.ParentIndex].Name.c_str());
	}
	else
	{
		ImGui::TextUnformatted("Parent: None");
	}
	ImGui::Text("Children: %d", Editor.GetChildBoneIndices(BoneIndex).Num());
	ImGui::Separator();
	ImGui::TextUnformatted("Local Transform");

	FTransform Transform;
	if (!Editor.GetSelectedBoneLocalTransform(Transform))
	{
		ImGui::TextDisabled("Transform: Unavailable");
		return;
	}

	// 현재 포즈의 부모 기준 값을 표시하며 Rotation은 도 단위의 Pitch/Yaw/Roll임.
	ImGui::Text("Location: (%.3f, %.3f, %.3f)", Transform.Location.X, Transform.Location.Y, Transform.Location.Z);
	ImGui::Text("Rotation (P/Y/R): (%.3f, %.3f, %.3f)", Transform.Rotation.Pitch, Transform.Rotation.Yaw, Transform.Rotation.Roll);
	ImGui::Text("Scale: (%.3f, %.3f, %.3f)", Transform.Scale.X, Transform.Scale.Y, Transform.Scale.Z);
	ImGui::TextDisabled("Read Only");
}
