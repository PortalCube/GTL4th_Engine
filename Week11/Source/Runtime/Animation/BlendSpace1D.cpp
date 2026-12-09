#include "EnginePCH.h"
#include "BlendSpace1D.h"
#include "Animation/AnimSequence.h"
#include <algorithm>
#include <cmath>

namespace
{
	bool ValidateSample(const USkeleton* Skeleton, const FBlendSample& Sample, FString& OutError)
	{
		if (!Skeleton || !Sample.Animation || Sample.Animation->GetSkeleton() != Skeleton)
		{
			OutError = "BlendSpace: each sample must use the BlendSpace Skeleton";
			return false;
		}

		const float Length = Sample.Animation->GetPlayLength();
		if (!std::isfinite(Sample.SampleValue.X) || !std::isfinite(Length) || Length <= 0.0f)
		{
			OutError = "BlendSpace: sample X must be finite and its sequence must have positive length";
			return false;
		}
		return true;
	}

	bool ValidateOrder(const TArray<FBlendSample>& Samples, FString& OutError)
	{
		for (int32 Index = 1; Index < Samples.Num(); ++Index)
		{
			if (Samples[Index - 1].SampleValue.X >= Samples[Index].SampleValue.X)
			{
				OutError = "BlendSpace: sample X values must be strictly increasing";
				return false;
			}
		}
		return true;
	}
}

bool UBlendSpace1D::AddSample(UAnimSequence* Animation, const FVector& Value, FString& OutError)
{
	OutError.clear();
	const FBlendSample Sample{ Animation, FVector(Value.X, 0.0f, 0.0f) };
	if (!ValidateSample(GetSkeleton(), Sample, OutError)) return false;

	const auto Position = std::lower_bound(BlendSamples.begin(), BlendSamples.end(), Value.X,
		[](const FBlendSample& Existing, float X) { return Existing.SampleValue.X < X; });
	if (Position != BlendSamples.end() && Position->SampleValue.X == Value.X)
	{
		OutError = "BlendSpace: duplicate sample X";
		return false;
	}

	BlendSamples.Insert(Sample, static_cast<uint32>(Position - BlendSamples.begin()));
	return true;
}

bool UBlendSpace1D::SetSamples(USkeleton* Skeleton, TArray<FBlendSample> Samples, FString& OutError)
{
	OutError.clear();
	if (Samples.IsEmpty())
	{
		OutError = "BlendSpace: at least one sample is required";
		return false;
	}

	for (FBlendSample& Sample : Samples)
	{
		if (!ValidateSample(Skeleton, Sample, OutError)) return false;
		Sample.SampleValue = FVector(Sample.SampleValue.X, 0.0f, 0.0f);
	}

	// 유한한 X만 정렬하고 전체 검증이 끝난 뒤 자산을 교체합니다.
	std::sort(Samples.begin(), Samples.end(), [](const FBlendSample& A, const FBlendSample& B)
	{
		return A.SampleValue.X < B.SampleValue.X;
	});
	if (!ValidateOrder(Samples, OutError) || !SetSkeleton(Skeleton, OutError)) return false;

	BlendSamples = std::move(Samples);
	return true;
}

bool UBlendSpace1D::Validate(FString& OutError) const
{
	OutError.clear();
	if (BlendSamples.IsEmpty())
	{
		OutError = "BlendSpace: at least one sample is required";
		return false;
	}
	for (const FBlendSample& Sample : BlendSamples)
	{
		if (!ValidateSample(GetSkeleton(), Sample, OutError)) return false;
	}
	return ValidateOrder(BlendSamples, OutError);
}
