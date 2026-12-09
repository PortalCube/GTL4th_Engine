#include "EnginePCH.h"
#include "AnimNode_BlendSpacePlayer.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationRuntime.h"
#include "Animation/BlendSpace1D.h"

void FAnimNode_BlendSpacePlayer::SetBlendSpace(UBlendSpace1D* InBlendSpace)
{
	if (BlendSpace == InBlendSpace)
	{
		return;
	}

	BlendSpace = InBlendSpace;
	CachedWeights.Reset();
	DominantSampleIndex = -1;
	Reset();
}

void FAnimNode_BlendSpacePlayer::Reset()
{
	FAnimNode_AssetPlayerBase::Reset();

	// 역재생은 위상 끝(1)에서, 그 외에는 0에서 시작한다.
	NormalizedTime = PlayRate < 0.0f ? 1.0f : 0.0f;
	bExtractRootMotionThisUpdate = false;
}

void FAnimNode_BlendSpacePlayer::CalculateSampleWeights(float InX, TArray<FBlendSampleWeight>& OutWeights) const
{
	OutWeights.Reset();
	if (!BlendSpace)
	{
		return;
	}

	// 자산이 X 오름차순 정렬과 중복 없음을 보장한다.
	const TArray<FBlendSample>& Samples = BlendSpace->GetBlendSamples();
	const int32 NumSamples = static_cast<int32>(Samples.Num());
	if (NumSamples == 0)
	{
		return;
	}

	// 범위 밖 입력은 끝 샘플로 Clamp한다.
	if (NumSamples == 1 || InX <= Samples[0].SampleValue.X)
	{
		OutWeights.Add({ 0, 1.0f });
		return;
	}
	if (InX >= Samples[NumSamples - 1].SampleValue.X)
	{
		OutWeights.Add({ NumSamples - 1, 1.0f });
		return;
	}

	for (int32 Index = 0; Index + 1 < NumSamples; ++Index)
	{
		const float Low = Samples[Index].SampleValue.X;
		const float High = Samples[Index + 1].SampleValue.X;
		if (InX >= Low && InX <= High)
		{
			const float Alpha = (InX - Low) / (High - Low);
			if (Alpha < 1.0f)
			{
				OutWeights.Add({ Index, 1.0f - Alpha });
			}
			if (Alpha > 0.0f)
			{
				OutWeights.Add({ Index + 1, Alpha });
			}
			return;
		}
	}
}

int32 FAnimNode_BlendSpacePlayer::FindDominantSample(const TArray<FBlendSampleWeight>& Weights) const
{
	// 동률이면 정렬된 앞 샘플(먼저 추가된 쪽)을 유지한다.
	int32 Dominant = -1;
	float BestWeight = -1.0f;
	for (const FBlendSampleWeight& Entry : Weights)
	{
		if (Entry.Weight > BestWeight)
		{
			BestWeight = Entry.Weight;
			Dominant = Entry.SampleIndex;
		}
	}
	return Dominant;
}

float FAnimNode_BlendSpacePlayer::CalculateEffectiveLength(const TArray<FBlendSampleWeight>& Weights) const
{
	if (!BlendSpace)
	{
		return 0.0f;
	}

	const TArray<FBlendSample>& Samples = BlendSpace->GetBlendSamples();
	float Length = 0.0f;
	for (const FBlendSampleWeight& Entry : Weights)
	{
		const UAnimSequence* Sequence = Samples[Entry.SampleIndex].Animation;
		Length += Entry.Weight * (Sequence ? Sequence->GetPlayLength() : 0.0f);
	}
	return Length;
}

void FAnimNode_BlendSpacePlayer::Update(const FAnimationUpdateContext& Context)
{
	UAnimInstance* Instance = Context.AnimInstance ? Context.AnimInstance : OwningInstance;
	bExtractRootMotionThisUpdate = Context.bExtractRootMotion;

	// 입력 X로 가중치를 확정한다. Evaluate는 이 값만 사용한다.
	CalculateSampleWeights(X, CachedWeights);
	DominantSampleIndex = FindDominantSample(CachedWeights);

	if (!BlendSpace || !Instance || CachedWeights.IsEmpty())
	{
		return;
	}

	const TArray<FBlendSample>& Samples = BlendSpace->GetBlendSamples();
	const float EffectiveLength = CalculateEffectiveLength(CachedWeights);
	const float PreviousPhase = NormalizedTime;

	// 공통 위상 P를 [0, 1] 구간으로 진행한다. 속도는 유효 길이 L에 반비례한다.
	TArray<FAnimPlaybackSegment> PhaseSegments;
	int32 LoopCrossings = 0;
	if (bPlaying && !bFinished && EffectiveLength > 0.0f)
	{
		bool bReachedEnd = false;
		FAnimationRuntime::AdvanceTime(
			NormalizedTime, Context.DeltaSeconds, PlayRate / EffectiveLength, 1.0f, bLooping,
			LoopIndex, PhaseSegments, LoopCrossings, bReachedEnd);
		bFinished = bReachedEnd;
	}

	EAnimPlaybackChange Change = EAnimPlaybackChange::Advance;
	if (bPendingEntry && !PhaseSegments.IsEmpty())
	{
		PhaseSegments[0].bIncludeStart = true;
		bPendingEntry = false;
		Change = EAnimPlaybackChange::Restart;
	}
	else if (bPendingSeekRecord)
	{
		Change = EAnimPlaybackChange::Seek;
	}
	bPendingSeekRecord = false;

	// 위상 구간을 샘플 시퀀스의 시간 구간으로 바꾼다.
	auto ToSequenceSegments = [&PhaseSegments](float SequenceLength)
	{
		TArray<FAnimPlaybackSegment> Result = PhaseSegments;
		for (FAnimPlaybackSegment& Segment : Result)
		{
			Segment.StartTime *= SequenceLength;
			Segment.EndTime *= SequenceLength;
		}
		return Result;
	};

	// Notify는 최대 가중치 샘플 하나만 기록한다.
	if (DominantSampleIndex >= 0)
	{
		const UAnimSequence* Dominant = Samples[DominantSampleIndex].Animation;
		const float DominantLength = Dominant ? Dominant->GetPlayLength() : 0.0f;

		FAnimPlaybackRecord Record;
		Record.UpdateId = Context.UpdateId;
		Record.PlaybackId = PlaybackId;
		Record.Sequence = Dominant;
		Record.Change = Change;
		Record.PreviousTime = PreviousPhase * DominantLength;
		Record.CurrentTime = NormalizedTime * DominantLength;
		Record.Weight = Context.FinalBlendWeight;
		Record.LoopCrossings = LoopCrossings;
		Record.bGenerateNotifies = Context.bGenerateNotifies;
		Record.Segments = ToSequenceSegments(DominantLength);
		Instance->RecordPlayback(Record);
	}

	// Root Motion은 샘플별 이동량을 샘플 가중치만큼 누적한다.
	if (Context.bExtractRootMotion && !PhaseSegments.IsEmpty())
	{
		for (const FBlendSampleWeight& Entry : CachedWeights)
		{
			const UAnimSequence* Sequence = Samples[Entry.SampleIndex].Animation;
			if (!Sequence)
			{
				continue;
			}
			Instance->AccumulateRootMotion(
				FAnimationRuntime::ExtractRootMotion(*Sequence, ToSequenceSegments(Sequence->GetPlayLength()),
					Instance->GetSkeletalMesh()),
				Context.FinalBlendWeight * Entry.Weight);
		}
	}
}

void FAnimNode_BlendSpacePlayer::Evaluate(FPoseContext& Output)
{
	if (!BlendSpace)
	{
		Output.ResetToRefPose();
		return;
	}

	// Update 전에 Evaluate가 먼저 불려도 현재 X로 포즈를 낼 수 있게 한다. 멤버는 바꾸지 않는다.
	TArray<FBlendSampleWeight> LocalWeights;
	const TArray<FBlendSampleWeight>* Weights = &CachedWeights;
	if (CachedWeights.IsEmpty())
	{
		CalculateSampleWeights(X, LocalWeights);
		Weights = &LocalWeights;
	}
	if (Weights->IsEmpty())
	{
		Output.ResetToRefPose();
		return;
	}

	const TArray<FBlendSample>& Samples = BlendSpace->GetBlendSamples();
	TArray<FLocalPose> SamplePoses;
	SamplePoses.Reserve(Weights->Num());
	TArray<float> SampleWeights;

	for (const FBlendSampleWeight& Entry : *Weights)
	{
		const UAnimSequence* Sequence = Samples[Entry.SampleIndex].Animation;
		if (!Sequence)
		{
			continue;
		}

		FAnimExtractContext ExtractContext;
		ExtractContext.CurrentTime = NormalizedTime * Sequence->GetPlayLength();
		ExtractContext.bExtractRootMotion = bExtractRootMotionThisUpdate;
		ExtractContext.TargetMesh = Output.AnimInstance ? Output.AnimInstance->GetSkeletalMesh() : nullptr;

		FLocalPose Pose;
		Sequence->GetAnimationPose(Pose, ExtractContext);
		if (!Pose.Skeleton)
		{
			continue;
		}
		SamplePoses.Add(std::move(Pose));
		SampleWeights.Add(Entry.Weight);
	}

	if (SamplePoses.IsEmpty())
	{
		Output.ResetToRefPose();
		return;
	}
	if (SamplePoses.Num() == 1)
	{
		Output.Pose = std::move(SamplePoses[0]);
		return;
	}

	// 빠진 샘플이 있어도 합이 1이 되도록 정규화한다.
	float WeightSum = 0.0f;
	for (float Weight : SampleWeights)
	{
		WeightSum += Weight;
	}
	TArray<const FLocalPose*> PosePointers;
	for (int32 Index = 0; Index < static_cast<int32>(SamplePoses.Num()); ++Index)
	{
		PosePointers.Add(&SamplePoses[Index]);
		SampleWeights[Index] /= WeightSum;
	}

	if (!FAnimationRuntime::BlendPosesTogether(PosePointers, SampleWeights, Output.Pose))
	{
		Output.Pose = std::move(SamplePoses[0]);
	}
}

float FAnimNode_BlendSpacePlayer::GetCurrentAssetTime() const
{
	return NormalizedTime * GetCurrentAssetLength();
}

float FAnimNode_BlendSpacePlayer::GetCurrentAssetLength() const
{
	if (!CachedWeights.IsEmpty())
	{
		return CalculateEffectiveLength(CachedWeights);
	}

	TArray<FBlendSampleWeight> Weights;
	CalculateSampleWeights(X, Weights);
	return CalculateEffectiveLength(Weights);
}

bool FAnimNode_BlendSpacePlayer::HasFinished() const
{
	return bFinished;
}

void FAnimNode_BlendSpacePlayer::SetPosition(float Time)
{
	const float Length = GetCurrentAssetLength();
	NormalizedTime = Length > 0.0f ? FMath::Clamp(Time / Length, 0.0f, 1.0f) : 0.0f;

	// 조용한 Seek: 이동 지점의 Notify는 만들지 않고, 활성 State만 종료한다.
	if (OwningInstance)
	{
		if (PlaybackId != 0)
		{
			OwningInstance->InterruptPlayback(PlaybackId);
		}
		OwningInstance->DiscardRootMotion();
	}

	bFinished = false;
	bPendingSeekRecord = true;
}
