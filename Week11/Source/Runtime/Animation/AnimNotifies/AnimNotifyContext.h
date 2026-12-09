#pragma once

#include "Animation/AnimNotifies/AnimNotifyTypes.h"

class UAnimSequence;

enum class EAnimNotifyPhase : uint8
{
	Trigger,
	Begin,
	Tick,
	End
};

// 재생 중 판정된 이벤트 한 건을 전달함.
struct FAnimNotifyContext
{
	const UAnimSequence* Sequence = nullptr;
	FName NotifyName;
	uint32 EventId = 0;
	EAnimNotifyPhase Phase = EAnimNotifyPhase::Trigger;

	// 같은 Notify라도 재생 인스턴스와 루프 방문을 구분함.
	uint64 UpdateId = 0;
	uint64 PlaybackId = 0;
	int64 LoopIndex = 0;

	float AnimationTime = 0.0f;
	float StateTickSeconds = 0.0f; // Tick에 해당하는 실제 경과 시간
	bool bInterrupted = false; // 중단으로 발생한 End에서만 true
	EAnimNotifyKind Kind = EAnimNotifyKind::NamedEvent;
	FAnimNotifySoundSettings Sound;
	FAnimNotifyCameraShakeSettings CameraShake;
};
