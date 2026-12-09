#pragma once

#include "Animation/AnimNodes/AnimNode_AssetPlayerBase.h"

class UAnimSequence;

// B: 단일 시퀀스 재생기. A의 GetAnimationPose를 호출하고 시간·반복·종료를 관리한다.
// Update에서 FAnimPlaybackRecord를 만들고, Root Motion이 켜져 있으면 이동량을 AnimInstance에 누적한다.
struct FAnimNode_SequencePlayer : public FAnimNode_AssetPlayerBase
{
	UAnimSequence* Sequence = nullptr; // AssetManager 공유 자산, 비소유

	// 자산 교체: 기존 재생 중단(End) 후 Reset한다. null은 해제다.
	void SetSequence(UAnimSequence* InSequence);

	void Reset() override;
	void Update(const FAnimationUpdateContext& Context) override;
	void Evaluate(FPoseContext& Output) override;

	float GetCurrentAssetTime() const override;
	float GetCurrentAssetLength() const override;
	bool HasFinished() const override;
	void SetPosition(float Time) override;

private:
	float InternalTimeAccumulator = 0.0f;
	bool bExtractRootMotionThisUpdate = false; // Evaluate에서 Root Lock 적용 여부
};
