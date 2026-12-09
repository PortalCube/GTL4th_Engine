#pragma once

#include "Animation/AnimNodeBase.h"

// B: 자산을 재생하는 노드의 공통 기반이다. C의 상태 머신은 이 인터페이스로 종료를 조회한다.
struct FAnimNode_AssetPlayerBase : public FAnimNode_Base
{
	float PlayRate = 1.0f; // 음수는 역재생, 0은 시간 정지
	bool bLooping = true;
	bool bPlaying = true;

	void Initialize(UAnimInstance& Instance) override;

	// PlayRate < 0이면 Duration, 그 외에는 0에서 시작하고 새 PlaybackId를 발급한다.
	// 기존 PlaybackId는 InterruptPlayback으로 중단한다.
	void Reset() override;

	virtual float GetCurrentAssetTime() const = 0;
	virtual float GetCurrentAssetLength() const = 0;
	virtual bool HasFinished() const = 0;

	// 조용한 Seek: Trigger/Begin 없음, 활성 State End, Root Motion 누적 폐기, 종료 상태 재설정.
	virtual void SetPosition(float Time) = 0;

	// 시각은 바꾸지 않는다. 방향이 바뀌면 종료 상태를 재판정한다.
	virtual void SetPlayRate(float InPlayRate);

	uint64 GetPlaybackId() const { return PlaybackId; }

protected:
	UAnimInstance* OwningInstance = nullptr; // 비소유
	uint64 PlaybackId = 0;
	int64 LoopIndex = 0;
	bool bFinished = false;
	bool bPendingEntry = true; // 재생 진입점(bIncludeStart) 기록 대기
	bool bPendingSeekRecord = false;
};
