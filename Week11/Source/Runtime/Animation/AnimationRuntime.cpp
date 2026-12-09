#include "EnginePCH.h"
#include "Render/SkeletalMesh.h"
#include "AnimationRuntime.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"

#include <algorithm>
#include <cmath>

namespace
{
	// 아주 짧은 클립을 큰 DeltaTime으로 반복할 때 구간 수가 폭증하지 않도록 제한한다.
	constexpr int32 MaxLoopSegmentsPerUpdate = 64;

	FVector LerpVector(const FVector& A, const FVector& B, float Alpha)
	{
		return FVector(std::lerp(A.X, B.X, Alpha), std::lerp(A.Y, B.Y, Alpha), std::lerp(A.Z, B.Z, Alpha));
	}

	bool ArePosesCompatible(const FLocalPose& A, const FLocalPose& B)
	{
		return A.Skeleton && B.Skeleton && A.LocalTransforms.Num() == B.LocalTransforms.Num();
	}

	void AddSegment(
		TArray<FAnimPlaybackSegment>& OutSegments,
		float Start, float End, float PlayRate, int64 LoopIndex,
		EAnimPlaybackDirection Direction, bool bIncludeStart)
	{
		FAnimPlaybackSegment Segment;
		Segment.StartTime = Start;
		Segment.EndTime = End;
		Segment.ElapsedSeconds = std::abs(End - Start) / std::abs(PlayRate);
		Segment.LoopIndex = LoopIndex;
		Segment.Direction = Direction;
		Segment.bIncludeStart = bIncludeStart;
		OutSegments.Add(Segment);
	}
}

// ===================== 블렌딩 =====================

FAnimBoneTransform FAnimationRuntime::BlendTransform(
	const FAnimBoneTransform& A, const FAnimBoneTransform& B, float Alpha)
{
	FAnimBoneTransform Result;
	Result.Translation = LerpVector(A.Translation, B.Translation, Alpha);
	Result.Scale3D = LerpVector(A.Scale3D, B.Scale3D, Alpha);
	Result.Rotation = FMath::Slerp(A.Rotation, B.Rotation, Alpha).Normalized();
	return Result;
}

bool FAnimationRuntime::BlendTwoPosesTogether(
	const FLocalPose& A, const FLocalPose& B, float Alpha, FLocalPose& OutPose)
{
	if (!ArePosesCompatible(A, B))
	{
		return false;
	}

	Alpha = FMath::Clamp(Alpha, 0.0f, 1.0f);

	// OutPose가 A나 B와 같은 객체여도 안전하도록 임시 결과에 계산한다.
	FLocalPose Result;
	Result.Skeleton = A.Skeleton;
	Result.LocalTransforms.Reset(A.LocalTransforms.Num());
	for (int32 Index = 0; Index < static_cast<int32>(A.LocalTransforms.Num()); ++Index)
	{
		Result.LocalTransforms.Add(BlendTransform(A.LocalTransforms[Index], B.LocalTransforms[Index], Alpha));
	}

	OutPose = std::move(Result);
	return true;
}

bool FAnimationRuntime::BlendPosesTogether(
	const TArray<const FLocalPose*>& Poses, const TArray<float>& Weights, FLocalPose& OutPose)
{
	if (Poses.IsEmpty() || Poses.Num() != Weights.Num() || !Poses[0])
	{
		return false;
	}

	const FLocalPose& First = *Poses[0];
	for (const FLocalPose* Pose : Poses)
	{
		if (!Pose || !ArePosesCompatible(First, *Pose))
		{
			return false;
		}
	}

	const int32 NumBones = static_cast<int32>(First.LocalTransforms.Num());
	FLocalPose Result;
	Result.Skeleton = First.Skeleton;
	Result.LocalTransforms.Reset(NumBones);

	for (int32 Bone = 0; Bone < NumBones; ++Bone)
	{
		FVector Translation = FVector::ZeroVector;
		FVector Scale = FVector::ZeroVector;
		float QX = 0.0f, QY = 0.0f, QZ = 0.0f, QW = 0.0f;

		const FQuat Reference = First.LocalTransforms[Bone].Rotation;
		for (int32 PoseIndex = 0; PoseIndex < static_cast<int32>(Poses.Num()); ++PoseIndex)
		{
			const float Weight = Weights[PoseIndex];
			const FAnimBoneTransform& Source = Poses[PoseIndex]->LocalTransforms[Bone];

			Translation += Source.Translation * Weight;
			Scale += Source.Scale3D * Weight;

			// q와 -q는 같은 회전이므로 기준과 같은 반구로 맞춘 뒤 가중합(nlerp)한다.
			const float Sign = FQuat::Dot(Reference, Source.Rotation) < 0.0 ? -1.0f : 1.0f;
			QX += Source.Rotation.X * Weight * Sign;
			QY += Source.Rotation.Y * Weight * Sign;
			QZ += Source.Rotation.Z * Weight * Sign;
			QW += Source.Rotation.W * Weight * Sign;
		}

		FAnimBoneTransform Blended;
		Blended.Translation = Translation;
		Blended.Scale3D = Scale;
		const float LengthSquared = QX * QX + QY * QY + QZ * QZ + QW * QW;
		Blended.Rotation = LengthSquared > SMALL_NUMBER ? FQuat(QX, QY, QZ, QW).Normalized() : Reference;
		Result.LocalTransforms.Add(Blended);
	}

	OutPose = std::move(Result);
	return true;
}

// ===================== 시간 진행 =====================

void FAnimationRuntime::AdvanceTime(
	float& InOutTime,
	float DeltaSeconds,
	float PlayRate,
	float Length,
	bool bLooping,
	int64& InOutLoopIndex,
	TArray<FAnimPlaybackSegment>& OutSegments,
	int32& OutLoopCrossings,
	bool& bOutFinished)
{
	OutSegments.Reset();
	OutLoopCrossings = 0;
	bOutFinished = false;

	// 길이 0 클립: 한 번의 Update를 0 지점 구간으로 기록하고 종료한다. 반복하지 않는다.
	if (Length <= 0.0f)
	{
		InOutTime = 0.0f;
		FAnimPlaybackSegment Segment;
		Segment.ElapsedSeconds = std::max(0.0f, DeltaSeconds);
		Segment.LoopIndex = InOutLoopIndex;
		Segment.bIncludeStart = true;
		OutSegments.Add(Segment);
		bOutFinished = true;
		return;
	}

	InOutTime = FMath::Clamp(InOutTime, 0.0f, Length);

	const float Delta = DeltaSeconds * PlayRate;
	if (Delta == 0.0f || !std::isfinite(Delta))
	{
		return;
	}

	const bool bForward = Delta > 0.0f;
	const EAnimPlaybackDirection Direction = bForward ? EAnimPlaybackDirection::Forward : EAnimPlaybackDirection::Reverse;
	float Remaining = std::abs(Delta);
	bool bIncludeStart = false;

	while (Remaining > 0.0f)
	{
		const float DistanceToEnd = bForward ? (Length - InOutTime) : InOutTime;

		// 경계 안에서 끝나는 경우
		if (Remaining < DistanceToEnd)
		{
			const float NewTime = bForward ? InOutTime + Remaining : InOutTime - Remaining;
			AddSegment(OutSegments, InOutTime, NewTime, PlayRate, InOutLoopIndex, Direction, bIncludeStart);
			InOutTime = NewTime;
			return;
		}

		// 경계(끝 또는 0)까지 진행
		const float Boundary = bForward ? Length : 0.0f;
		if (DistanceToEnd > 0.0f || bIncludeStart)
		{
			AddSegment(OutSegments, InOutTime, Boundary, PlayRate, InOutLoopIndex, Direction, bIncludeStart);
		}
		Remaining -= DistanceToEnd;
		InOutTime = Boundary;

		if (!bLooping)
		{
			bOutFinished = true;
			return;
		}

		// 반대쪽 끝으로 넘어가 다음 루프를 시작한다.
		InOutTime = bForward ? 0.0f : Length;
		InOutLoopIndex += bForward ? 1 : -1;
		++OutLoopCrossings;
		bIncludeStart = true;

		if (OutLoopCrossings >= MaxLoopSegmentsPerUpdate)
		{
			// 상한 이후의 완전한 루프는 접고, 실제 도착 구간은 기록함.
			Remaining = std::fmod(Remaining, Length);
			const float FinalTime = bForward ? Remaining : Length - Remaining;
			AddSegment(OutSegments, InOutTime, FinalTime, PlayRate, InOutLoopIndex, Direction, bIncludeStart);
			InOutTime = FinalTime;
			return;
		}

		// 정확히 경계에서 끝났으면 루프 진입점만 기록한다.
		if (Remaining == 0.0f)
		{
			AddSegment(OutSegments, InOutTime, InOutTime, PlayRate, InOutLoopIndex, Direction, true);
			return;
		}
	}
}

// ===================== Root Motion =====================

bool FAnimationRuntime::DecomposeSwingTwistZ(const FQuat& Rotation, FQuat& OutSwing, FQuat& OutTwist)
{
	const FQuat Q = Rotation.Normalized();
	const double TwistLengthSquared = double(Q.Z) * Q.Z + double(Q.W) * Q.W;
	if (TwistLengthSquared <= SMALL_NUMBER)
	{
		OutSwing = Q;
		OutTwist = FQuat::Identity();
		return false;
	}

	const float InverseLength = static_cast<float>(1.0 / std::sqrt(TwistLengthSquared));
	OutTwist = FQuat(0.0f, 0.0f, Q.Z * InverseLength, Q.W * InverseLength);
	OutSwing = (Q * OutTwist.UnitInverse()).Normalized();
	return true;
}

FRootMotionMovementParams FAnimationRuntime::ExtractRootMotionFromRange(
	const UAnimSequence& Sequence, float StartTime, float EndTime, const USkeletalMesh* TargetMesh)
{
	const USkeleton* Skeleton = Sequence.GetSkeleton();
	if (!Skeleton || Skeleton->GetReferenceSkeleton().BonePose.IsEmpty())
	{
		return FRootMotionMovementParams::Identity();
	}

	FAnimBoneTransform StartRoot;
	FAnimBoneTransform EndRoot;
	if (!Sequence.SampleRootTransform(StartTime, StartRoot) || !Sequence.SampleRootTransform(EndTime, EndRoot))
	{
		return FRootMotionMovementParams::Identity();
	}

	// 포즈 평가(GetAnimationPose)의 Root Lock과 같은 기준을 씁니다. TargetMesh가 있으면 메시 레퍼런스 포즈 기준입니다.
	FAnimBoneTransform LockRoot;
	Sequence.GetRootLockTransform(LockRoot, TargetMesh);

	// 포즈의 루트는 Lock 변환 L에 고정되어 보인다. 루트가 Start → End로 움직인 만큼
	// 컴포넌트가 대신 움직여야 하므로, 컴포넌트 로컬 변화량은 L · Start⁻¹ · End · L⁻¹ 이다.
	// (언리얼 ExtractRootMotionFromRange와 같은 식. 이동·회전 전체가 대상이며 스케일은 다루지 않는다.)
	const FQuat LockRotation = LockRoot.Rotation.Normalized();
	const FQuat StartToLock = (LockRotation * StartRoot.Rotation.Normalized().UnitInverse()).Normalized();
	const FQuat DeltaRotation =
		(StartToLock * EndRoot.Rotation.Normalized() * LockRotation.UnitInverse()).Normalized();

	FRootMotionMovementParams Result;
	Result.bHasRootMotion = true;
	Result.Rotation = DeltaRotation;
	// 뒤의 두 항은 Lock 위치가 원점이 아닐 때, 회전이 컴포넌트 원점 기준으로 일어나는 것을 보정한다.
	Result.Translation = StartToLock.RotateVector(EndRoot.Translation - StartRoot.Translation) +
		LockRoot.Translation - DeltaRotation.RotateVector(LockRoot.Translation);
	return Result;
}

FRootMotionMovementParams FAnimationRuntime::ExtractRootMotion(
	const UAnimSequence& Sequence, const TArray<FAnimPlaybackSegment>& Segments,
	const USkeletalMesh* TargetMesh)
{
	// 루프 경계에서 끊긴 구간별 변화량을 시간 순서대로 합성한다.
	// 역재생 구간은 Start > End이므로 자연히 역방향 변화량이 된다.
	FRootMotionMovementParams Result = FRootMotionMovementParams::Identity();

	// 자산이 Root Motion을 허용하지 않으면 이동량이 없다 (bHasRootMotion=false).
	// GetAnimationPose도 같은 조건으로 루트를 고정하지 않으므로 둘이 항상 짝이 맞는다.
	if (!Sequence.IsRootMotionEnabled())
	{
		return Result;
	}

	for (const FAnimPlaybackSegment& Segment : Segments)
	{
		if (Segment.StartTime == Segment.EndTime)
		{
			continue;
		}
		Result.Accumulate(ExtractRootMotionFromRange(Sequence, Segment.StartTime, Segment.EndTime, TargetMesh));
	}
	return Result;
}
