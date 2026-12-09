#include "EnginePCH.h"
#include "AnimNode_AssetPlayerBase.h"
#include "Animation/AnimInstance.h"

void FAnimNode_AssetPlayerBase::Initialize(UAnimInstance& Instance)
{
	OwningInstance = &Instance;
	PlaybackId = 0; // 이전 인스턴스에서 받은 ID를 중단 대상으로 보내지 않는다.
	Reset();
}

void FAnimNode_AssetPlayerBase::Reset()
{
	// 기존 재생의 활성 NotifyState는 End를 받고, 새 재생은 새 ID로 구분된다.
	if (OwningInstance && PlaybackId != 0)
	{
		OwningInstance->InterruptPlayback(PlaybackId);
	}

	PlaybackId = OwningInstance ? OwningInstance->AllocatePlaybackId() : 0;
	LoopIndex = 0;
	bFinished = false;
	bPendingEntry = true;
	bPendingSeekRecord = false;
}

void FAnimNode_AssetPlayerBase::SetPlayRate(float InPlayRate)
{
	PlayRate = InPlayRate;

	// 끝에 멈춰 있다가 반대 방향으로 바뀌면 다시 재생할 수 있어야 한다.
	if (bFinished)
	{
		const float Time = GetCurrentAssetTime();
		const float Length = GetCurrentAssetLength();
		const bool bAtForwardEnd = Time >= Length;
		const bool bAtReverseEnd = Time <= 0.0f;
		bFinished = (PlayRate > 0.0f && bAtForwardEnd) || (PlayRate < 0.0f && bAtReverseEnd) || PlayRate == 0.0f;
	}
}
