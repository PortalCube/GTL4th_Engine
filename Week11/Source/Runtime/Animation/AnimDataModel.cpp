#include "EnginePCH.h"
#include "AnimDataModel.h"
#include "Animation/Skeleton.h"
#include "Animation/AnimSequenceBase.h"
#include "Containers/Set.h"
#include <cmath>

namespace
{
	bool IsValidKeyCount(int32 Count, int32 NumberOfKeys)
	{
		return Count == 0 || Count == 1 || Count == NumberOfKeys;
	}

	bool AreVectorKeysFinite(const TArray<FVector>& Keys)
	{
		for (const FVector& Key : Keys)
		{
			if (!FVector::IsFinite(Key))
			{
				return false;
			}
		}
		return true;
	}
}

UAnimDataModel::~UAnimDataModel()
{
	// 엔진 종료 시 전역 정리가 자식부터 삭제해도 소유자가 다시 삭제하지 않게 합니다.
	UObject* Owner = GetOuter();
	uint32 OwnerUUID = 0;
	if (Owner && TryGetLiveObjectUUID(Owner, nullptr, OwnerUUID) && Owner->IsA<UAnimSequenceBase>())
	{
		UAnimSequenceBase* Sequence = static_cast<UAnimSequenceBase*>(Owner);
		if (Sequence->DataModel == this)
		{
			Sequence->DataModel = nullptr;
		}
	}
}

float UAnimDataModel::GetPlayLength() const
{
	return PlayLength;
}

FFrameRate UAnimDataModel::GetFrameRate() const
{
	return FrameRate;
}

int32 UAnimDataModel::GetNumberOfFrames() const
{
	return GetNumberOfKeys() > 0 ? GetNumberOfKeys() - 1 : 0;
}

int32 UAnimDataModel::GetNumberOfKeys() const
{
	return SampleTimes.Num();
}

const TArray<float>& UAnimDataModel::GetSampleTimes() const
{
	return SampleTimes;
}

const TArray<FBoneAnimationTrack>& UAnimDataModel::GetBoneAnimationTracks() const
{
	return BoneAnimationTracks;
}

bool UAnimDataModel::SetData(const FAnimSequenceData& Data, const USkeleton& Skeleton, FString& OutError)
{
	OutError.clear();
	const FReferenceSkeleton& Reference = Skeleton.GetReferenceSkeleton();
	if (!Reference.Validate(OutError))
	{
		return false;
	}

	if (!std::isfinite(Data.PlayLength) || Data.PlayLength < 0.0f)
	{
		OutError = "Animation: PlayLength must be finite and non-negative";
		return false;
	}

	if (Data.FrameRate.Numerator <= 0 || Data.FrameRate.Denominator <= 0)
	{
		OutError = "Animation: FrameRate numerator and denominator must be positive";
		return false;
	}

	const int32 NumberOfKeys = Data.SampleTimes.Num();
	if (NumberOfKeys == 0)
	{
		OutError = "Animation: at least one sample time is required";
		return false;
	}

	// 끝 시각을 FPS로 추정하지 않으며, 길이 0도 시각 0의 키 하나를 가집니다.
	if (Data.SampleTimes[0] != 0.0f || Data.SampleTimes[NumberOfKeys - 1] != Data.PlayLength)
	{
		OutError = "Animation: sample times must start at zero and end at PlayLength";
		return false;
	}

	for (int32 Index = 0; Index < NumberOfKeys; ++Index)
	{
		const float Time = Data.SampleTimes[Index];
		if (!std::isfinite(Time) || Time < 0.0f || Time > Data.PlayLength ||
			(Index > 0 && Time <= Data.SampleTimes[Index - 1]))
		{
			OutError = std::format("Animation: invalid sample time at index {}", Index);
			return false;
		}
	}

	TSet<int32> BoneIndices;
	TSet<FString> BoneNames;
	for (const FBoneAnimationTrack& Track : Data.BoneAnimationTracks)
	{
		if (Track.BoneIndex < 0 || Track.BoneIndex >= Reference.BoneInfo.Num() ||
			Reference.BoneInfo[Track.BoneIndex].Name != Track.Name)
		{
			OutError = std::format("Animation: track '{}' does not match the Skeleton bone index", Track.Name);
			return false;
		}

		if (BoneIndices.Contains(Track.BoneIndex) || BoneNames.Contains(Track.Name))
		{
			OutError = std::format("Animation: duplicate bone track '{}'", Track.Name);
			return false;
		}
		BoneIndices.Add(Track.BoneIndex);
		BoneNames.Add(Track.Name);

		const FRawAnimSequenceTrack& Keys = Track.InternalTrack;
		if (!IsValidKeyCount(Keys.PosKeys.Num(), NumberOfKeys) ||
			!IsValidKeyCount(Keys.RotKeys.Num(), NumberOfKeys) ||
			!IsValidKeyCount(Keys.ScaleKeys.Num(), NumberOfKeys))
		{
			OutError = std::format("Animation: track '{}' key counts must be 0, 1, or NumberOfKeys", Track.Name);
			return false;
		}

		if (!AreVectorKeysFinite(Keys.PosKeys) || !AreVectorKeysFinite(Keys.ScaleKeys))
		{
			OutError = std::format("Animation: track '{}' contains non-finite vector keys", Track.Name);
			return false;
		}

		for (const FQuat& Rotation : Keys.RotKeys)
		{
			if (!FQuat::IsFinite(Rotation) ||
				std::abs(FQuat::Dot(Rotation, Rotation) - 1.0) > KINDA_SMALL_NUMBER)
			{
				OutError = std::format("Animation: track '{}' contains an invalid or non-normalized Quaternion", Track.Name);
				return false;
			}
		}
	}

	// 전체 검증 후에만 교체하여 실패 시 기존 데이터와 참조를 유지합니다.
	TArray<float> NewSampleTimes = Data.SampleTimes;
	TArray<FBoneAnimationTrack> NewBoneAnimationTracks = Data.BoneAnimationTracks;

	PlayLength = Data.PlayLength;
	FrameRate = Data.FrameRate;
	SampleTimes = std::move(NewSampleTimes);
	BoneAnimationTracks = std::move(NewBoneAnimationTracks);
	return true;
}
