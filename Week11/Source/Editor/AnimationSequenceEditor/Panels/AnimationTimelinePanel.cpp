#include "EnginePCH.h"
#include "AnimationTimelinePanel.h"
#include "Animation/AnimSequence.h"
#include "Editor/AnimationSequenceEditor/AnimationSequenceEditor.h"
#include <algorithm>
#include <cmath>

FAnimationTimelinePanel::FAnimationTimelinePanel(FAnimationSequenceEditor& InEditor)
	: FAnimationSequenceEditorPanel(InEditor, "Timeline")
{
}

float FAnimationTimelinePanel::TimeToScreenX(float Time, float TrackLeft, float TrackWidth, float Length) const
{
	// 길이가 0이거나 입력이 유효하지 않으면 시작 위치를 사용함.
	if (!std::isfinite(Time) || !std::isfinite(TrackWidth) || TrackWidth <= 0.0f || !std::isfinite(Length) || Length <= 0.0f)
	{
		return TrackLeft;
	}

	const float Alpha = std::clamp(Time / Length, 0.0f, 1.0f);
	return TrackLeft + Alpha * TrackWidth;
}

float FAnimationTimelinePanel::ScreenXToTime(float ScreenX, float TrackLeft, float TrackWidth, float Length) const
{
	if (!std::isfinite(ScreenX) || !std::isfinite(TrackWidth) || TrackWidth <= 0.0f || !std::isfinite(Length) || Length <= 0.0f)
	{
		return 0.0f;
	}

	const float Alpha = std::clamp((ScreenX - TrackLeft) / TrackWidth, 0.0f, 1.0f);
	return Alpha * Length;
}

int32 FAnimationTimelinePanel::BuildNotifyRows(float TrackWidth, float Length, TArray<int32>& OutRows) const
{
	OutRows.Reset();

	const UAnimSequence* Sequence = Editor.GetSequence();
	if (!Sequence || !std::isfinite(TrackWidth) || TrackWidth <= 0.0f || !std::isfinite(Length) || Length < 0.0f)
	{
		return 0;
	}

	const TArray<FAnimNotifyEvent>& Events = Sequence->GetNotifies();
	TArray<int32> SortedIndices;
	OutRows.SetNum(Events.Num());

	// 자산 배열 대신 표시할 원소의 인덱스만 정렬함.
	for (int32 EventIndex = 0; EventIndex < Events.Num(); ++EventIndex)
	{
		OutRows[EventIndex] = -1;

		const FAnimNotifyEvent& Event = Events[EventIndex];
		const float EndTime = Event.TriggerTime + Event.Duration;

		if (!std::isfinite(Event.TriggerTime) || !std::isfinite(Event.Duration) || !std::isfinite(EndTime) || Event.TriggerTime < 0.0f || Event.Duration < 0.0f || EndTime > Length)
		{
			continue;
		}

		SortedIndices.Add(EventIndex);
	}

	std::sort(SortedIndices.begin(), SortedIndices.end(), [&Events](int32 LeftIndex, int32 RightIndex)
	{
		const FAnimNotifyEvent& Left = Events[LeftIndex];
		const FAnimNotifyEvent& Right = Events[RightIndex];

		if (Left.TriggerTime != Right.TriggerTime)
		{
			return Left.TriggerTime < Right.TriggerTime;
		}

		return Left.EventId < Right.EventId;
	});

	const float MarkerHalfWidth = 5.0f;
	const float LabelPadding = 4.0f;
	const float MaximumLabelWidth = 120.0f;
	const float ItemSpacing = 6.0f;

	TArray<float> RowRightEdges;

	for (int32 EventIndex : SortedIndices)
	{
		const FAnimNotifyEvent& Event = Events[EventIndex];
		const float StartX = TimeToScreenX(Event.TriggerTime, 0.0f, TrackWidth, Length);
		const float EndX = TimeToScreenX(Event.TriggerTime + Event.Duration, 0.0f, TrackWidth, Length);

		const FString Name = Event.NotifyName.ToString();
		const float LabelWidth = std::min(ImGui::CalcTextSize(Name.c_str()).x, MaximumLabelWidth);
		const float ItemLeft = StartX - MarkerHalfWidth;
		const float LabelRight = StartX + MarkerHalfWidth + LabelPadding + LabelWidth;
		const float ItemRight = std::max(EndX + MarkerHalfWidth, LabelRight);

		// 마커와 이름까지 겹치지 않는 첫 번째 행을 찾음.
		int32 RowIndex = 0;

		while (RowIndex < RowRightEdges.Num())
		{
			if (ItemLeft >= RowRightEdges[RowIndex] + ItemSpacing)
			{
				break;
			}

			++RowIndex;
		}

		if (RowIndex == RowRightEdges.Num())
		{
			RowRightEdges.Add(ItemRight);
		}
		else
		{
			RowRightEdges[RowIndex] = ItemRight;
		}

		OutRows[EventIndex] = RowIndex;
	}

	return RowRightEdges.Num();
}

void FAnimationTimelinePanel::ResetNotifyDragLayout()
{
	NotifyDragSequencePath.clear();
	FrozenNotifyRows.Reset();

	NotifyDragTrackLeft = 0.0f;
	NotifyDragTrackWidth = 0.0f;
	NotifyDragLength = 0.0f;
	NotifyDragRowCount = 0;
	bNotifyDragMoved = false;
}

int32 FAnimationTimelinePanel::GetNotifyRowLayout(float TrackWidth, float Length, TArray<int32>& OutRows)
{
	if (!Editor.GetNotifyEditState().IsDragging() || NotifyDragSequencePath.empty())
	{
		ResetNotifyDragLayout();
		return BuildNotifyRows(TrackWidth, Length, OutRows);
	}

	const UAnimSequence* Sequence = Editor.GetSequence();

	// 자산이나 시간 축이 달라지면 기존 드래그를 취소함.
	if (!Sequence || !Editor.CanEditNotifies() || NotifyDragSequencePath != Editor.GetCurrentSequencePath() || NotifyDragTrackWidth != TrackWidth || NotifyDragLength != Length)
	{
		CancelNotifyInteraction();
		return BuildNotifyRows(TrackWidth, Length, OutRows);
	}

	const TArray<FAnimNotifyEvent>& Events = Sequence->GetNotifies();

	if (Events.Num() != FrozenNotifyRows.Num())
	{
		CancelNotifyInteraction();
		return BuildNotifyRows(TrackWidth, Length, OutRows);
	}

	OutRows.SetNum(Events.Num());

	for (int32 EventIndex = 0; EventIndex < Events.Num(); ++EventIndex)
	{
		const int32* Row = FrozenNotifyRows.Find(Events[EventIndex].EventId);

		if (!Row)
		{
			CancelNotifyInteraction();
			return BuildNotifyRows(TrackWidth, Length, OutRows);
		}

		OutRows[EventIndex] = *Row;
	}

	return NotifyDragRowCount;
}

FAnimNotifyEvent FAnimationTimelinePanel::GetNotifyDisplayEvent(const FAnimNotifyEvent& Event) const
{
	const FAnimationNotifyEditState& State = Editor.GetNotifyEditState();

	if (State.IsDragging() && State.GetSelectedEventId() == Event.EventId && NotifyDragSequencePath == Editor.GetCurrentSequencePath())
	{
		return State.GetDragPreviewEvent();
	}

	return Event;
}

void FAnimationTimelinePanel::GetNotifyItemBounds(const FAnimNotifyEvent& Event, int32 RowIndex, const ImVec2& TrackMin, float TrackWidth, float Length, float RowHeight, ImVec2& OutMin, ImVec2& OutMax) const
{
	const float StartX = TimeToScreenX(Event.TriggerTime, TrackMin.x, TrackWidth, Length);
	const float EndX = TimeToScreenX(Event.TriggerTime + Event.Duration, TrackMin.x, TrackWidth, Length);
	const float RowTop = TrackMin.y + RowIndex * RowHeight;

	const FString Name = Event.NotifyName.ToString();
	const float LabelWidth = std::min(ImGui::CalcTextSize(Name.c_str()).x, 120.0f);
	const float LabelRight = StartX + 5.0f + 4.0f + LabelWidth;

	OutMin = ImVec2(StartX - 5.0f, RowTop);
	OutMax = ImVec2(std::max(EndX + 5.0f, LabelRight), RowTop + RowHeight);
}

bool FAnimationTimelinePanel::StartNotifyDrag(uint32 EventId, EAnimationNotifyDragMode Mode, const ImVec2& TrackMin, float TrackWidth, float Length, const TArray<int32>& Rows)
{
	const UAnimSequence* Sequence = Editor.GetSequence();

	if (!Sequence || !Editor.CanEditNotifies() || Length <= 0.0f || TrackWidth <= 0.0f || Rows.Num() != Sequence->GetNotifies().Num())
	{
		return false;
	}

	if (!Editor.BeginNotifyDrag(EventId, Mode, ImGui::GetIO().MousePos.x))
	{
		return false;
	}

	ResetNotifyDragLayout();

	NotifyDragSequencePath = Editor.GetCurrentSequencePath();
	NotifyDragTrackLeft = TrackMin.x;
	NotifyDragTrackWidth = TrackWidth;
	NotifyDragLength = Length;

	// 배열 인덱스 대신 EventId로 표시 행을 고정함.
	const TArray<FAnimNotifyEvent>& Events = Sequence->GetNotifies();

	for (int32 EventIndex = 0; EventIndex < Events.Num(); ++EventIndex)
	{
		FrozenNotifyRows.Add(Events[EventIndex].EventId, Rows[EventIndex]);
		NotifyDragRowCount = std::max(NotifyDragRowCount, Rows[EventIndex] + 1);
	}

	return true;
}

void FAnimationTimelinePanel::UpdateNotifyDrag(float MouseX, bool bTrackActive, bool bReleased)
{
	const FAnimationNotifyEditState& State = Editor.GetNotifyEditState();

	if (!State.IsDragging() || NotifyDragSequencePath.empty())
	{
		return;
	}

	if (!Editor.CanEditNotifies() || ImGui::GetIO().AppFocusLost || !std::isfinite(MouseX) || NotifyDragSequencePath != Editor.GetCurrentSequencePath() || (!bTrackActive && !bReleased))
	{
		CancelNotifyInteraction();
		return;
	}

	const float MouseDistance = std::abs(MouseX - State.GetDragStartMouseX());

	if (ImGui::IsMouseDragging(ImGuiMouseButton_Left) || MouseDistance >= ImGui::GetIO().MouseDragThreshold)
	{
		bNotifyDragMoved = true;
	}

	if (bNotifyDragMoved)
	{
		const FAnimNotifyEvent Original = State.GetDragOriginalEvent();
		FAnimNotifyEvent Preview = Original;
		const double DeltaTime = (static_cast<double>(MouseX) - State.GetDragStartMouseX()) * NotifyDragLength / NotifyDragTrackWidth;

		if (!std::isfinite(DeltaTime))
		{
			CancelNotifyInteraction();
			return;
		}

		const float OriginalEnd = Original.TriggerTime + Original.Duration;
		const float MinimumDuration = std::min(0.001f, Original.Duration);

		// 원본에서 매번 계산하여 누적 오차를 방지함.
		switch (State.GetDragMode())
		{
		case EAnimationNotifyDragMode::Move:
		{
			float LatestStart = std::max(0.0f, NotifyDragLength - Original.Duration);

			if (LatestStart + Original.Duration > NotifyDragLength)
			{
				LatestStart = std::nextafter(LatestStart, 0.0f);
			}

			Preview.TriggerTime = static_cast<float>(std::clamp(static_cast<double>(Original.TriggerTime) + DeltaTime, 0.0, static_cast<double>(LatestStart)));
			break;
		}

		case EAnimationNotifyDragMode::ResizeStart:
		{
			const float LatestStart = std::max(0.0f, OriginalEnd - MinimumDuration);
			Preview.TriggerTime = static_cast<float>(std::clamp(static_cast<double>(Original.TriggerTime) + DeltaTime, 0.0, static_cast<double>(LatestStart)));
			Preview.Duration = OriginalEnd - Preview.TriggerTime;
			break;
		}

		case EAnimationNotifyDragMode::ResizeEnd:
		{
			const float EarliestEnd = std::min(NotifyDragLength, Original.TriggerTime + MinimumDuration);
			const float NewEnd = static_cast<float>(std::clamp(static_cast<double>(OriginalEnd) + DeltaTime, static_cast<double>(EarliestEnd), static_cast<double>(NotifyDragLength)));
			Preview.Duration = NewEnd - Original.TriggerTime;
			break;
		}

		default:
			CancelNotifyInteraction();
			return;
		}

		// 반올림으로 종료 경계를 넘지 않도록 보정함.
		const float MaximumEnd = State.GetDragMode() == EAnimationNotifyDragMode::ResizeStart ? OriginalEnd : NotifyDragLength;

		if (State.GetDragMode() != EAnimationNotifyDragMode::Move && Preview.TriggerTime + Preview.Duration > MaximumEnd)
		{
			Preview.Duration = std::nextafter(Preview.Duration, 0.0f);
		}

		// 길이 조절로 지속형 이벤트가 일회성으로 바뀌지 않게 함.
		if (State.GetDragMode() != EAnimationNotifyDragMode::Move && Preview.Duration <= 0.0f)
		{
			Preview = Original;
		}

		if (!Editor.UpdateNotifyDragPreview(Preview))
		{
			CancelNotifyInteraction();
			return;
		}
	}

	if (bReleased)
	{
		QueueNotifyEdit(ENotifyEditRequest::CommitDrag, Editor.GetNotifyEditState().GetDragPreviewEvent());
	}
}

void FAnimationTimelinePanel::DrawNotifyContextMenu(bool bOpenPopup, float MouseTime, uint32 HoveredEventId)
{
	const ImGuiIO& IO = ImGui::GetIO();

	if (bOpenPopup && !IO.AppFocusLost && !Editor.IsScrubbing() && !Editor.GetNotifyEditState().IsDragging())
	{
		if (Editor.IsCloseRequested() || !Editor.HasSequenceData())
		{
			return;
		}

		const float Length = Editor.GetPlaybackLength();

		// 메뉴를 연 시점의 자산·위치·대상을 보관함.
		NotifyContextSequencePath = Editor.GetCurrentSequencePath();
		NotifyContextTime = std::isfinite(MouseTime) ? std::clamp(MouseTime, 0.0f, Length) : 0.0f;
		NotifyContextEventId = 0;

		FAnimNotifyEvent Event{};

		if (HoveredEventId != 0 && Editor.TryGetNotifyEvent(HoveredEventId, Event) && Editor.SelectNotify(HoveredEventId))
		{
			NotifyContextEventId = HoveredEventId;
		}
		else
		{
			Editor.ClearNotifySelection();
		}

		ImGui::OpenPopup("##NotifyContextMenu");
	}

	if (!ImGui::BeginPopup("##NotifyContextMenu"))
	{
		return;
	}

	// 다른 Sequence로 바뀌면 이전 메뉴의 요청을 받지 않음.
	if (NotifyContextSequencePath.empty() || NotifyContextSequencePath != Editor.GetCurrentSequencePath() || Editor.IsCloseRequested() || !Editor.HasSequenceData() || IO.AppFocusLost)
	{
		ImGui::CloseCurrentPopup();
		ImGui::EndPopup();
		return;
	}

	const float Length = Editor.GetPlaybackLength();
	const float AvailableDuration = std::max(0.0f, Length - NotifyContextTime);
	const bool bCanEdit = Editor.CanEditNotifies();

	FAnimNotifyEvent ContextEvent{};
	const bool bHasContextEvent = NotifyContextEventId != 0 && Editor.TryGetNotifyEvent(NotifyContextEventId, ContextEvent);

	const bool bValidTime = std::isfinite(NotifyContextTime) && NotifyContextTime >= 0.0f && NotifyContextTime <= Length;
	const auto AddAtCursor = [this](const char* Name, EAnimNotifyKind Kind, float Duration)
	{
		FAnimNotifyEvent Event{};
		Event.NotifyName = FName(Name);
		Event.TriggerTime = NotifyContextTime;
		Event.Duration = Duration;
		Event.Kind = Kind;
		QueueNotifyEdit(ENotifyEditRequest::Add, Event);
	};

	if (ImGui::BeginMenu("Add Notify", bCanEdit && bValidTime))
	{
		if (ImGui::MenuItem("Named Event")) AddAtCursor("NewNotify", EAnimNotifyKind::NamedEvent, 0.0f);
		if (ImGui::MenuItem("Play Sound")) AddAtCursor("Play Sound", EAnimNotifyKind::PlaySound, 0.0f);
		if (ImGui::MenuItem("Camera Shake")) AddAtCursor("Camera Shake", EAnimNotifyKind::CameraShake, 0.0f);
		ImGui::EndMenu();
	}
	if (ImGui::BeginMenu("Add Notify State", bCanEdit && bValidTime && AvailableDuration > 0.0f))
	{
		if (ImGui::MenuItem("Named Event")) AddAtCursor("NewNotifyState", EAnimNotifyKind::NamedEvent, std::min(0.2f, AvailableDuration));
		ImGui::EndMenu();
	}

	ImGui::Separator();

	if (bHasContextEvent)
	{
		const FString Name = ContextEvent.NotifyName.ToString();
		ImGui::Text("Selected: %s", Name.c_str());
	}

	if (ImGui::MenuItem("Delete Notify", "Del", false, bCanEdit && bHasContextEvent))
	{
		// 우클릭했던 대상을 기준으로 삭제 요청을 만듦.
		if (Editor.SelectNotify(NotifyContextEventId))
		{
			QueueNotifyEdit(ENotifyEditRequest::Delete, ContextEvent);
		}

		ImGui::CloseCurrentPopup();
	}

	ImGui::EndPopup();
}

void FAnimationTimelinePanel::QueueNotifyEdit(ENotifyEditRequest Request, const FAnimNotifyEvent& Event)
{
	if (Request == ENotifyEditRequest::None || PendingNotifyEditRequest != ENotifyEditRequest::None || !Editor.CanEditNotifies())
	{
		return;
	}

	if (Request != ENotifyEditRequest::Add && Event.EventId == 0)
	{
		return;
	}

	// 배열 원소를 참조하지 않고 대상과 자산 경로를 복사함.
	PendingNotifyEvent = Event;
	PendingNotifySequencePath = Editor.GetCurrentSequencePath();
	PendingNotifyEditRequest = Request;
}

void FAnimationTimelinePanel::ProcessPendingNotifyEdit()
{
	if (PendingNotifyEditRequest == ENotifyEditRequest::None)
	{
		return;
	}

	const ENotifyEditRequest Request = PendingNotifyEditRequest;
	const FAnimNotifyEvent Event = PendingNotifyEvent;
	const FString SequencePath = PendingNotifySequencePath;

	// 드래그 상태는 유지한 채 요청만 한 번 소비함.
	PendingNotifyEditRequest = ENotifyEditRequest::None;
	PendingNotifyEvent = FAnimNotifyEvent{};
	PendingNotifySequencePath.clear();

	if (SequencePath != Editor.GetCurrentSequencePath())
	{
		return;
	}

	if (!Editor.CanEditNotifies())
	{
		if (Request == ENotifyEditRequest::CommitDrag && Editor.GetNotifyEditState().GetSelectedEventId() == Event.EventId)
		{
			Editor.EndNotifyDrag();
		}

		return;
	}

	// 이벤트를 그리는 순회가 끝난 뒤 자산을 변경함.
	switch (Request)
	{
	case ENotifyEditRequest::Add:
		Editor.AddNotify(Event);
		break;

	case ENotifyEditRequest::Delete:
		if (Editor.GetNotifyEditState().GetSelectedEventId() == Event.EventId)
		{
			Editor.DeleteSelectedNotify();
		}
		break;

	case ENotifyEditRequest::CommitDrag:
		if (Editor.GetNotifyEditState().IsDragging() && Editor.GetNotifyEditState().GetSelectedEventId() == Event.EventId)
		{
			Editor.CommitNotifyDrag();
		}
		break;

	default:
		break;
	}
}

void FAnimationTimelinePanel::CancelNotifyInteraction()
{
	PendingNotifyEditRequest = ENotifyEditRequest::None;
	PendingNotifyEvent = FAnimNotifyEvent{};
	PendingNotifySequencePath.clear();

	NotifyContextSequencePath.clear();
	NotifyContextEventId = 0;
	NotifyContextTime = 0.0f;

	Editor.EndNotifyDrag();
	ResetNotifyDragLayout();
}

void FAnimationTimelinePanel::HandleNotifyKeyboardInput()
{
	const ImGuiIO& IO = ImGui::GetIO();

	if (IO.AppFocusLost)
	{
		CancelNotifyInteraction();
		return;
	}

	if (!ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) || IO.WantTextInput)
	{
		return;
	}

	// 드래그 중에도 Esc로 취소할 수 있게 먼저 처리함.
	if (ImGui::IsKeyPressed(ImGuiKey_Escape, false))
	{
		CancelNotifyInteraction();
		return;
	}

	if (!Editor.CanEditNotifies() || Editor.GetNotifyEditState().IsDragging() || ImGui::IsAnyItemActive())
	{
		return;
	}

	if (ImGui::IsKeyPressed(ImGuiKey_Delete, false))
	{
		FAnimNotifyEvent Event{};

		if (Editor.TryGetNotifyEvent(Editor.GetNotifyEditState().GetSelectedEventId(), Event))
		{
			QueueNotifyEdit(ENotifyEditRequest::Delete, Event);
		}
	}
}

void FAnimationTimelinePanel::DrawNotifyTrack(const ImVec2& TrackMin, const ImVec2& TrackMax, float Length, float RowHeight, const TArray<int32>& Rows)
{
	const UAnimSequence* Sequence = Editor.GetSequence();
	const float TrackWidth = TrackMax.x - TrackMin.x;
	const float TrackHeight = TrackMax.y - TrackMin.y;

	if (!Sequence || !std::isfinite(TrackWidth) || TrackWidth <= 0.0f || !std::isfinite(TrackHeight) || TrackHeight <= 0.0f || !std::isfinite(RowHeight) || RowHeight <= 0.0f || !std::isfinite(Length) || Length < 0.0f)
	{
		CancelNotifyInteraction();
		return;
	}

	const TArray<FAnimNotifyEvent>& Events = Sequence->GetNotifies();

	if (Rows.Num() != Events.Num())
	{
		CancelNotifyInteraction();
		return;
	}

	if (Editor.GetNotifyEditState().IsDragging() && !NotifyDragSequencePath.empty() && NotifyDragTrackLeft != TrackMin.x)
	{
		CancelNotifyInteraction();
	}

	const float MarkerHalfWidth = 5.0f;
	const ImVec2 ClipMin = ImVec2(TrackMin.x - MarkerHalfWidth, TrackMin.y);
	const ImVec2 ClipMax = ImVec2(TrackMax.x + MarkerHalfWidth, TrackMax.y);
	const ImVec2 TrackSize = ImVec2(ClipMax.x - ClipMin.x, TrackHeight);

	const ImGuiIO& IO = ImGui::GetIO();
	const bool bCanSelect = !IO.AppFocusLost && !Editor.IsScrubbing() && !Editor.IsCloseRequested();
	const bool bCanEdit = Editor.CanEditNotifies();

	const ImVec2 PreviousCursor = ImGui::GetCursorScreenPos();
	ImGui::SetCursorScreenPos(ClipMin);

	ImGui::BeginDisabled(!bCanSelect);
	ImGui::InvisibleButton("##NotifyTrack", TrackSize, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
	const bool bTrackHovered = ImGui::IsItemHovered();
	const bool bTrackActive = ImGui::IsItemActive();
	const bool bLeftClicked = bTrackActive && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
	const bool bLeftReleased = ImGui::IsMouseReleased(ImGuiMouseButton_Left);
	const bool bRightClicked = bTrackHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right);
	ImGui::EndDisabled();

	ImGui::SetCursorScreenPos(PreviousCursor);

	uint32 HoveredEventId = 0;
	EAnimationNotifyDragMode HoveredMode = EAnimationNotifyDragMode::Move;

	// 입력 대상을 먼저 판정하고 표시 처리와 분리함.
	for (int32 EventIndex = 0; EventIndex < Events.Num(); ++EventIndex)
	{
		if (Rows[EventIndex] < 0 || Events[EventIndex].EventId == 0)
		{
			continue;
		}

		const FAnimNotifyEvent Event = GetNotifyDisplayEvent(Events[EventIndex]);
		ImVec2 ItemMin{};
		ImVec2 ItemMax{};

		GetNotifyItemBounds(Event, Rows[EventIndex], TrackMin, TrackWidth, Length, RowHeight, ItemMin, ItemMax);

		if (!bTrackHovered || !ImGui::IsMouseHoveringRect(ItemMin, ItemMax))
		{
			continue;
		}

		HoveredEventId = Event.EventId;
		HoveredMode = EAnimationNotifyDragMode::Move;

		if (bCanEdit && Length > 0.0f && Event.Duration > 0.0f)
		{
			const float CenterY = (ItemMin.y + ItemMax.y) * 0.5f;
			const float StartX = TimeToScreenX(Event.TriggerTime, TrackMin.x, TrackWidth, Length);
			const float EndX = TimeToScreenX(Event.TriggerTime + Event.Duration, TrackMin.x, TrackWidth, Length);
			const float StartDistance = std::abs(IO.MousePos.x - StartX);
			const float EndDistance = std::abs(IO.MousePos.x - EndX);

			// 양 끝이 가까우면 마우스에 더 가까운 핸들을 선택함.
			if (std::abs(IO.MousePos.y - CenterY) <= 8.0f && std::min(StartDistance, EndDistance) <= 5.0f)
			{
				HoveredMode = StartDistance < EndDistance ? EAnimationNotifyDragMode::ResizeStart : EAnimationNotifyDragMode::ResizeEnd;
			}
		}

		break;
	}

	if (bTrackHovered && bLeftClicked && !Editor.GetNotifyEditState().IsDragging())
	{
		if (HoveredEventId != 0)
		{
			if (Editor.SelectNotify(HoveredEventId) && bCanEdit && Length > 0.0f)
			{
				StartNotifyDrag(HoveredEventId, HoveredMode, TrackMin, TrackWidth, Length, Rows);
			}
		}
		else
		{
			Editor.ClearNotifySelection();
		}
	}

	UpdateNotifyDrag(IO.MousePos.x, bTrackActive, bLeftReleased);

	const bool bDragging = Editor.GetNotifyEditState().IsDragging();

	if (bCanEdit && Length > 0.0f && (HoveredEventId != 0 || bDragging))
	{
		const EAnimationNotifyDragMode CursorMode = bDragging ? Editor.GetNotifyEditState().GetDragMode() : HoveredMode;
		ImGui::SetMouseCursor(CursorMode == EAnimationNotifyDragMode::Move ? ImGuiMouseCursor_ResizeAll : ImGuiMouseCursor_ResizeEW);
	}

	ImDrawList* DrawList = ImGui::GetWindowDrawList();
	const ImU32 TextColor = ImGui::GetColorU32(ImGuiCol_Text);
	const ImU32 BorderColor = ImGui::GetColorU32(ImGuiCol_Border);
	const ImU32 NotifyColor = ImGui::GetColorU32(IM_COL32(236, 110, 160, 255));
	const ImU32 HoverColor = ImGui::GetColorU32(IM_COL32(255, 155, 194, 255));
	const ImU32 SelectionColor = ImGui::GetColorU32(ImGuiCol_CheckMark);
	const uint32 SelectedEventId = Editor.GetNotifyEditState().GetSelectedEventId();

	DrawList->PushClipRect(ClipMin, ClipMax, true);

	for (int32 EventIndex = 0; EventIndex < Events.Num(); ++EventIndex)
	{
		if (Rows[EventIndex] < 0 || Events[EventIndex].EventId == 0)
		{
			continue;
		}

		const FAnimNotifyEvent Event = GetNotifyDisplayEvent(Events[EventIndex]);
		ImVec2 ItemMin{};
		ImVec2 ItemMax{};

		GetNotifyItemBounds(Event, Rows[EventIndex], TrackMin, TrackWidth, Length, RowHeight, ItemMin, ItemMax);

		if (ItemMin.y >= TrackMax.y)
		{
			continue;
		}

		const float CenterY = (ItemMin.y + ItemMax.y) * 0.5f;
		const float StartX = TimeToScreenX(Event.TriggerTime, TrackMin.x, TrackWidth, Length);
		const float EndX = TimeToScreenX(Event.TriggerTime + Event.Duration, TrackMin.x, TrackWidth, Length);
		const bool bHovered = Event.EventId == HoveredEventId;
		const bool bSelected = Event.EventId == SelectedEventId;

		if (Event.Duration == 0.0f)
		{
			const ImVec2 Top = ImVec2(StartX, CenterY - MarkerHalfWidth);
			const ImVec2 Right = ImVec2(StartX + MarkerHalfWidth, CenterY);
			const ImVec2 Bottom = ImVec2(StartX, CenterY + MarkerHalfWidth);
			const ImVec2 Left = ImVec2(StartX - MarkerHalfWidth, CenterY);

			DrawList->AddQuadFilled(Top, Right, Bottom, Left, bHovered ? HoverColor : NotifyColor);
			DrawList->AddQuad(Top, Right, Bottom, Left, BorderColor);
		}
		else
		{
			const ImVec2 BarMin = ImVec2(StartX, CenterY - MarkerHalfWidth);
			const ImVec2 BarMax = ImVec2(std::max(EndX, StartX + 1.0f), CenterY + MarkerHalfWidth);

			DrawList->AddRectFilled(BarMin, BarMax, bHovered ? HoverColor : NotifyColor, 2.0f);
			DrawList->AddRect(BarMin, BarMax, BorderColor, 2.0f);

			if (bCanEdit && (bSelected || bHovered))
			{
				DrawList->AddRectFilled(ImVec2(StartX - 2.0f, CenterY - 7.0f), ImVec2(StartX + 2.0f, CenterY + 7.0f), SelectionColor, 1.0f);
				DrawList->AddRectFilled(ImVec2(EndX - 2.0f, CenterY - 7.0f), ImVec2(EndX + 2.0f, CenterY + 7.0f), SelectionColor, 1.0f);
			}
		}

		const float LabelLeft = StartX + MarkerHalfWidth + 4.0f;

		if (LabelLeft < ClipMax.x)
		{
			const FString Name = Event.NotifyName.ToString();
			const ImVec2 LabelMin = ImVec2(LabelLeft, CenterY - ImGui::GetTextLineHeight() * 0.5f);
			const ImVec2 LabelClipMin = ImVec2(LabelLeft, ItemMin.y);
			const ImVec2 LabelClipMax = ImVec2(std::min(LabelLeft + 120.0f, ClipMax.x), ItemMax.y);

			DrawList->PushClipRect(LabelClipMin, LabelClipMax, true);
			DrawList->AddText(LabelMin, TextColor, Name.c_str());
			DrawList->PopClipRect();
		}

		if (bSelected)
		{
			DrawList->AddRect(ItemMin, ItemMax, SelectionColor, 2.0f, 2.0f);
		}
	}

	DrawList->PopClipRect();

	const float MouseTime = ScreenXToTime(IO.MousePos.x, TrackMin.x, TrackWidth, Length);
	DrawNotifyContextMenu(bRightClicked, MouseTime, HoveredEventId);

	if (HoveredEventId != 0 && !Editor.GetNotifyEditState().IsDragging() && !ImGui::IsPopupOpen("##NotifyContextMenu"))
	{
		FAnimNotifyEvent Event{};

		if (Editor.TryGetNotifyEvent(HoveredEventId, Event))
		{
			const FString Name = Event.NotifyName.ToString();

			ImGui::BeginTooltip();
			ImGui::TextUnformatted(Name.c_str());
			ImGui::Text("Start: %.3f s", Event.TriggerTime);
			ImGui::Text("Duration: %.3f s", Event.Duration);
			ImGui::EndTooltip();
		}
	}
}

void FAnimationTimelinePanel::DrawPlaybackIcon(ImDrawList& DrawList, EPlaybackIcon Icon, const ImVec2& Min, const ImVec2& Max, ImU32 Color)
{
	const float Width = Max.x - Min.x;
	const float Height = Max.y - Min.y;
	const bool bMirror = Icon == EPlaybackIcon::Start || Icon == EPlaybackIcon::PreviousFrame || Icon == EPlaybackIcon::ReversePlay;
	const float Thickness = std::max(1.0f, std::min(Width, Height) * 0.1f);

	// 정규화 좌표를 화면 좌표로 변환하며 왼쪽 방향 Icon은 X를 반전함.
	const auto Point = [&](float X, float Y)
	{
		const float LocalX = bMirror ? 1.0f - X : X;
		return ImVec2(Min.x + Width * LocalX, Min.y + Height * Y);
	};
	const auto FillTriangle = [&](const ImVec2& A, const ImVec2& B, const ImVec2& C)
	{
		// 반전 후에도 Clockwise Winding을 유지하여 Anti-Aliasing 방향을 보존함.
		DrawList.AddTriangleFilled(A, bMirror ? C : B, bMirror ? B : C, Color);
	};
	const auto FillRectangle = [&](const ImVec2& A, const ImVec2& B)
	{
		const ImVec2 RectMin = ImVec2(std::min(A.x, B.x), std::min(A.y, B.y));
		const ImVec2 RectMax = ImVec2(std::max(A.x, B.x), std::max(A.y, B.y));
		DrawList.AddRectFilled(RectMin, RectMax, Color);
	};

	if (Icon == EPlaybackIcon::Play || Icon == EPlaybackIcon::ReversePlay)
	{
		FillTriangle(Point(0.12f, 0.06f), Point(0.92f, 0.50f), Point(0.12f, 0.94f));
	}
	else if (Icon == EPlaybackIcon::Pause)
	{
		FillRectangle(Point(0.15f, 0.06f), Point(0.37f, 0.94f));
		FillRectangle(Point(0.63f, 0.06f), Point(0.85f, 0.94f));
	}
	else if (Icon == EPlaybackIcon::PreviousFrame || Icon == EPlaybackIcon::NextFrame)
	{
		FillRectangle(Point(0.05f, 0.05f), Point(0.18f, 0.95f));
		FillTriangle(Point(0.30f, 0.08f), Point(0.96f, 0.50f), Point(0.30f, 0.92f));
	}
	else if (Icon == EPlaybackIcon::Start || Icon == EPlaybackIcon::End)
	{
		FillTriangle(Point(0.06f, 0.08f), Point(0.76f, 0.50f), Point(0.06f, 0.92f));
		FillRectangle(Point(0.84f, 0.05f), Point(0.96f, 0.95f));
	}
	else if (Icon == EPlaybackIcon::Loop)
	{
		// 작은 Curve 두 개를 각각 8개 Segment로 나누어 계산량을 제한함.
		constexpr int32 CurveSegments = 8;
		DrawList.AddBezierCubic(Point(0.15f, 0.50f), Point(0.15f, 0.05f), Point(0.85f, 0.05f), Point(0.85f, 0.50f), Color, Thickness, CurveSegments);
		DrawList.AddBezierCubic(Point(0.85f, 0.50f), Point(0.85f, 0.95f), Point(0.15f, 0.95f), Point(0.15f, 0.50f), Color, Thickness, CurveSegments);
		FillTriangle(Point(0.65f, 0.42f), Point(0.99f, 0.42f), Point(0.85f, 0.68f));
		FillTriangle(Point(0.15f, 0.32f), Point(0.35f, 0.58f), Point(0.01f, 0.58f));
	}
}

bool FAnimationTimelinePanel::PlaybackIconButton(const char* Id, EPlaybackIcon Icon, const char* Tooltip, bool bSelected)
{
	// Font와 Style에 맞춘 Button 크기와 고유 ID를 사용함.
	const float Side = ImGui::GetFrameHeight();
	const bool bClicked = ImGui::InvisibleButton(Id, ImVec2(Side, Side), ImGuiButtonFlags_MouseButtonLeft);
	const ImVec2 Min = ImGui::GetItemRectMin();
	const ImVec2 Max = ImGui::GetItemRectMax();
	const bool bHovered = ImGui::IsItemHovered();
	const bool bHeld = ImGui::IsItemActive();
	ImDrawList* DrawList = ImGui::GetWindowDrawList();

	if (bHovered || bHeld || bSelected)
	{
		// Looping On 상태는 Hover가 끝나도 Theme의 분홍색 Background를 유지함.
		ImGuiCol Background = bSelected && Icon != EPlaybackIcon::Loop ? ImGuiCol_Header : ImGuiCol_ButtonHovered;
		if (bHeld)
		{
			Background = ImGuiCol_ButtonActive;
		}
		DrawList->AddRectFilled(Min, Max, ImGui::GetColorU32(Background), ImGui::GetStyle().FrameRounding);
	}

	// GetColorU32는 BeginDisabled의 Alpha도 반영하므로 중복 감쇠하지 않음.
	const float Padding = Side * 0.22f;
	const ImVec2 IconMin = ImVec2(Min.x + Padding, Min.y + Padding);
	const ImVec2 IconMax = ImVec2(Max.x - Padding, Max.y - Padding);
	const ImU32 Color = ImGui::GetColorU32(bSelected ? ImGuiCol_CheckMark : ImGuiCol_Text);
	DrawPlaybackIcon(*DrawList, Icon, IconMin, IconMax, Color);

	if (Tooltip && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
	{
		ImGui::SetTooltip("%s", Tooltip);
	}
	return bClicked;
}

void FAnimationTimelinePanel::ContinuePlaybackToolbar(float RequiredWidth)
{
	// 기본적으로 한 줄에 배치하되 좁은 Panel에서는 다음 줄로 이동함.
	ImGui::SameLine();
	if (ImGui::GetContentRegionAvail().x < RequiredWidth)
	{
		ImGui::NewLine();
	}
}

void FAnimationTimelinePanel::FormatPlaybackRate(char* Buffer, int32 BufferSize, float Rate)
{
	if (!std::isfinite(Rate))
	{
		ImFormatString(Buffer, BufferSize, "%s", "--");
		return;
	}

	const int32 Length = ImFormatString(Buffer, BufferSize, "x%.2f", std::abs(Rate));
	// x1.00은 x1.0, x0.50은 x0.5로 줄이고 x0.25는 유지함.
	if (Length > 0 && Buffer[Length - 1] == '0')
	{
		Buffer[Length - 1] = '\0';
	}
}

void FAnimationTimelinePanel::ToggleDirectionalPlayback(bool bReverse)
{
	if (!Editor.CanControlPlayback() || Editor.IsScrubbing())
	{
		return;
	}

	const float CurrentRate = Editor.GetPlaybackRate();
	if (!std::isfinite(CurrentRate))
	{
		return;
	}
	// 현재 Play 중인 방향의 Button을 다시 누르면 Pause함.
	if (Editor.IsPreviewPlaying() && (CurrentRate < 0.0f) == bReverse)
	{
		Editor.PausePreview();
		return;
	}

	const float Speed = CurrentRate == 0.0f ? 1.0f : std::abs(CurrentRate);
	Editor.SetPlaybackRate(bReverse ? -Speed : Speed);

	// 해당 방향으로 이미 경계에 있다면 반대 경계에서 시작함.
	const float Time = Editor.GetPlaybackTime();
	const float Length = Editor.GetPlaybackLength();
	if (Length > 0.0f && bReverse && Time <= 0.0f)
	{
		Editor.JumpToEnd();
	}
	else if (Length > 0.0f && !bReverse && Time >= Length)
	{
		Editor.JumpToStart();
	}
	Editor.PlayPreview();
}

void FAnimationTimelinePanel::DrawContent()
{
	if (ImGui::GetIO().AppFocusLost || Editor.IsCloseRequested() || !Editor.HasSequenceData())
	{
		CancelNotifyInteraction();
	}

	const bool bCanControlPlayback = Editor.CanControlPlayback();

	if (Editor.IsScrubbing() && !bCanControlPlayback)
	{
		Editor.EndScrubbing();
	}

	const bool bNotifyDragging = Editor.GetNotifyEditState().IsDragging();

	ImGui::BeginDisabled(!bCanControlPlayback || Editor.IsScrubbing() || bNotifyDragging);
	DrawPlaybackControls();
	DrawPlaybackSettings();
	ImGui::EndDisabled();
	ImGui::Separator();

	DrawTimeline();
	DrawNotifyPlayback();

	// 그리기와 키보드 판정이 끝난 뒤 자산을 변경함.
	HandleNotifyKeyboardInput();
	ProcessPendingNotifyEdit();

	const FString& Error = Editor.GetNotifyEditState().GetErrorMessage();

	if (!Error.empty())
	{
		ImGui::TextWrapped("%s", Error.c_str());
	}

	if (!Editor.GetSequence())
	{
		ImGui::TextDisabled("No animation sequence selected.");
	}
	else if (!Editor.HasSequenceData())
	{
		ImGui::TextDisabled("Sequence data is unavailable.");
	}
	else if (!bCanControlPlayback)
	{
		ImGui::TextDisabled("Playback is unavailable.");
	}
}

void FAnimationTimelinePanel::DrawNotifyPlayback()
{
	if (!ImGui::CollapsingHeader("Notify Playback", ImGuiTreeNodeFlags_DefaultOpen))
	{
		return;
	}

	const TArray<FAnimNotifyContext>& History = Editor.GetPreviewNotifyHistory();
	if (History.IsEmpty())
	{
		ImGui::TextDisabled("No Notify events yet.");
		return;
	}

	ImGui::TextUnformatted("Recent Events");
	const float HistoryHeight = ImGui::GetTextLineHeightWithSpacing() * 5.0f;
	if (ImGui::BeginChild("##NotifyPlaybackHistory", ImVec2(0.0f, HistoryHeight), ImGuiChildFlags_Borders))
	{
		for (int32 Index = History.Num() - 1; Index >= 0; --Index)
		{
			const FAnimNotifyContext& Event = History[Index];
			const char* Phase = "Trigger";
			char TickTime[48] = "";
			switch (Event.Phase)
			{
			case EAnimNotifyPhase::Trigger:
				break;
			case EAnimNotifyPhase::Begin:
				Phase = "Begin";
				break;
			case EAnimNotifyPhase::Tick:
				Phase = "Tick";
				ImFormatString(TickTime, IM_ARRAYSIZE(TickTime), "  +%.3fs", Event.StateTickSeconds);
				break;
			case EAnimNotifyPhase::End:
				Phase = Event.bInterrupted ? "End (interrupted)" : "End";
				break;
			}

			const FString Name = Event.NotifyName.ToString();
			ImGui::TextWrapped("%s  %s #%u  %.3fs%s", Phase, Name.c_str(), Event.EventId, Event.AnimationTime, TickTime);
		}
	}
	ImGui::EndChild();
}

void FAnimationTimelinePanel::DrawPlaybackControls()
{
	const float Side = ImGui::GetFrameHeight();
	if (PlaybackIconButton("##PlaybackStart", EPlaybackIcon::Start, "Start"))
	{
		Editor.JumpToStart();
	}
	ContinuePlaybackToolbar(Side);
	if (PlaybackIconButton("##PlaybackPreviousFrame", EPlaybackIcon::PreviousFrame, "Previous Frame"))
	{
		Editor.StepPreviewFrame(-1);
	}
	ContinuePlaybackToolbar(Side);

	// Icon이 Play와 Pause 사이에서 변경되어도 Button ID는 유지함.
	const bool bIsPlaying = Editor.IsPreviewPlaying();
	const float PlayRate = Editor.GetPlaybackRate();
	const bool bPlayingReverse = bIsPlaying && PlayRate < 0.0f;
	const bool bPlayingForward = bIsPlaying && PlayRate >= 0.0f;
	const EPlaybackIcon ReverseIcon = bPlayingReverse ? EPlaybackIcon::Pause : EPlaybackIcon::ReversePlay;
	const EPlaybackIcon ForwardIcon = bPlayingForward ? EPlaybackIcon::Pause : EPlaybackIcon::Play;
	if (PlaybackIconButton("##PlaybackReverse", ReverseIcon, bPlayingReverse ? "Pause" : "Reverse Play", bPlayingReverse))
	{
		ToggleDirectionalPlayback(true);
	}
	ContinuePlaybackToolbar(Side);
	if (PlaybackIconButton("##PlaybackForward", ForwardIcon, bPlayingForward ? "Pause" : "Play", bPlayingForward))
	{
		ToggleDirectionalPlayback(false);
	}
	ContinuePlaybackToolbar(Side);
	if (PlaybackIconButton("##PlaybackNextFrame", EPlaybackIcon::NextFrame, "Next Frame"))
	{
		Editor.StepPreviewFrame(1);
	}
	ContinuePlaybackToolbar(Side);
	if (PlaybackIconButton("##PlaybackEnd", EPlaybackIcon::End, "End"))
	{
		Editor.JumpToEnd();
	}
}

void FAnimationTimelinePanel::DrawPlaybackSettings()
{
	const float Side = ImGui::GetFrameHeight();
	const float SeparatorWidth = ImGui::GetStyle().ItemSpacing.x;
	ContinuePlaybackToolbar(SeparatorWidth + ImGui::GetStyle().ItemSpacing.x + Side);
	const ImVec2 SeparatorMin = ImGui::GetCursorScreenPos();
	ImGui::Dummy(ImVec2(SeparatorWidth, Side));
	const float SeparatorX = SeparatorMin.x + SeparatorWidth * 0.5f;
	const ImVec2 SeparatorTop = ImVec2(SeparatorX, SeparatorMin.y + Side * 0.2f);
	const ImVec2 SeparatorBottom = ImVec2(SeparatorX, SeparatorMin.y + Side * 0.8f);
	ImGui::GetWindowDrawList()->AddLine(SeparatorTop, SeparatorBottom, ImGui::GetColorU32(ImGuiCol_Border));
	ImGui::SameLine();

	const bool bLooping = Editor.IsPlaybackLooping();
	const char* LoopTooltip = Editor.CanControlPlayback() ? (bLooping ? "Looping: On" : "Looping: Off") : "Looping";
	if (PlaybackIconButton("##PlaybackLooping", EPlaybackIcon::Loop, LoopTooltip, bLooping))
	{
		Editor.SetPlaybackLooping(!bLooping);
	}

	const float LabelWidth = ImGui::CalcTextSize("x0.25").x;
	const float ComboWidth = std::max(76.0f, LabelWidth + Side + ImGui::GetStyle().FramePadding.x * 2.0f);
	ContinuePlaybackToolbar(ComboWidth);
	ImGui::SetNextItemWidth(ComboWidth);
	const float PlayRate = Editor.GetPlaybackRate();
	const float Speed = std::abs(PlayRate);
	char Preview[32] = "--";
	if (Editor.CanControlPlayback())
	{
		FormatPlaybackRate(Preview, IM_ARRAYSIZE(Preview), PlayRate);
	}

	// 0도 유지하여 시간 진행 정지 설정을 선택할 수 있도록 구성함.
	if (ImGui::BeginCombo("##PlaybackRate", Preview))
	{
		constexpr float Presets[] = { 0.0f, 0.25f, 0.5f, 1.0f, 1.5f, 2.0f, 4.0f };
		for (float Preset : Presets)
		{
			char Label[32];
			FormatPlaybackRate(Label, IM_ARRAYSIZE(Label), Preset);
			const bool bSelected = std::abs(Speed - Preset) < 0.0001f;
			if (ImGui::Selectable(Label, bSelected))
			{
				// Speed만 변경하고 현재 Playback 방향은 유지함.
				Editor.SetPlaybackRate(PlayRate < 0.0f ? -Preset : Preset);
			}
			if (bSelected)
			{
				ImGui::SetItemDefaultFocus();
			}
		}
		ImGui::EndCombo();
	}
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
	{
		ImGui::SetTooltip("%s", "PlayRate");
	}
}

void FAnimationTimelinePanel::DrawTimeline()
{
	const float Padding = 8.0f;
	const float ScrubHeight = 80.0f;
	const float NotifyHeaderHeight = ImGui::GetTextLineHeight() + Padding;
	const float RowHeight = ImGui::GetFrameHeight() + 6.0f;
	const float CanvasWidth = ImGui::GetContentRegionAvail().x;
	const float TrackWidth = CanvasWidth - Padding * 2.0f;

	if (!std::isfinite(TrackWidth) || TrackWidth <= 0.0f)
	{
		Editor.EndScrubbing();
		CancelNotifyInteraction();
		DrawPlaybackInfo();
		return;
	}

	const float Length = Editor.GetPlaybackLength();
	const bool bHasSequenceData = Editor.HasSequenceData() && std::isfinite(Length) && Length >= 0.0f;
	const bool bHasDuration = bHasSequenceData && Length > 0.0f;

	// 표시 행 수를 먼저 계산하여 전체 영역을 확보함.
	TArray<int32> NotifyRows;
	const int32 NotifyRowCount = bHasSequenceData ? GetNotifyRowLayout(TrackWidth, Length, NotifyRows) : 0;
	const int32 VisibleRowCount = std::max(1, NotifyRowCount);
	const float NotifyHeight = VisibleRowCount * RowHeight;
	const float CanvasHeight = ScrubHeight + NotifyHeaderHeight + NotifyHeight + Padding;

	const ImVec2 CanvasMin = ImGui::GetCursorScreenPos();
	const ImVec2 CanvasSize = ImVec2(CanvasWidth, CanvasHeight);
	const ImVec2 CanvasMax = ImVec2(CanvasMin.x + CanvasWidth, CanvasMin.y + CanvasHeight);

	const float TrackLeft = CanvasMin.x + Padding;
	const float RulerBottom = CanvasMin.y + ImGui::GetTextLineHeight() + 12.0f;
	const float ScrubBottom = CanvasMin.y + ScrubHeight;
	const float NotifyTop = ScrubBottom + NotifyHeaderHeight;
	const float NotifyBottom = NotifyTop + NotifyHeight;

	const ImVec2 NotifyMin = ImVec2(TrackLeft, NotifyTop);
	const ImVec2 NotifyMax = ImVec2(TrackLeft + TrackWidth, NotifyBottom);

	ImGui::Dummy(CanvasSize);
	const ImVec2 NextCursor = ImGui::GetCursorScreenPos();

	const ImGuiIO& IO = ImGui::GetIO();
	const bool bCanScrub = bHasDuration && Editor.CanControlPlayback() && !IO.AppFocusLost && !Editor.GetNotifyEditState().IsDragging();

	// 스크럽 입력은 위쪽 영역에서만 받음.
	ImGui::SetCursorScreenPos(CanvasMin);

	ImGui::BeginDisabled(!bCanScrub);
	ImGui::InvisibleButton("##PlaybackTimeline", ImVec2(CanvasWidth, ScrubHeight), ImGuiButtonFlags_MouseButtonLeft);
	const bool bScrubActivated = ImGui::IsItemActivated();
	const bool bScrubActive = ImGui::IsItemActive();
	const bool bScrubReleased = ImGui::IsItemDeactivated() && ImGui::IsMouseReleased(ImGuiMouseButton_Left);
	ImGui::EndDisabled();

	ImGui::SetCursorScreenPos(NextCursor);

	if (bCanScrub && bScrubActivated)
	{
		Editor.BeginScrubbing();
	}

	if (Editor.IsScrubbing())
	{
		if (bCanScrub && (bScrubActive || bScrubReleased))
		{
			const float TargetTime = ScreenXToTime(IO.MousePos.x, TrackLeft, TrackWidth, Length);
			Editor.SeekPlayback(TargetTime);
		}

		if (!bCanScrub || !bScrubActive || !ImGui::IsMouseDown(ImGuiMouseButton_Left))
		{
			Editor.EndScrubbing();
		}
	}

	ImDrawList* DrawList = ImGui::GetWindowDrawList();
	const ImU32 BorderColor = ImGui::GetColorU32(ImGuiCol_Border);
	const ImU32 TextColor = ImGui::GetColorU32(ImGuiCol_Text);
	const ImU32 DisabledTextColor = ImGui::GetColorU32(ImGuiCol_TextDisabled);

	DrawList->PushClipRect(CanvasMin, CanvasMax, true);
	DrawList->AddRectFilled(CanvasMin, CanvasMax, ImGui::GetColorU32(ImGuiCol_FrameBg));
	DrawList->AddRect(CanvasMin, CanvasMax, BorderColor);

	DrawList->AddLine(ImVec2(CanvasMin.x, RulerBottom), ImVec2(CanvasMax.x, RulerBottom), BorderColor);
	DrawList->AddLine(ImVec2(CanvasMin.x, ScrubBottom), ImVec2(CanvasMax.x, ScrubBottom), BorderColor);
	DrawList->AddLine(ImVec2(CanvasMin.x, NotifyTop), ImVec2(CanvasMax.x, NotifyTop), BorderColor);

	if (bHasDuration)
	{
		// 패널 너비에 맞춰 기존 정수 초 눈금 간격을 계산함.
		char MaxLabel[64];
		ImFormatString(MaxLabel, IM_ARRAYSIZE(MaxLabel), "%.0f", std::floor(static_cast<double>(Length)));

		const float MinSpacing = std::max(64.0f, ImGui::CalcTextSize(MaxLabel).x + 16.0f);
		const int32 TargetDivisions = std::clamp(static_cast<int32>(TrackWidth / MinSpacing), 1, 20);
		const double RequiredStep = std::max(1.0, static_cast<double>(Length) / TargetDivisions);
		const double Base = std::pow(10.0, std::floor(std::log10(RequiredStep)));
		const double Ratio = RequiredStep / Base;

		double Step = Base;

		if (Ratio > 1.0)
		{
			Step = Base * 2.0;
		}

		if (Ratio > 2.0)
		{
			Step = Base * 5.0;
		}

		if (Ratio > 5.0)
		{
			Step = Base * 10.0;
		}

		const int32 LastTick = static_cast<int32>(std::floor(static_cast<double>(Length) / Step));
		float PreviousLabelRight = CanvasMin.x - Padding;

		for (int32 TickIndex = 0; TickIndex <= LastTick; ++TickIndex)
		{
			const double TickTime = TickIndex * Step;
			const float TickX = TimeToScreenX(static_cast<float>(TickTime), TrackLeft, TrackWidth, Length);

			// 두 영역이 같은 시간 좌표를 사용하고 제목 영역은 비워 둠.
			DrawList->AddLine(ImVec2(TickX, RulerBottom), ImVec2(TickX, ScrubBottom), BorderColor);
			DrawList->AddLine(ImVec2(TickX, NotifyTop), ImVec2(TickX, NotifyBottom), BorderColor);

			char Label[64];
			ImFormatString(Label, IM_ARRAYSIZE(Label), "%.0f", TickTime);

			const float LabelWidth = ImGui::CalcTextSize(Label).x;
			const float MaxLabelX = std::max(CanvasMin.x, CanvasMax.x - LabelWidth);
			const float LabelX = std::clamp(TickX - LabelWidth * 0.5f, CanvasMin.x, MaxLabelX);

			if (LabelWidth <= CanvasWidth && LabelX >= PreviousLabelRight + Padding)
			{
				DrawList->AddText(ImVec2(LabelX, CanvasMin.y + 3.0f), TextColor, Label);
				PreviousLabelRight = LabelX + LabelWidth;
			}
		}
	}
	else
	{
		const char* Caption = bHasSequenceData ? "Zero-duration Sequence" : "Timeline unavailable";
		DrawList->AddText(ImVec2(TrackLeft, CanvasMin.y + Padding), DisabledTextColor, Caption);
	}

	DrawList->AddText(ImVec2(TrackLeft, ScrubBottom + 4.0f), TextColor, "Notifies");

	// 메시가 없어 재생할 수 없는 경우에도 Notify를 표시함.
	if (bHasSequenceData)
	{
		DrawNotifyTrack(NotifyMin, NotifyMax, Length, RowHeight, NotifyRows);

		if (NotifyRowCount == 0)
		{
			const float CaptionY = NotifyTop + (RowHeight - ImGui::GetTextLineHeight()) * 0.5f;
			DrawList->AddText(ImVec2(TrackLeft + Padding, CaptionY), DisabledTextColor, "No Notify events.");
		}
	}
	else
	{
		const float CaptionY = NotifyTop + (RowHeight - ImGui::GetTextLineHeight()) * 0.5f;
		DrawList->AddText(ImVec2(TrackLeft + Padding, CaptionY), DisabledTextColor, "Notify track unavailable.");
	}

	// 이벤트 위에 플레이헤드를 그려 현재 시각을 표시함.
	if (bHasSequenceData && Editor.CanControlPlayback())
	{
		const float PlayheadX = TimeToScreenX(Editor.GetPlaybackTime(), TrackLeft, TrackWidth, Length);
		const ImU32 PlayheadColor = ImGui::GetColorU32(ImGuiCol_PlotLinesHovered);

		DrawList->AddLine(ImVec2(PlayheadX, RulerBottom), ImVec2(PlayheadX, ScrubBottom), PlayheadColor, 2.0f);
		DrawList->AddLine(ImVec2(PlayheadX, NotifyTop), ImVec2(PlayheadX, NotifyBottom), PlayheadColor, 2.0f);

		const ImVec2 MarkerLeft = ImVec2(PlayheadX - 5.0f, RulerBottom - 7.0f);
		const ImVec2 MarkerRight = ImVec2(PlayheadX + 5.0f, RulerBottom - 7.0f);
		const ImVec2 MarkerBottom = ImVec2(PlayheadX, RulerBottom);

		DrawList->AddTriangleFilled(MarkerLeft, MarkerRight, MarkerBottom, PlayheadColor);
	}

	DrawList->PopClipRect();
	DrawPlaybackInfo();
}

void FAnimationTimelinePanel::DrawPlaybackInfo()
{
	if (!Editor.HasSequenceData())
	{
		// A의 정보를 조회할 수 없으면 0초나 Frame 0으로 표시하지 않음.
		ImGui::TextDisabled("Time: -- / -- s");
		ImGui::TextDisabled("Frame: -- / --");
		return;
	}

	const float Length = Editor.GetPlaybackLength();
	const int32 FrameCount = Editor.GetPlaybackFrameCount();
	if (!Editor.CanControlPlayback())
	{
		ImGui::TextDisabled("Time: -- / %.3f s", Length);
		ImGui::TextDisabled("Frame: -- / %d", FrameCount);
		return;
	}

	const float CurrentTime = Editor.GetPlaybackTime();
	const int32 CurrentFrame = Editor.GetCurrentFrameIndex();
	ImGui::Text("Time: %.3f / %.3f s", CurrentTime, Length);
	ImGui::Text("Frame: %d / %d", CurrentFrame, FrameCount);
}
