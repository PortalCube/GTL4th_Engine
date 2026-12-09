#include "EnginePCH.h"
#include "Render/SkeletalMesh.h"
#include "AnimSequence.h"
#include "Animation/Skeleton.h"
#include <algorithm>
#include <cmath>

namespace
{
	struct FSampleInterval
	{
		int32 First = 0;
		int32 Second = 0;
		float Alpha = 0.0f;
	};

	bool FindSampleInterval(const UAnimDataModel* Model, float Time, FSampleInterval& OutInterval)
	{
		if (!Model || !std::isfinite(Time) || Model->GetNumberOfKeys() == 0)
		{
			return false;
		}

		const TArray<float>& Times = Model->GetSampleTimes();
		const float ClampedTime = FMath::Clamp(Time, 0.0f, Model->GetPlayLength());
		const float* Begin = Times.GetData();
		const float* Upper = std::upper_bound(Begin, Begin + Times.Num(), ClampedTime);

		// 마지막 키와 길이 0은 같은 키를 참조하여 0으로 나누지 않습니다.
		OutInterval.First = static_cast<int32>(Upper - Begin) - 1;
		OutInterval.Second = std::min(OutInterval.First + 1, Times.Num() - 1);
		if (OutInterval.First != OutInterval.Second)
		{
			OutInterval.Alpha = (ClampedTime - Times[OutInterval.First]) /
				(Times[OutInterval.Second] - Times[OutInterval.First]);
		}
		return true;
	}

	FVector Interpolate(const FVector& A, const FVector& B, float Alpha)
	{
		// 유한한 큰 값끼리 보간할 때 B - A가 넘치는 것을 방지합니다.
		return FVector(std::lerp(A.X, B.X, Alpha), std::lerp(A.Y, B.Y, Alpha), std::lerp(A.Z, B.Z, Alpha));
	}

	FQuat Interpolate(const FQuat& A, const FQuat& B, float Alpha)
	{
		return FMath::Slerp(A, B, Alpha);
	}

	template <typename T>
	T SampleKeys(const TArray<T>& Keys, const T& BindValue, const FSampleInterval& Interval)
	{
		if (Keys.IsEmpty())
		{
			return BindValue;
		}
		if (Keys.Num() == 1)
		{
			return Keys[0];
		}
		return Interpolate(Keys[Interval.First], Keys[Interval.Second], Interval.Alpha);
	}

	void SampleTrack(const FRawAnimSequenceTrack& Track, const FSampleInterval& Interval, FAnimBoneTransform& InOutPose)
	{
		InOutPose.Translation = SampleKeys(Track.PosKeys, InOutPose.Translation, Interval);
		InOutPose.Rotation = SampleKeys(Track.RotKeys, InOutPose.Rotation, Interval).Normalized();
		InOutPose.Scale3D = SampleKeys(Track.ScaleKeys, InOutPose.Scale3D, Interval);
	}
}

bool UAnimSequence::SetData(const FAnimSequenceData& Data, FString& OutError)
{
	return SetModelData(Data, OutError);
}

bool UAnimSequence::GetAnimationPose(FLocalPose& OutPose, const FAnimExtractContext& Context) const
{
	const USkeleton* Skeleton = GetSkeleton();
	if (!Skeleton)
	{
		OutPose = FLocalPose{};
		return false;
	}

	const USkeletalMesh* TargetMesh = Context.TargetMesh;
	if (TargetMesh)
	{
		const USkeleton* TargetSkeleton = TargetMesh->GetSkeleton();
		FString Error;
		if (!TargetSkeleton || TargetMesh->GetNumBones() != Skeleton->GetReferenceSkeleton().BoneInfo.Num() ||
			(TargetSkeleton != Skeleton && !Skeleton->IsCompatible(*TargetSkeleton, Error)))
		{
			OutPose = FLocalPose{};
			return false;
		}

		OutPose.ResetToRefPose(*TargetMesh);
	}
	else
	{
		OutPose.ResetToRefPose(*Skeleton);
	}

	FSampleInterval Interval;
	if (!FindSampleInterval(GetDataModel(), Context.CurrentTime, Interval))
	{
		return false;
	}

	// SetData가 검증한 읽기 전용 트랙을 Skeleton 인덱스에 직접 적용합니다.
	for (const FBoneAnimationTrack& Track : GetDataModel()->GetBoneAnimationTracks())
	{
		SampleTrack(Track.InternalTrack, Interval, OutPose.LocalTransforms[Track.BoneIndex]);
	}

	// 언리얼 ResetRootBoneForRootMotion과 같다: 루트 본 변환 전체를 고정 기준으로 바꾼다.
	// 빠진 루트의 움직임은 ExtractRootMotionFromRange가 같은 기준으로 이동량에 담는다.
	// 자산이 Root Motion을 허용하지 않으면 요청이 와도 고정하지 않는다 (루트가 포즈 안에서 움직인다).
	if (Context.bExtractRootMotion && bEnableRootMotion && !OutPose.LocalTransforms.IsEmpty())
	{
		GetRootLockTransform(OutPose.LocalTransforms[0], TargetMesh);
	}
	return true;
}

bool UAnimSequence::GetRootLockTransform(FAnimBoneTransform& OutRoot, const USkeletalMesh* TargetMesh) const
{
	OutRoot = FAnimBoneTransform{};
	const USkeleton* Skeleton = GetSkeleton();
	if (!Skeleton || Skeleton->GetReferenceSkeleton().BonePose.IsEmpty())
	{
		return false;
	}

	switch (RootMotionRootLock)
	{
	case ERootMotionRootLock::Zero:
		return true; // 항등 변환
	case ERootMotionRootLock::AnimFirstFrame:
		// 키가 없어 샘플링에 실패해도 SampleRootTransform이 바인드 루트를 채워 준다.
		SampleRootTransform(0.0f, OutRoot);
		return true;
	case ERootMotionRootLock::RefPose:
	default:
		if (TargetMesh && !TargetMesh->GetReferenceSkeleton().BonePose.IsEmpty())
		{
			OutRoot = TargetMesh->GetReferenceSkeleton().BonePose[0];
		}
		else
		{
			OutRoot = Skeleton->GetReferenceSkeleton().BonePose[0];
		}
		return true;
	}
}

bool UAnimSequence::SampleRootTransform(float Time, FAnimBoneTransform& OutRoot) const
{
	OutRoot = FAnimBoneTransform{};
	const USkeleton* Skeleton = GetSkeleton();
	if (!Skeleton)
	{
		return false;
	}

	OutRoot = Skeleton->GetReferenceSkeleton().BonePose[0];
	FSampleInterval Interval;
	if (!FindSampleInterval(GetDataModel(), Time, Interval))
	{
		return false;
	}

	for (const FBoneAnimationTrack& Track : GetDataModel()->GetBoneAnimationTracks())
	{
		if (Track.BoneIndex == 0)
		{
			SampleTrack(Track.InternalTrack, Interval, OutRoot);
			break;
		}
	}
	return true;
}
