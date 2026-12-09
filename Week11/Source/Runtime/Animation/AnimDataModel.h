#pragma once

#include "UObject/Object.h"
#include "UObject/Class.h"
#include "Core/EngineString.h"
#include "Animation/AnimationTypes.h"

#include "AnimDataModel.generated.h"

class USkeleton;

struct FRawAnimSequenceTrack
{
	TArray<FVector> PosKeys;
	TArray<FQuat> RotKeys;
	TArray<FVector> ScaleKeys;
};

struct FBoneAnimationTrack
{
	FString Name;
	int32 BoneIndex = -1;
	FRawAnimSequenceTrack InternalTrack;
};

struct FAnimSequenceData
{
	float PlayLength = 0.0f;
	FFrameRate FrameRate{ 30, 1 };
	TArray<float> SampleTimes;
	TArray<FBoneAnimationTrack> BoneAnimationTracks;
};

// Sequence가 소유하는 내부 데이터입니다. SetData는 전체 검증 실패 시 기존 데이터를 보존합니다.
UCLASS()
class UAnimDataModel : public UObject
{
	GENERATED_BODY()

private:
	float PlayLength = 0.0f;
	FFrameRate FrameRate{ 30, 1 };
	TArray<float> SampleTimes;
	TArray<FBoneAnimationTrack> BoneAnimationTracks;

public:
	~UAnimDataModel() override;

	float GetPlayLength() const;
	FFrameRate GetFrameRate() const;
	int32 GetNumberOfFrames() const; // 시간 구간 수 = Max(NumberOfKeys - 1, 0)
	int32 GetNumberOfKeys() const;   // SampleTimes.Num()

	const TArray<float>& GetSampleTimes() const;
	const TArray<FBoneAnimationTrack>& GetBoneAnimationTracks() const;
	bool SetData(const FAnimSequenceData& Data, const USkeleton& Skeleton, FString& OutError);
};
