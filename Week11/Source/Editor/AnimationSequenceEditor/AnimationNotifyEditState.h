#pragma once

#include "Animation/AnimNotifies/AnimNotifyTypes.h"
#include "Core/EngineString.h"

// 본 선택을 유지하면서 Details에 표시할 대상만 구분함.
enum class EAnimationDetailsTarget : uint8
{
	None,
	Bone,
	Notify
};

// 이벤트 이동과 지속 구간의 양 끝 조절을 구분함.
enum class EAnimationNotifyDragMode : uint8
{
	None,
	Move,
	ResizeStart,
	ResizeEnd
};

// Viewer마다 독립적으로 선택과 임시 편집 상태를 관리함.
// 실제 Sequence의 데이터나 Dirty 상태는 변경하지 않음.
class FAnimationNotifyEditState
{
public:
	FAnimationNotifyEditState() = default;

	// Sequence 교체나 Viewer 종료 시 모든 상태를 초기화함.
	void Reset();

	// EventId와 편집용 복사본을 함께 갱신하고 Notify Details를 선택함.
	void SelectNotify(const FAnimNotifyEvent& Event);

	// Notify 편집을 정리하고 본 Details로 전환함.
	// 실제 선택 본 인덱스는 Viewer가 별도로 유지함.
	void SelectBoneDetails();

	// Notify 선택과 드래그를 해제함.
	// 이미 본 Details를 표시 중이면 그 표시 대상은 유지함.
	void ClearNotifySelection();

	// 현재 선택한 Notify의 Details 입력값만 갱신함.
	// 다른 이벤트의 값이나 드래그 중 입력은 받지 않음.
	bool UpdateDraftEvent(const FAnimNotifyEvent& Event);

	// 대상 선택, 드래그 원본, 시작 좌표를 함께 준비함.
	bool BeginDrag(const FAnimNotifyEvent& Event, EAnimationNotifyDragMode Mode, float MouseX);

	// 현재 드래그 대상의 임시 표시값만 갱신함.
	bool UpdateDragPreviewEvent(const FAnimNotifyEvent& Event);

	// 드래그 원본과 임시 결과를 비움.
	// 실제 자산 반영이나 선택 해제는 수행하지 않음.
	void EndDrag();

	// 별도 bool 대신 드래그 모드로 진행 여부를 판단함.
	bool IsDragging() const;

	// 자산 API에서 발생한 오류도 Viewer가 전달할 수 있게 함.
	// 빈 문자열을 전달하면 오류 표시를 지울 수 있음.
	void SetErrorMessage(const FString& Message);

	// 선택 정보는 조회만 허용하여 ID와 복사본의 불일치를 방지함.
	uint32 GetSelectedEventId() const { return SelectedEventId; }
	EAnimationDetailsTarget GetDetailsTarget() const { return DetailsTarget; }

	// const 참조로 제공하여 외부에서 복사본을 직접 수정하지 못하게 함.
	const FAnimNotifyEvent& GetDraftEvent() const { return DraftEvent; }

	// Timeline이 시작 좌표와 원본을 기준으로 이동량을 계산할 때 사용함.
	EAnimationNotifyDragMode GetDragMode() const { return DragMode; }
	float GetDragStartMouseX() const { return DragStartMouseX; }
	const FAnimNotifyEvent& GetDragOriginalEvent() const { return DragOriginalEvent; }

	// Timeline 표시와 드래그 확정 시 사용할 임시 결과임.
	const FAnimNotifyEvent& GetDragPreviewEvent() const { return DragPreviewEvent; }

	// Details나 Timeline에서 실패 이유를 표시할 때 사용함.
	const FString& GetErrorMessage() const { return ErrorMessage; }

private:
	// 배열 인덱스 대신 저장 ID로 선택을 추적함.
	// 0은 선택되지 않은 상태임.
	uint32 SelectedEventId = 0;
	EAnimationDetailsTarget DetailsTarget = EAnimationDetailsTarget::None;

	// Details 입력용 복사본이며 실제 Sequence 데이터와 분리됨.
	FAnimNotifyEvent DraftEvent{};

	EAnimationNotifyDragMode DragMode = EAnimationNotifyDragMode::None;
	float DragStartMouseX = 0.0f;

	// 매 프레임 원본에서 계산하여 누적 오차를 방지함.
	FAnimNotifyEvent DragOriginalEvent{};

	// 드래그 중 화면에만 반영하는 임시 결과임.
	FAnimNotifyEvent DragPreviewEvent{};

	FString ErrorMessage;
};
