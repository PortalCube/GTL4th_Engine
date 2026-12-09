#include "EnginePCH.h"
#include "AnimationAsset.h"
#include "Animation/Skeleton.h"

USkeleton* UAnimationAsset::GetSkeleton() const
{
	return Skeleton;
}

bool UAnimationAsset::SetSkeleton(USkeleton* InSkeleton, FString& OutError)
{
	OutError.clear();
	if (!InSkeleton)
	{
		OutError = "Skeleton is null";
		return false;
	}

	if (!InSkeleton->GetReferenceSkeleton().Validate(OutError))
	{
		return false;
	}

	if (Skeleton && !InSkeleton->HasSameReferencePose(Skeleton->GetReferenceSkeleton(), OutError))
	{
		return false;
	}

	Skeleton = InSkeleton;
	return true;
}
