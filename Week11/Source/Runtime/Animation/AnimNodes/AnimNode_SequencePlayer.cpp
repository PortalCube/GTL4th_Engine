#include "EnginePCH.h"
#include "AnimNode_SequencePlayer.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationRuntime.h"

void FAnimNode_SequencePlayer::SetSequence(UAnimSequence* InSequence)
{
	if (Sequence == InSequence)
	{
		return;
	}

	Sequence = InSequence;
	Reset(); // 기존 재생 중단 + 새 PlaybackId. null이면 다음 Evaluate부터 바인드 포즈다.
}

void FAnimNode_SequencePlayer::Reset()
{
	FAnimNode_AssetPlayerBase::Reset();

	// 역재생은 끝에서, 그 외에는 처음부터 시작한다.
	InternalTimeAccumulator = PlayRate < 0.0f ? GetCurrentAssetLength() : 0.0f;
	bExtractRootMotionThisUpdate = false;
}

void FAnimNode_SequencePlayer::Update(const FAnimationUpdateContext& Context)
{
	UAnimInstance* Instance = Context.AnimInstance ? Context.AnimInstance : OwningInstance;
	bExtractRootMotionThisUpdate = Context.bExtractRootMotion;

	if (!Sequence || !Instance)
	{
		return;
	}

	const float Length = Sequence->GetPlayLength();
	const float PreviousTime = InternalTimeAccumulator;

	TArray<FAnimPlaybackSegment> Segments;
	int32 LoopCrossings = 0;

	// 정지 중이거나 비반복 종료 상태면 시간은 멈추고 포즈만 유지한다.
	if (bPlaying && !bFinished)
	{
		bool bReachedEnd = false;
		FAnimationRuntime::AdvanceTime(
			InternalTimeAccumulator, Context.DeltaSeconds, PlayRate, Length, bLooping,
			LoopIndex, Segments, LoopCrossings, bReachedEnd);
		bFinished = bReachedEnd;
	}

	// 재생 진입(처음 재생/Restart) 지점은 첫 구간의 시작 시각을 포함한다.
	EAnimPlaybackChange Change = EAnimPlaybackChange::Advance;
	if (bPendingEntry && !Segments.IsEmpty())
	{
		Segments[0].bIncludeStart = true;
		bPendingEntry = false;
		Change = EAnimPlaybackChange::Restart;
	}
	else if (bPendingSeekRecord)
	{
		Change = EAnimPlaybackChange::Seek;
	}
	bPendingSeekRecord = false;

	FAnimPlaybackRecord Record;
	Record.UpdateId = Context.UpdateId;
	Record.PlaybackId = PlaybackId;
	Record.Sequence = Sequence;
	Record.Change = Change;
	Record.PreviousTime = PreviousTime;
	Record.CurrentTime = InternalTimeAccumulator;
	Record.Weight = Context.FinalBlendWeight;
	Record.LoopCrossings = LoopCrossings;
	Record.bGenerateNotifies = Context.bGenerateNotifies;
	Record.Segments = Segments;
	Instance->RecordPlayback(Record);

	// Root Motion은 Update에서 한 번만 추출한다. Evaluate는 Root Lock만 적용한다.
	if (Context.bExtractRootMotion && !Segments.IsEmpty())
	{
		Instance->AccumulateRootMotion(
			FAnimationRuntime::ExtractRootMotion(*Sequence, Segments, Instance->GetSkeletalMesh()), Context.FinalBlendWeight);
	}
}

void FAnimNode_SequencePlayer::Evaluate(FPoseContext& Output)
{
	if (!Sequence)
	{
		Output.ResetToRefPose();
		return;
	}

	FAnimExtractContext ExtractContext;
	ExtractContext.CurrentTime = InternalTimeAccumulator;
	ExtractContext.bExtractRootMotion = bExtractRootMotionThisUpdate;
	ExtractContext.TargetMesh = Output.AnimInstance ? Output.AnimInstance->GetSkeletalMesh() : nullptr;

	// 실패해도 Sequence가 바인드 포즈(또는 Skeleton 없음이면 빈 포즈)를 채워 준다.
	if (!Sequence->GetAnimationPose(Output.Pose, ExtractContext) && !Output.Pose.Skeleton)
	{
		Output.ResetToRefPose();
	}
}

float FAnimNode_SequencePlayer::GetCurrentAssetTime() const
{
	return InternalTimeAccumulator;
}

float FAnimNode_SequencePlayer::GetCurrentAssetLength() const
{
	return Sequence ? Sequence->GetPlayLength() : 0.0f;
}

bool FAnimNode_SequencePlayer::HasFinished() const
{
	return bFinished;
}

void FAnimNode_SequencePlayer::SetPosition(float Time)
{
	const float Length = GetCurrentAssetLength();
	InternalTimeAccumulator = FMath::Clamp(Time, 0.0f, Length);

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
