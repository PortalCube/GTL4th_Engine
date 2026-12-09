#include "EnginePCH.h"
#include "AnimationSequenceEditor.h"
#include "AnimationNotifyEditSession.h"

#include "Animation/AnimSequence.h"
#include "Animation/AnimationAssetIO.h"
#include "Animation/AnimNotifies/AnimNotifyReceiver.h"
#include "Asset/AssetUtils.h"
#include "Components/SkeletalMeshComponent.h"
#include "Editor/HitoriEd/EditorEngine.h"

// ---- Sequence 자산 설정 (Root Motion) ----
// Notify 편집과 같은 규칙을 따름: PIE 중에는 막고, 바뀐 경우에만 자산별 Dirty를 기록하며 저장은 File > Save가 함.

bool FAnimationSequenceEditor::SetSequenceRootMotionEnabled(bool bEnabled)
{
	if (!CanEditNotifies())
	{
		return false;
	}
	if (Sequence->IsRootMotionEnabled() == bEnabled)
	{
		return true;
	}
	Sequence->SetRootMotionEnabled(bEnabled);
	MarkNotifyAssetDirty();
	return true;
}

bool FAnimationSequenceEditor::SetSequenceRootMotionRootLock(ERootMotionRootLock Lock)
{
	if (!CanEditNotifies())
	{
		return false;
	}
	if (Sequence->GetRootMotionRootLock() == Lock)
	{
		return true;
	}
	Sequence->SetRootMotionRootLock(Lock);
	MarkNotifyAssetDirty();
	return true;
}

void FAnimationSequenceEditor::BindPreviewNotifyReceiver(USkeletalMeshComponent& Component)
{
	AActor* PreviewActor = Component.GetOwner();
	if (!PreviewActor)
	{
		return;
	}

	const auto Receiver = [this](USkeletalMeshComponent&, const FAnimNotifyContext& Context)
	{
		RecordPreviewNotify(Context);
	};
	BindActorAnimNotify(*PreviewActor, Receiver);
}

void FAnimationSequenceEditor::RecordPreviewNotify(const FAnimNotifyContext& Context)
{
	constexpr int32 HistoryLimit = 128;
	if (PreviewNotifyHistory.Num() >= HistoryLimit)
	{
		PreviewNotifyHistory.RemoveAt(0);
	}
	PreviewNotifyHistory.Add(Context);
}

bool FAnimationSequenceEditor::CanEditNotifies() const
{
	// 메시 없이도 편집할 수 있지만 PIE 중에는 자산 변경을 막음.
	return !IsCloseRequested() && Sequence && HasSequenceData() && !GetCurrentSequencePath().empty() && !EditorEngine.IsPlaying();
}

bool FAnimationSequenceEditor::IsNotifyAssetDirty() const
{
	return GAnimationNotifyEditSession.IsDirty(GetCurrentSequencePath());
}

bool FAnimationSequenceEditor::SaveNotifyChanges(FString& OutError)
{
	OutError.clear();
	const FString AssetKey = GetCurrentSequencePath();
	if (!GAnimationNotifyEditSession.IsDirty(AssetKey))
	{
		return true;
	}

	const FString FilePath = FAssetUtils::ResolveAssetFilePath(AssetKey);
	if (!Sequence || FilePath.empty())
	{
		OutError = "Could not resolve the Animation Sequence file.";
		return false;
	}
	if (!FAnimationAssetIO::SaveSequence(FilePath, *Sequence, OutError))
	{
		return false;
	}

	// 파일 교체에 성공한 뒤 공유 미저장 기록을 해제함.
	GAnimationNotifyEditSession.MarkSaved(AssetKey);
	return true;
}

void FAnimationSequenceEditor::MarkNotifyAssetDirty()
{
	// 실제 자산 변경에 성공한 경로에서 호출함.
	GAnimationNotifyEditSession.MarkDirty(GetCurrentSequencePath());
}

bool FAnimationSequenceEditor::PrepareNotifyEdit()
{
	if (!CanEditNotifies())
	{
		NotifyEditState.SetErrorMessage("Notify editing requires a valid Sequence outside PIE.");
		return false;
	}

	PausePreview();
	EndScrubbing();

	return true;
}

bool FAnimationSequenceEditor::AreNotifyEventsEqual(const FAnimNotifyEvent& Left, const FAnimNotifyEvent& Right) const
{
	// 표시 이름의 대소문자 변경도 비교에 포함함.
	const bool bSamePlacement = Left.EventId == Right.EventId && Left.NotifyName.ToString() == Right.NotifyName.ToString() && Left.TriggerTime == Right.TriggerTime && Left.Duration == Right.Duration;
	return bSamePlacement && Left.Kind == Right.Kind && Left.Sound == Right.Sound && Left.CameraShake == Right.CameraShake;
}

bool FAnimationSequenceEditor::ApplyNotifyUpdate(const FAnimNotifyEvent& Event, const FAnimNotifyEvent& ExpectedEvent)
{
	// 상태 객체의 멤버를 참조한 입력도 선택 갱신 전에 보존함.
	const FAnimNotifyEvent UpdatedEvent = Event;
	const FAnimNotifyEvent OriginalEvent = ExpectedEvent;

	if (!PrepareNotifyEdit())
	{
		return false;
	}

	if (UpdatedEvent.EventId == 0 || UpdatedEvent.EventId != OriginalEvent.EventId || UpdatedEvent.EventId != NotifyEditState.GetSelectedEventId())
	{
		NotifyEditState.SetErrorMessage("The update must match the selected Notify.");
		return false;
	}

	FAnimNotifyEvent CurrentEvent{};
	if (!TryGetNotifyEvent(UpdatedEvent.EventId, CurrentEvent))
	{
		NotifyEditState.ClearNotifySelection();
		NotifyEditState.SetErrorMessage("The selected Notify is no longer available.");
		return false;
	}

	// 편집 중 다른 경로에서 바뀐 값을 덮어쓰지 않음.
	if (!AreNotifyEventsEqual(CurrentEvent, OriginalEvent))
	{
		NotifyEditState.SelectNotify(CurrentEvent);
		NotifyEditState.SetErrorMessage("The Notify changed during editing. Select it again and retry.");
		return false;
	}

	// 변화가 없으면 선택만 정리하고 Dirty는 기록하지 않음.
	if (AreNotifyEventsEqual(CurrentEvent, UpdatedEvent))
	{
		NotifyEditState.SelectNotify(CurrentEvent);
		return true;
	}

	FString Error;
	if (!Sequence->UpdateNotify(UpdatedEvent.EventId, UpdatedEvent, Error))
	{
		NotifyEditState.SetErrorMessage(Error);
		return false;
	}

	// 자산 변경 성공 후에만 Dirty와 편집 상태를 갱신함.
	MarkNotifyAssetDirty();
	NotifyEditState.SelectNotify(UpdatedEvent);

	return true;
}

bool FAnimationSequenceEditor::AddNotify(FAnimNotifyEvent Event)
{
	if (!PrepareNotifyEdit())
	{
		return false;
	}

	uint32 NewEventId = 0;
	FString Error;

	// 이름·시간 검증과 ID 발급은 기존 자산 API에 맡김.
	if (!Sequence->AddNotify(Event, NewEventId, Error))
	{
		NotifyEditState.SetErrorMessage(Error);
		return false;
	}

	Event.EventId = NewEventId;

	MarkNotifyAssetDirty();
	NotifyEditState.SelectNotify(Event);

	return true;
}

bool FAnimationSequenceEditor::UpdateSelectedNotify(const FAnimNotifyEvent& Event)
{
	// 드래그 결과는 별도의 확정 경로로 처리함.
	if (NotifyEditState.IsDragging())
	{
		NotifyEditState.SetErrorMessage("Finish the Notify drag before applying Details.");
		return false;
	}

	FAnimNotifyEvent CurrentEvent{};
	if (!TryGetNotifyEvent(NotifyEditState.GetSelectedEventId(), CurrentEvent))
	{
		NotifyEditState.ClearNotifySelection();
		NotifyEditState.SetErrorMessage("The selected Notify is no longer available.");
		return false;
	}

	return ApplyNotifyUpdate(Event, CurrentEvent);
}

bool FAnimationSequenceEditor::UpdateSelectedNotify(const FAnimNotifyEvent& Event, const FAnimNotifyEvent& ExpectedEvent)
{
	if (NotifyEditState.IsDragging())
	{
		NotifyEditState.SetErrorMessage("Finish the Notify drag before editing Details.");
		return false;
	}

	return ApplyNotifyUpdate(Event, ExpectedEvent);
}

bool FAnimationSequenceEditor::DeleteSelectedNotify()
{
	if (!PrepareNotifyEdit())
	{
		return false;
	}

	const uint32 EventId = NotifyEditState.GetSelectedEventId();
	FAnimNotifyEvent CurrentEvent{};

	if (!TryGetNotifyEvent(EventId, CurrentEvent))
	{
		NotifyEditState.ClearNotifySelection();
		NotifyEditState.SetErrorMessage("The selected Notify is no longer available.");
		return false;
	}

	if (!Sequence->RemoveNotify(EventId))
	{
		NotifyEditState.SetErrorMessage("Could not remove the selected Notify.");
		return false;
	}

	// 삭제 성공 후 선택과 드래그를 함께 정리함.
	MarkNotifyAssetDirty();
	NotifyEditState.ClearNotifySelection();

	return true;
}

bool FAnimationSequenceEditor::CommitNotifyDrag()
{
	if (!NotifyEditState.IsDragging())
	{
		NotifyEditState.SetErrorMessage("There is no active Notify drag.");
		return false;
	}

	// 공통 함수가 선택 상태를 갱신하기 전에 두 값을 복사함.
	const FAnimNotifyEvent OriginalEvent = NotifyEditState.GetDragOriginalEvent();
	const FAnimNotifyEvent PreviewEvent = NotifyEditState.GetDragPreviewEvent();
	const bool bApplied = ApplyNotifyUpdate(PreviewEvent, OriginalEvent);

	// 실패해도 드래그는 종료하고 오류 메시지는 유지함.
	EndNotifyDrag();

	return bApplied;
}

bool FAnimationSequenceEditor::TryGetNotifyEvent(uint32 EventId, FAnimNotifyEvent& OutEvent) const
{
	// 실패했을 때 호출자가 이전 조회 결과를 사용하지 않도록 비움.
	OutEvent = FAnimNotifyEvent{};

	// 종료 중이거나 Sequence와 유효한 ID가 없으면 조회하지 않음.
	if (IsCloseRequested() || !Sequence || EventId == 0)
	{
		return false;
	}

	// 배열 순서가 바뀌어도 저장 ID로 같은 이벤트를 찾음.
	for (const FAnimNotifyEvent& Event : Sequence->GetNotifies())
	{
		if (Event.EventId == EventId)
		{
			// 배열 원소의 포인터 대신 복사본을 전달함.
			// 이후 이벤트 추가·삭제로 배열이 변경되어도 안전함.
			OutEvent = Event;
			return true;
		}
	}

	return false;
}

bool FAnimationSequenceEditor::SelectNotify(uint32 EventId)
{
	// 패널이 전달한 ID를 현재 Sequence에서 다시 확인함.
	// EventId는 클립 안에서만 유일하므로 현재 자산을 기준으로 조회함.
	FAnimNotifyEvent Event{};
	if (!TryGetNotifyEvent(EventId, Event))
	{
		NotifyEditState.SetErrorMessage("The Notify was not found in the current Sequence.");
		return false;
	}

	// 선택 ID와 Details 복사본을 함께 갱신함.
	// 상태 객체가 기존 드래그를 정리하고 표시 대상을 전환함.
	NotifyEditState.SelectNotify(Event);

	// SelectedBoneIndex는 변경하지 않음.
	// Notify를 선택해도 기존 본 강조와 Heatmap을 유지함.
	return true;
}

void FAnimationSequenceEditor::ClearNotifySelection()
{
	// 선택 해제와 드래그 정리를 상태 객체에 맡김.
	// 본 Details를 표시 중이면 해당 표시 대상은 유지됨.
	NotifyEditState.ClearNotifySelection();
}

bool FAnimationSequenceEditor::UpdateNotifyDraft(const FAnimNotifyEvent& Event)
{
	// Details가 편집 중인 이벤트가 자산에 남아 있는지 확인함.
	// 선택 이후 다른 편집 경로에서 삭제됐을 수 있음.
	FAnimNotifyEvent CurrentEvent{};
	if (!TryGetNotifyEvent(NotifyEditState.GetSelectedEventId(), CurrentEvent))
	{
		NotifyEditState.SetErrorMessage("The selected Notify is no longer available.");
		return false;
	}

	// 입력값의 ID 일치 여부와 드래그 진행 여부는 상태 객체가 확인함.
	// CurrentEvent로 입력값을 덮어쓰지 않고 전달받은 복사본을 사용함.
	return NotifyEditState.UpdateDraftEvent(Event);
}

bool FAnimationSequenceEditor::BeginNotifyDrag(uint32 EventId, EAnimationNotifyDragMode Mode, float MouseX)
{
	// 드래그 시작 시점의 실제 자산 값을 원본으로 사용함.
	FAnimNotifyEvent Event{};
	if (!TryGetNotifyEvent(EventId, Event))
	{
		NotifyEditState.SetErrorMessage("The Notify to drag was not found.");
		return false;
	}

	// 모드와 시작 좌표를 확인하고 원본·임시 결과를 함께 준비함.
	// 준비에 실패하면 기존 재생 상태를 변경하지 않음.
	if (!NotifyEditState.BeginDrag(Event, Mode, MouseX))
	{
		return false;
	}

	// 드래그 중 재생 시각과 스크럽 입력이 함께 움직이지 않게 함.
	// 메시가 없어 재생할 수 없는 경우에도 Notify 선택은 유지됨.
	PausePreview();
	EndScrubbing();

	return true;
}

bool FAnimationSequenceEditor::UpdateNotifyDragPreview(const FAnimNotifyEvent& Event)
{
	// 드래그 도중 대상이 삭제됐는지 현재 자산에서 확인함.
	FAnimNotifyEvent CurrentEvent{};
	if (!TryGetNotifyEvent(NotifyEditState.GetSelectedEventId(), CurrentEvent))
	{
		// 존재하지 않는 대상의 드래그는 더 이상 진행하지 않음.
		NotifyEditState.ClearNotifySelection();
		NotifyEditState.SetErrorMessage("The Notify being dragged is no longer available.");
		return false;
	}

	// 드래그 진행 여부와 대상 ID는 상태 객체가 확인함.
	// 임시 결과만 변경하고 실제 Sequence에는 반영하지 않음.
	return NotifyEditState.UpdateDragPreviewEvent(Event);
}

void FAnimationSequenceEditor::EndNotifyDrag()
{
	// 자산 반영 또는 취소 처리가 끝난 뒤 호출함.
	// 이 함수만 호출하면 임시 결과가 폐기되며 자산은 그대로 유지됨.
	NotifyEditState.EndDrag();
}

void FAnimationSequenceEditor::SynchronizeNotifySelection()
{
	const uint32 SelectedEventId = NotifyEditState.GetSelectedEventId();

	// Notify 선택이 없으면 본 Details 등의 상태를 유지함.
	if (SelectedEventId == 0)
	{
		return;
	}

	// 배열 인덱스 대신 ID로 선택 대상의 존재 여부를 확인함.
	FAnimNotifyEvent CurrentEvent{};
	if (!TryGetNotifyEvent(SelectedEventId, CurrentEvent))
	{
		// 삭제된 이벤트의 선택과 드래그가 남지 않도록 정리함.
		NotifyEditState.ClearNotifySelection();
		NotifyEditState.SetErrorMessage("The selected Notify is no longer available.");
		return;
	}

	// 대상이 존재하면 현재 입력값을 유지함.
	// 매 Tick마다 SelectNotify를 호출하면 사용자의 입력과 드래그가
	// 초기화되므로 여기서는 자산 값을 복사본에 덮어쓰지 않음.
}

void FAnimationSequenceEditor::SetCurrentSequenceReference(UAnimSequence* InSequence)
{
	// 같은 Sequence의 메시만 교체하는 경우에는 선택을 유지함.
	if (Sequence == InSequence)
	{
		return;
	}

	// EventId는 클립 안에서만 유일함.
	// 다른 Sequence의 같은 ID를 이전 선택으로 오인하지 않도록
	// 선택·Details 입력·드래그를 모두 초기화함.
	NotifyEditState.Reset();

	// 실제 교체가 성공한 경로에서만 호출해야 함.
	// 자산 소유권은 AssetManager에 그대로 유지함.
	Sequence = InSequence;
}
