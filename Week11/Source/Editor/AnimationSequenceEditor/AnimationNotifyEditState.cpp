#include "EnginePCH.h"
#include "AnimationNotifyEditState.h"

#include <cmath>

void FAnimationNotifyEditState::Reset()
{
	// 멤버별 초기값을 중복 작성하지 않고 기본 상태로 되돌림.
	*this = FAnimationNotifyEditState{};
}

void FAnimationNotifyEditState::EndDrag()
{
	// 드래그에만 필요한 정보를 제거함.
	// 현재 선택과 Details 입력값은 유지함.
	DragMode = EAnimationNotifyDragMode::None;
	DragStartMouseX = 0.0f;
	DragOriginalEvent = FAnimNotifyEvent{};
	DragPreviewEvent = FAnimNotifyEvent{};
}

void FAnimationNotifyEditState::ClearNotifySelection()
{
	// 선택한 이벤트가 없어지면 해당 드래그도 함께 종료함.
	EndDrag();

	SelectedEventId = 0;
	DraftEvent = FAnimNotifyEvent{};
	ErrorMessage.clear();

	// 본 Details를 표시 중이라면 그 상태는 유지함.
	if (DetailsTarget == EAnimationDetailsTarget::Notify)
	{
		DetailsTarget = EAnimationDetailsTarget::None;
	}
}

void FAnimationNotifyEditState::SelectNotify(const FAnimNotifyEvent& Event)
{
	// ID가 할당된 자산 이벤트만 선택 대상으로 사용함.
	if (Event.EventId == 0)
	{
		ClearNotifySelection();
		ErrorMessage = "Cannot select a Notify with an unassigned EventId.";
		return;
	}

	// Event가 이 객체의 드래그 멤버를 참조할 수 있으므로,
	// EndDrag로 초기화하기 전에 값을 복사함.
	const FAnimNotifyEvent SelectedEvent = Event;

	EndDrag();

	// 선택 ID와 Details 복사본을 함께 갱신함.
	SelectedEventId = SelectedEvent.EventId;
	DraftEvent = SelectedEvent;
	DetailsTarget = EAnimationDetailsTarget::Notify;
	ErrorMessage.clear();
}

void FAnimationNotifyEditState::SelectBoneDetails()
{
	// Notify 편집을 정리하고 표시 대상만 본으로 변경함.
	// Viewer의 선택 본 인덱스에는 접근하지 않음.
	ClearNotifySelection();
	DetailsTarget = EAnimationDetailsTarget::Bone;
}

bool FAnimationNotifyEditState::UpdateDraftEvent(const FAnimNotifyEvent& Event)
{
	// 선택한 이벤트의 입력값만 변경할 수 있도록 확인함.
	if (DetailsTarget != EAnimationDetailsTarget::Notify || SelectedEventId == 0 || Event.EventId != SelectedEventId)
	{
		ErrorMessage = "The Details input must match the selected Notify.";
		return false;
	}

	// Details와 드래그가 동시에 서로 다른 값을 만들지 않도록 함.
	if (IsDragging())
	{
		ErrorMessage = "Finish the Notify drag before editing Details.";
		return false;
	}

	// 입력용 복사본만 변경함.
	// 이름과 시간 범위의 최종 검증은 자산 API에서 수행함.
	DraftEvent = Event;
	ErrorMessage.clear();

	return true;
}

bool FAnimationNotifyEditState::BeginDrag(const FAnimNotifyEvent& Event, EAnimationNotifyDragMode Mode, float MouseX)
{
	// 자산에 등록된 이벤트만 드래그 대상으로 사용함.
	if (Event.EventId == 0)
	{
		ErrorMessage = "Cannot drag a Notify with an unassigned EventId.";
		return false;
	}

	// 실제 편집 동작으로 정의된 모드만 허용함.
	if (Mode != EAnimationNotifyDragMode::Move && Mode != EAnimationNotifyDragMode::ResizeStart && Mode != EAnimationNotifyDragMode::ResizeEnd)
	{
		ErrorMessage = "Select a valid Notify drag mode.";
		return false;
	}

	// 잘못된 좌표가 시간 계산에 전파되지 않도록 확인함.
	if (!std::isfinite(MouseX))
	{
		ErrorMessage = "The drag start position must be finite.";
		return false;
	}

	// 일회성 마커는 이동만 허용함.
	// 지속시간을 만드는 작업은 Details에서 처리함.
	if (Mode != EAnimationNotifyDragMode::Move && (!std::isfinite(Event.Duration) || Event.Duration <= 0.0f))
	{
		ErrorMessage = "Only a Notify with a valid duration can be resized.";
		return false;
	}

	// 선택 변경으로 내부 멤버가 초기화되어도 원본을 유지함.
	const FAnimNotifyEvent DragEvent = Event;

	// Timeline의 드래그 대상과 Details의 선택을 일치시킴.
	SelectNotify(DragEvent);

	DragMode = Mode;
	DragStartMouseX = MouseX;
	DragOriginalEvent = DragEvent;
	DragPreviewEvent = DragEvent;

	return true;
}

bool FAnimationNotifyEditState::UpdateDragPreviewEvent(const FAnimNotifyEvent& Event)
{
	// 시작하지 않은 드래그에는 임시 결과를 적용하지 않음.
	if (!IsDragging())
	{
		ErrorMessage = "There is no active Notify drag.";
		return false;
	}

	// 드래그 도중 다른 이벤트로 대상이 바뀌지 않도록 확인함.
	if (Event.EventId != SelectedEventId)
	{
		ErrorMessage = "The drag preview must match the selected Notify.";
		return false;
	}

	// Timeline에 표시할 결과만 갱신함.
	// 원본은 유지하므로 다음 계산도 시작 시점에서 수행할 수 있음.
	DragPreviewEvent = Event;
	ErrorMessage.clear();

	return true;
}

bool FAnimationNotifyEditState::IsDragging() const
{
	// 모드와 별도의 bool 상태가 어긋나는 것을 방지함.
	return DragMode != EAnimationNotifyDragMode::None;
}

void FAnimationNotifyEditState::SetErrorMessage(const FString& Message)
{
	// Viewer가 자산 API에서 받은 오류를 UI에 전달함.
	ErrorMessage = Message;
}
