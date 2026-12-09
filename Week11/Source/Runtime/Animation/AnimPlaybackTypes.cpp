#include "EnginePCH.h"
#include "AnimPlaybackTypes.h"

#include <algorithm>
#include <cmath>

namespace
{
	// Identity → Rotation 사이를 Weight만큼 보간한 회전 (최단 경로).
	FQuat ScaleRotation(const FQuat& Rotation, float Weight)
	{
		FQuat Q = Rotation.Normalized();
		if (Q.W < 0.0f)
		{
			Q = FQuat(-Q.X, -Q.Y, -Q.Z, -Q.W);
		}

		const float SinHalf = std::sqrt(std::max(0.0f, 1.0f - Q.W * Q.W));
		if (SinHalf < 1.0e-6f)
		{
			return FQuat::Identity();
		}

		const float Angle = 2.0f * std::acos(std::clamp(Q.W, -1.0f, 1.0f));
		const FVector Axis(Q.X / SinHalf, Q.Y / SinHalf, Q.Z / SinHalf);
		return FQuat::MakeFromAxisAngle(Axis, Angle * Weight);
	}
}

void FRootMotionMovementParams::Clear()
{
	bHasRootMotion = false;
	Translation = FVector::ZeroVector;
	Rotation = FQuat::Identity();
}

void FRootMotionMovementParams::Accumulate(const FRootMotionMovementParams& Delta)
{
	if (!Delta.bHasRootMotion)
	{
		return;
	}

	// Delta는 this가 끝난 시점의 루트 기준 변화량이다.
	Translation = Translation + Rotation.RotateVector(Delta.Translation);
	Rotation = (Rotation * Delta.Rotation).Normalized();
	bHasRootMotion = true;
}

void FRootMotionMovementParams::AccumulateWithBlend(const FRootMotionMovementParams& Delta, float Weight)
{
	if (!Delta.bHasRootMotion || Weight <= 0.0f)
	{
		return;
	}

	Weight = std::min(Weight, 1.0f);

	FRootMotionMovementParams Scaled;
	Scaled.bHasRootMotion = true;
	Scaled.Translation = Delta.Translation * Weight;
	Scaled.Rotation = Weight >= 1.0f ? Delta.Rotation : ScaleRotation(Delta.Rotation, Weight);
	Accumulate(Scaled);
}

FRootMotionMovementParams FRootMotionMovementParams::Identity()
{
	return FRootMotionMovementParams();
}

// ===================== Update Rate =====================

void FAnimUpdateRateParameters::SetRates(int32 InUpdateRate, int32 InEvaluationRate)
{
	UpdateRate = std::max(InUpdateRate, 1);
	// Update하지 않은 프레임에 Evaluate하면 이전과 같은 포즈만 다시 계산한다. 그래서 배수로 맞춘다.
	EvaluationRate = std::max((InEvaluationRate / UpdateRate) * UpdateRate, UpdateRate);
}

void FAnimUpdateRateParameters::Tick(uint64 FrameCounter, uint32 FrameShift, float DeltaTime, bool bNeedsValidRootMotion)
{
	const uint64 Counter = FrameCounter + FrameShift;
	bSkipUpdate = (Counter % static_cast<uint64>(UpdateRate)) > 0 && !bNeedsValidRootMotion;
	bSkipEvaluation = (Counter % static_cast<uint64>(EvaluationRate)) > 0;

	if (bSkipUpdate)
	{
		SkippedTime += DeltaTime;
		AdditionalTime = 0.0f;
	}
	else
	{
		AdditionalTime = SkippedTime;
		SkippedTime = 0.0f;
	}
}

float FAnimUpdateRateParameters::GetInterpolationAlpha() const
{
	return 0.25f + 1.0f / static_cast<float>(std::max(EvaluationRate, 2) * 2);
}

void FAnimUpdateRateParameters::ResetFrameState()
{
	bSkipUpdate = false;
	bSkipEvaluation = false;
	SkippedTime = 0.0f;
	AdditionalTime = 0.0f;
}
