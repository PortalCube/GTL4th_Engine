#include "EnginePCH.h"
#include "Render/SkeletalMesh.h"
#include "AnimationTypes.h"
#include "Animation/Skeleton.h"

FMatrix FAnimBoneTransform::ToMatrix() const
{
	return FMatrix::MakeTRS(Translation, Rotation, Scale3D);
}

FAnimBoneTransform FAnimBoneTransform::FromTransform(const FTransform& Transform)
{
	return
	{
		.Translation = Transform.Location,
		.Rotation = Transform.GetOrientation(),
		.Scale3D = Transform.Scale
	};
}

bool FAnimBoneTransform::operator==(const FAnimBoneTransform& Other) const
{
	return (
		Translation == Other.Translation &&
		Rotation == Other.Rotation &&
		Scale3D == Other.Scale3D
	);
}

bool FAnimBoneTransform::operator!=(const FAnimBoneTransform& Other) const
{
	return !(*this == Other);
}

void FLocalPose::ResetToRefPose(const USkeleton& InSkeleton)
{
	Skeleton = &InSkeleton;

	const auto& RefSkeleton = InSkeleton.GetReferenceSkeleton();
	LocalTransforms = RefSkeleton.BonePose;
}

void FLocalPose::ResetToRefPose(const USkeletalMesh& Mesh)
{
	Skeleton = Mesh.GetSkeleton();
	LocalTransforms = Mesh.GetReferenceSkeleton().BonePose;
}

bool FLocalPose::IsValidFor(const USkeleton& InSkeleton) const
{
	// 현재 Skeleton이 nullptr이면 false를 반환
	if (!Skeleton)
	{
		return false;
	}

	const auto& RefSkeleton = InSkeleton.GetReferenceSkeleton();
	if (LocalTransforms.Num() != RefSkeleton.BoneInfo.Num())
	{
		return false;
	}

	FString ErrorMessage;

	// 두 Skeleton이 호환되는지 반환
	return Skeleton->IsCompatible(InSkeleton, ErrorMessage);
}
