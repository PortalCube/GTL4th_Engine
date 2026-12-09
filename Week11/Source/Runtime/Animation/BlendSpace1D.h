#pragma once

#include "Animation/BlendSpace.h"

#include "BlendSpace1D.generated.h"

UCLASS()
class UBlendSpace1D : public UBlendSpace
{
	GENERATED_BODY()

public:
	bool AddSample(UAnimSequence* Animation, const FVector& Value, FString& OutError);
	bool SetSamples(USkeleton* Skeleton, TArray<FBlendSample> Samples, FString& OutError);
	bool Validate(FString& OutError) const;
};
