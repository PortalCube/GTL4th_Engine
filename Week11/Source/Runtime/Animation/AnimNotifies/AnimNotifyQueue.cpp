#include "EnginePCH.h"
#include "AnimNotifyQueue.h"

#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "UObject/UObjectHash.h"
#include <algorithm>
#include <utility>

void FAnimNotifyQueue::Process(uint64 UpdateId, const TArray<FAnimPlaybackRecord>& Records)
{
	const auto CanProcessRecord = [UpdateId](const FAnimPlaybackRecord& Record)
	{
		const bool bAdvancesTime = Record.Change == EAnimPlaybackChange::Advance || Record.Change == EAnimPlaybackChange::Restart;
		return Record.UpdateId == UpdateId && Record.PlaybackId != 0 && Record.Sequence && Record.bGenerateNotifies && bAdvancesTime;
	};

	// Pause의 빈 구간은 유지하고, Seek나 재생 대상 교체는 기존 State부터 종료함.
	for (int32 StateIndex = 0; StateIndex < ActiveStates.Num();)
	{
		const FAnimNotifyContext& ActiveState = ActiveStates[StateIndex];
		const auto KeepsState = [&CanProcessRecord, &ActiveState](const FAnimPlaybackRecord& Record)
		{
			return CanProcessRecord(Record) && Record.PlaybackId == ActiveState.PlaybackId && Record.Sequence == ActiveState.Sequence;
		};
		if (std::any_of(Records.begin(), Records.end(), KeepsState))
		{
			++StateIndex;
			continue;
		}

		QueueInterruptedEnd(UpdateId, ActiveState);
		ActiveStates.RemoveAt(StateIndex);
	}

	for (const FAnimPlaybackRecord& Record : Records)
	{
		if (!CanProcessRecord(Record))
		{
			continue;
		}

		for (const FAnimPlaybackSegment& Segment : Record.Segments)
		{
			ProcessSegment(Record, Segment);
		}
	}
}

void FAnimNotifyQueue::Interrupt(uint64 UpdateId, uint64 PlaybackId)
{
	for (int32 StateIndex = 0; StateIndex < ActiveStates.Num();)
	{
		const FAnimNotifyContext& ActiveState = ActiveStates[StateIndex];
		if (ActiveState.PlaybackId != PlaybackId)
		{
			++StateIndex;
			continue;
		}

		QueueInterruptedEnd(UpdateId, ActiveState);
		ActiveStates.RemoveAt(StateIndex);
	}
}

void FAnimNotifyQueue::InterruptAll(uint64 UpdateId)
{
	for (const FAnimNotifyContext& ActiveState : ActiveStates)
	{
		QueueInterruptedEnd(UpdateId, ActiveState);
	}
	ActiveStates.Reset();
}

void FAnimNotifyQueue::Dispatch(USkeletalMeshComponent& Component)
{
	// 전달할 이벤트를 먼저 분리하여 같은 목록을 다시 전달하지 않음.
	const TArray<FAnimNotifyContext> Events = std::exchange(PendingEvents, TArray<FAnimNotifyContext>{});
	if (Events.IsEmpty())
	{
		return;
	}

	const USkeletalMeshComponent* ComponentAddress = &Component;
	const UClass* ComponentClass = Component.GetClass();
	const uint32 ComponentId = Component.GetUUID();
	const UAnimInstance* Instance = Component.GetAnimInstance();
	for (const FAnimNotifyContext& Context : Events)
	{
		// 콜백에서 컴포넌트나 인스턴스가 제거되면 이전 이벤트 전달을 중단함.
		uint32 LiveId = 0;
		if (!TryGetLiveObjectUUID(ComponentAddress, ComponentClass, LiveId) || LiveId != ComponentId || Component.GetAnimInstance() != Instance)
		{
			break;
		}
		Component.HandleAnimNotify(Context);
	}
}

void FAnimNotifyQueue::QueueInterruptedEnd(uint64 UpdateId, const FAnimNotifyContext& ActiveState)
{
	// Begin에 사용한 이름과 마지막 시각을 그대로 전달함.
	FAnimNotifyContext Context = ActiveState;
	Context.UpdateId = UpdateId;
	Context.Phase = EAnimNotifyPhase::End;
	Context.StateTickSeconds = 0.0f;
	Context.bInterrupted = true;
	PendingEvents.Add(Context);
}

int32 FAnimNotifyQueue::FindActiveStateIndex(const FAnimNotifyContext& Context) const
{
	for (int32 Index = 0; Index < ActiveStates.Num(); ++Index)
	{
		const FAnimNotifyContext& ActiveState = ActiveStates[Index];
		if (ActiveState.Sequence == Context.Sequence && ActiveState.PlaybackId == Context.PlaybackId && ActiveState.LoopIndex == Context.LoopIndex && ActiveState.EventId == Context.EventId)
		{
			return Index;
		}
	}
	return -1;
}

void FAnimNotifyQueue::ProcessSegment(const FAnimPlaybackRecord& Record, const FAnimPlaybackSegment& Segment)
{
	const bool bForward = Segment.Direction == EAnimPlaybackDirection::Forward;
	const float SegmentDistance = bForward ? Segment.EndTime - Segment.StartTime : Segment.StartTime - Segment.EndTime;
	const auto ReachesNotifyTime = [&Segment, bForward](float NotifyTime)
	{
		// 시작 경계는 첫 진입과 루프 진입에서만 포함함.
		if (NotifyTime == Segment.StartTime)
		{
			return Segment.bIncludeStart;
		}
		if (bForward)
		{
			return Segment.StartTime < NotifyTime && NotifyTime <= Segment.EndTime;
		}
		return Segment.EndTime <= NotifyTime && NotifyTime < Segment.StartTime;
	};

	TArray<FAnimNotifyContext> SegmentEvents;

	for (const FAnimNotifyEvent& Notify : Record.Sequence->GetNotifies())
	{
		FAnimNotifyContext Context;
		Context.Sequence = Record.Sequence;
		Context.NotifyName = Notify.NotifyName;
		Context.EventId = Notify.EventId;
		Context.UpdateId = Record.UpdateId;
		Context.PlaybackId = Record.PlaybackId;
		Context.LoopIndex = Segment.LoopIndex;

		if (Notify.Duration == 0.0f)
		{
			if (ReachesNotifyTime(Notify.TriggerTime))
			{
				Context.AnimationTime = Notify.TriggerTime;
				Context.Kind = Notify.Kind;
				Context.Sound = Notify.Sound;
				Context.CameraShake = Notify.CameraShake;
				SegmentEvents.Add(Context);
			}
			continue;
		}

		const float StateEndTime = Notify.TriggerTime + Notify.Duration;
		const float EntryTime = bForward ? Notify.TriggerTime : StateEndTime;
		const float ExitTime = bForward ? StateEndTime : Notify.TriggerTime;
		const float OverlapStart = bForward ? std::max(Segment.StartTime, Notify.TriggerTime) : std::min(Segment.StartTime, StateEndTime);
		const float OverlapEnd = bForward ? std::min(Segment.EndTime, StateEndTime) : std::max(Segment.EndTime, Notify.TriggerTime);
		const float OverlapDistance = bForward ? OverlapEnd - OverlapStart : OverlapStart - OverlapEnd;

		int32 ActiveStateIndex = FindActiveStateIndex(Context);
		if (ActiveStateIndex < 0)
		{
			if (OverlapDistance <= 0.0f && !ReachesNotifyTime(EntryTime))
			{
				continue;
			}

			Context.Phase = EAnimNotifyPhase::Begin;
			Context.AnimationTime = OverlapStart;
			SegmentEvents.Add(Context);
			ActiveStates.Add(Context);
			ActiveStateIndex = ActiveStates.Num() - 1;
		}

		Context.NotifyName = ActiveStates[ActiveStateIndex].NotifyName;
		if (OverlapDistance > 0.0f)
		{
			// 클립에서 겹친 거리의 비율을 실제 경과 시간으로 환산함.
			Context.Phase = EAnimNotifyPhase::Tick;
			Context.AnimationTime = OverlapEnd;
			Context.StateTickSeconds = Segment.ElapsedSeconds * (OverlapDistance / SegmentDistance);
			SegmentEvents.Add(Context);
			ActiveStates[ActiveStateIndex].AnimationTime = OverlapEnd;
		}

		const bool bLeavesAtStart = SegmentDistance > 0.0f && Segment.StartTime == ExitTime;
		if (bLeavesAtStart || ReachesNotifyTime(ExitTime))
		{
			Context.Phase = EAnimNotifyPhase::End;
			Context.AnimationTime = ExitTime;
			Context.StateTickSeconds = 0.0f;
			SegmentEvents.Add(Context);
			ActiveStates.RemoveAt(ActiveStateIndex);
		}
	}

	// 재생 방향 순서로 전달하고 같은 시각의 Begin·Tick·End 순서는 유지함.
	const auto ComesBefore = [bForward](const FAnimNotifyContext& Left, const FAnimNotifyContext& Right)
	{
		return bForward ? Left.AnimationTime < Right.AnimationTime : Left.AnimationTime > Right.AnimationTime;
	};
	std::stable_sort(SegmentEvents.begin(), SegmentEvents.end(), ComesBefore);
	PendingEvents.Append(SegmentEvents);
}
