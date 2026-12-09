#pragma once

#include "Animation/AnimationAsset.h"
#include "Containers/Array.h"
#include "Math/Vector.h"

#include "BlendSpace.generated.h"

class UAnimSequence;

struct FBlendSample
{
	UAnimSequence* Animation = nullptr; // AssetManager가 공유 관리합니다.
	FVector SampleValue = FVector::ZeroVector; // 1D에서는 X만 사용합니다.
};

UCLASS()
class UBlendSpace : public UAnimationAsset
{
	GENERATED_BODY()

public:
	const TArray<FBlendSample>& GetBlendSamples() const { return BlendSamples; }

protected:
	TArray<FBlendSample> BlendSamples;
};
