#pragma once

#include "AnimationSequenceEditorPanel.h"
#include "Editor/AnimationSequenceEditor/AnimationNotifyEditState.h"
#include "Containers/Array.h"
#include "Containers/Map.h"

// Playback Controls와 Timeline을 표시하고 Input을 Editor에 전달함.
// A/B 연결 전에는 Controls를 비활성화하며 별도의 Playback 상태를 만들지 않음.
class FAnimationTimelinePanel : public FAnimationSequenceEditorPanel
{
public:
	explicit FAnimationTimelinePanel(FAnimationSequenceEditor& InEditor);

	// 패널 숨김이나 포커스 상실 시 입력과 드래그를 취소함.
	void CancelNotifyInteraction();

protected:
	void DrawContent() override;

private:
	// Timeline 전용 Icon과 Drawing 함수를 클래스 내부에서 관리함.
	enum class EPlaybackIcon
	{
		Start,
		PreviousFrame,
		ReversePlay,
		Play,
		Pause,
		NextFrame,
		End,
		Loop
	};

	static void DrawPlaybackIcon(ImDrawList& DrawList, EPlaybackIcon Icon, const ImVec2& Min, const ImVec2& Max, ImU32 Color);
	static bool PlaybackIconButton(const char* Id, EPlaybackIcon Icon, const char* Tooltip, bool bSelected = false);
	static void ContinuePlaybackToolbar(float RequiredWidth);
	static void FormatPlaybackRate(char* Buffer, int32 BufferSize, float Rate);
	void ToggleDirectionalPlayback(bool bReverse);

	void DrawPlaybackControls();
	void DrawPlaybackSettings();
	void DrawTimeline();
	void DrawNotifyPlayback();

	// 눈금·Notify·플레이헤드에 같은 시간 좌표를 사용함.
	float TimeToScreenX(float Time, float TrackLeft, float TrackWidth, float Length) const;
	float ScreenXToTime(float ScreenX, float TrackLeft, float TrackWidth, float Length) const;

	// 겹치는 이벤트를 표시 행에 배치하며 자산 배열은 변경하지 않음.
	int32 BuildNotifyRows(float TrackWidth, float Length, TArray<int32>& OutRows) const;

	// 일회성 마커·지속 구간을 그리고 EventId 기반 선택을 연결함.
	void DrawNotifyTrack(const ImVec2& TrackMin, const ImVec2& TrackMax, float Length, float RowHeight, const TArray<int32>& Rows);

	enum class ENotifyEditRequest : uint8
	{
		None,
		Add,
		Delete,
		CommitDrag
	};

	// 우클릭 위치와 대상을 기억하고 추가·삭제 메뉴를 표시함.
	void DrawNotifyContextMenu(bool bOpenPopup, float MouseTime, uint32 HoveredEventId);
	void HandleNotifyKeyboardInput();

	// 자산 변경은 이벤트 순회가 끝난 뒤 실행함.
	void QueueNotifyEdit(ENotifyEditRequest Request, const FAnimNotifyEvent& Event);
	void ProcessPendingNotifyEdit();

	// 드래그 중에는 시작 시점의 행 배치를 유지함.
	int32 GetNotifyRowLayout(float TrackWidth, float Length, TArray<int32>& OutRows);
	FAnimNotifyEvent GetNotifyDisplayEvent(const FAnimNotifyEvent& Event) const;

	// 표시와 입력 판정에 같은 영역을 사용함.
	void GetNotifyItemBounds(const FAnimNotifyEvent& Event, int32 RowIndex, const ImVec2& TrackMin, float TrackWidth, float Length, float RowHeight, ImVec2& OutMin, ImVec2& OutMax) const;
	bool StartNotifyDrag(uint32 EventId, EAnimationNotifyDragMode Mode, const ImVec2& TrackMin, float TrackWidth, float Length, const TArray<int32>& Rows);
	void UpdateNotifyDrag(float MouseX, bool bTrackActive, bool bReleased);
	void ResetNotifyDragLayout();

	void DrawPlaybackInfo();

private:
	ENotifyEditRequest PendingNotifyEditRequest = ENotifyEditRequest::None;
	FAnimNotifyEvent PendingNotifyEvent{};
	FString PendingNotifySequencePath;

	// 메뉴를 연 시점의 자산과 대상을 보관함.
	FString NotifyContextSequencePath;
	uint32 NotifyContextEventId = 0;
	float NotifyContextTime = 0.0f;

	FString NotifyDragSequencePath;
	TMap<uint32, int32> FrozenNotifyRows;
	float NotifyDragTrackLeft = 0.0f;
	float NotifyDragTrackWidth = 0.0f;
	float NotifyDragLength = 0.0f;
	int32 NotifyDragRowCount = 0;
	bool bNotifyDragMoved = false;
};
