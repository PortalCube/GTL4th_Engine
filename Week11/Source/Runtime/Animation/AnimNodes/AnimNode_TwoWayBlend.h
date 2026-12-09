#pragma once

#include "Animation/AnimNodeBase.h"

// B: 두 입력 포즈를 Alpha로 섞는다. Alpha=0은 A, 1은 B.
// Update는 각 입력에 (1-Alpha)/Alpha 가중치를 전달하고, 가중치 0인 쪽은 Update를 건너뛴다.
struct FAnimNode_TwoWayBlend : public FAnimNode_Base
{
	FPoseLink A;
	FPoseLink B;
	float Alpha = 0.0f; // [0, 1]로 Clamp

	void Initialize(UAnimInstance& Instance) override;
	void Reset() override;
	void Update(const FAnimationUpdateContext& Context) override;
	void Evaluate(FPoseContext& Output) override;

private:
	float InternalAlpha = 0.0f; // Update에서 확정한 값. Evaluate는 이 값만 사용
};
