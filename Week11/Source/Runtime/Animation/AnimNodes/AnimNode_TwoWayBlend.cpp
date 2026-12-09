#include "EnginePCH.h"
#include "AnimNode_TwoWayBlend.h"
#include "Animation/AnimationRuntime.h"

namespace
{
	// 이 값 이하의 가중치는 0으로 보고 해당 입력의 Update/Evaluate를 건너뛴다.
	constexpr float ZeroAnimWeightThreshold = 1.e-5f;

	float SanitizeAlpha(float InAlpha)
	{
		// NaN은 A쪽으로 보낸다. (NaN과의 비교는 항상 false)
		if (!(InAlpha == InAlpha))
		{
			return 0.0f;
		}
		return FMath::Clamp(InAlpha, 0.0f, 1.0f);
	}
}

void FAnimNode_TwoWayBlend::Initialize(UAnimInstance& Instance)
{
	FAnimNode_Base::Initialize(Instance);

	A.Initialize(Instance);
	B.Initialize(Instance);
	InternalAlpha = SanitizeAlpha(Alpha);
}

void FAnimNode_TwoWayBlend::Reset()
{
	A.Reset();
	B.Reset();
	// Reset 직후 Update 없이 Evaluate가 와도 현재 Alpha 기준으로 포즈를 낸다.
	InternalAlpha = SanitizeAlpha(Alpha);
}

void FAnimNode_TwoWayBlend::Update(const FAnimationUpdateContext& Context)
{
	InternalAlpha = SanitizeAlpha(Alpha);

	const float WeightA = 1.0f - InternalAlpha;
	const float WeightB = InternalAlpha;

	// 가중치 0인 입력은 시간도 진행하지 않는다. (Notify/Root Motion도 발생하지 않음)
	if (WeightA > ZeroAnimWeightThreshold)
	{
		A.Update(Context.FractionalWeight(WeightA));
	}
	if (WeightB > ZeroAnimWeightThreshold)
	{
		B.Update(Context.FractionalWeight(WeightB));
	}
}

void FAnimNode_TwoWayBlend::Evaluate(FPoseContext& Output)
{
	// Evaluate는 InternalAlpha만 읽고 멤버를 바꾸지 않는다. 같은 스텝에 여러 번 불려도 결과가 같다.
	const float WeightB = InternalAlpha;
	const float WeightA = 1.0f - WeightB;

	if (WeightB <= ZeroAnimWeightThreshold)
	{
		A.Evaluate(Output);
		return;
	}
	if (WeightA <= ZeroAnimWeightThreshold)
	{
		B.Evaluate(Output);
		return;
	}

	FPoseContext PoseA(Output.AnimInstance);
	FPoseContext PoseB(Output.AnimInstance);
	A.Evaluate(PoseA);
	B.Evaluate(PoseB);

	// 한쪽이 빈 포즈(Skeleton 없음 등)면 블렌드할 수 없으므로 유효한 쪽을 그대로 쓴다.
	const bool bValidA = PoseA.Pose.Skeleton != nullptr;
	const bool bValidB = PoseB.Pose.Skeleton != nullptr;
	if (bValidA && bValidB
		&& FAnimationRuntime::BlendTwoPosesTogether(PoseA.Pose, PoseB.Pose, WeightB, Output.Pose))
	{
		return;
	}

	if (bValidA && (!bValidB || WeightA >= WeightB))
	{
		Output.Pose = std::move(PoseA.Pose);
	}
	else if (bValidB)
	{
		Output.Pose = std::move(PoseB.Pose);
	}
	else
	{
		Output.ResetToRefPose();
	}
}
