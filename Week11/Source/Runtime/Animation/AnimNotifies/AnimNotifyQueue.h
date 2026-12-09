#pragma once

#include "Animation/AnimNotifies/AnimNotifyContext.h"
#include "Animation/AnimPlaybackTypes.h"

class USkeletalMeshComponent;

class FAnimNotifyQueue
{
public:
	void Process(uint64 UpdateId, const TArray<FAnimPlaybackRecord>& Records);
	void Interrupt(uint64 UpdateId, uint64 PlaybackId);
	void InterruptAll(uint64 UpdateId);
	void Dispatch(USkeletalMeshComponent& Component);

private:
	void ProcessSegment(const FAnimPlaybackRecord& Record, const FAnimPlaybackSegment& Segment);
	int32 FindActiveStateIndex(const FAnimNotifyContext& Context) const;
	void QueueInterruptedEnd(uint64 UpdateId, const FAnimNotifyContext& ActiveState);

	// Begin 이후 End까지 유지하며 Sequence, PlaybackId, LoopIndex, EventId로 찾음.
	TArray<FAnimNotifyContext> ActiveStates;

	// Trigger와 Begin·Tick·End를 발생 순서대로 쌓고 Dispatch에서 소비함.
	TArray<FAnimNotifyContext> PendingEvents;
};
