#include "EnginePCH.h"
#include "Skeleton.h"
#include "Containers/Set.h"
#include "Math/MathUtility.h"
#include "Render/SkeletalMesh.h"
#include <cmath>

constexpr float BindTranslationTolerance = 1.e-4f; // cm 단위의 축별 위치 오차
constexpr float BindScaleTolerance = 1.e-5f;
constexpr double BindRotationDotTolerance = 1.e-6; // 정규화된 회전의 1 - abs(dot) 오차

FReferenceSkeleton::FReferenceSkeleton(const TArray<FBoneInfo>& Bones)
{
	for (const FBoneInfo& Bone : Bones)
	{
		BoneInfo.Add({ Bone.Name, Bone.ParentIndex });
		BonePose.Add(FAnimBoneTransform::FromTransform(Bone.LocalBindPose));
	}
}

bool FReferenceSkeleton::RebuildBindMatrices(FString& OutError)
{
	LocalBind.Empty();
	ComponentBind.Empty();
	InverseBind.Empty();

	if (!Validate(OutError))
	{
		return false;
	}

	const int32 NumBones = BoneInfo.Num();
	LocalBind.SetNum(NumBones);
	ComponentBind.SetNum(NumBones);
	InverseBind.SetNum(NumBones);

	for (int32 i = 0; i < NumBones; ++i)
	{
		LocalBind[i] = BonePose[i].ToMatrix();

		const int32 Parent = BoneInfo[i].ParentIndex;

		if (Parent < 0)
		{
			ComponentBind[i] = LocalBind[i];
		}
		else
		{
			ComponentBind[i] = LocalBind[i] * ComponentBind[Parent];
		}

		InverseBind[i] = ComponentBind[i].Inverse();

		// 생성된 행렬이 정상적인지 검사
		for (int32 Row = 0; Row < 4; ++Row)
		{
			for (int32 Col = 0; Col < 4; ++Col)
			{
				const bool ComponentIsFinite = std::isfinite(ComponentBind[i].M[Row][Col]);
				const bool InverseIsFinite = std::isfinite(InverseBind[i].M[Row][Col]);

				if (ComponentIsFinite && InverseIsFinite)
				{
					continue;
				}

				OutError = "Skeleton: non-finite bind matrix for " + BoneInfo[i].Name;

				LocalBind.Empty();
				ComponentBind.Empty();
				InverseBind.Empty();
				return false;
			}
		}
	}

	return true;
}

int32 FReferenceSkeleton::FindBoneIndex(const FString& Name) const
{
	for (int32 i = 0; i < BoneInfo.Num(); ++i)
	{
		if (BoneInfo[i].Name == Name)
		{
			return i;
		}
	}

	return -1;
}

bool FReferenceSkeleton::Validate(FString& OutError) const
{
	// Bone이 하나라도 있는지 체크
	if (BoneInfo.Num() == 0)
	{
		OutError = "Skeleton에는 하나 이상의 Bone이 필요합니다.";
		return false;
	}

	// BoneInfo와 RefBonePose의 길이가 동일한지 체크
	if (BoneInfo.Num() != BonePose.Num())
	{
		OutError = std::format("BoneInfo와 RefBonePose의 길이가 일치하지 않습니다. BoneInfo: {}, RefBonePose: {}", BoneInfo.Num(), BonePose.Num());
		return false;
	}

	TSet<FString> NameSet;
	
	for (int32 i = 0; i < BoneInfo.Num(); ++i)
	{
		const auto& Bone = BoneInfo[i];

		// 비어 있는 이름 체크
		if (Bone.Name.empty())
		{
			OutError = std::format("Bone 이름이 비어 있습니다. Index: {}", i);
			return false;
		}

		// 이름 중복 체크
		if (NameSet.Contains(Bone.Name))
		{
			OutError = std::format("중복된 Bone 이름이 존재합니다: {}", Bone.Name);
			return false;
		}

		NameSet.Add(Bone.Name);

		// 부모 인덱스가 유효한지 체크
		if (i == 0)
		{
			// 루트는 부모가 없어야 함
			if (Bone.ParentIndex != -1)
			{
				OutError = std::format("Bone '{}'의 부모 인덱스가 유효하지 않습니다: {}", Bone.Name, Bone.ParentIndex);
				return false;
			}
		}
		else if (i > 0)
		{
			// 그 외에는 부모가 범위내에 존재해야함
			if (Bone.ParentIndex < 0 || Bone.ParentIndex >= i)
			{
				OutError = std::format("Bone '{}'의 부모 인덱스가 유효하지 않습니다: {}", Bone.Name, Bone.ParentIndex);
				return false;
			}
		}

		// Inf, NaN 체크
		const FAnimBoneTransform& Pose = BonePose[i];
		const FQuat& Rotation = Pose.Rotation;
		if (!FVector::IsFinite(Pose.Translation) ||
			!FVector::IsFinite(Pose.Scale3D) ||
			!FQuat::IsFinite(Rotation)
		)
		{
			OutError = std::format("Bone '{}'의 바인드 포즈에 NaN/Inf가 있습니다.", Bone.Name);
			return false;
		}

		// 쿼터니언 정규화 체크
		if (std::abs(FQuat::Dot(Rotation, Rotation) - 1.0) > KINDA_SMALL_NUMBER)
		{
			OutError = std::format("Bone '{}'의 Quaternion이 정규화되어 있지 않습니다.", Bone.Name);
			return false;
		}

		// Scale3D가 0에 가까운 축이 있는지 체크
		if (std::abs(Pose.Scale3D.X) <= SMALL_NUMBER ||
			std::abs(Pose.Scale3D.Y) <= SMALL_NUMBER ||
			std::abs(Pose.Scale3D.Z) <= SMALL_NUMBER
		)
		{
			OutError = std::format("Bone '{}'의 스케일에 0에 가까운 축이 있습니다.", Bone.Name);
			return false;
		}
	}

	// 통과!
	return true;
}

const FReferenceSkeleton& USkeleton::GetReferenceSkeleton() const
{
	return ReferenceSkeleton;
}

bool USkeleton::Build(const TArray<FBoneInfo>& Bones, FString& OutError)
{
	FReferenceSkeleton NewReferenceSkeleton(Bones);

	if (!NewReferenceSkeleton.RebuildBindMatrices(OutError))
	{
		return false;
	}

	ReferenceSkeleton = std::move(NewReferenceSkeleton);
	return true;
}

bool USkeleton::Build(const USkeletalMesh& Mesh, FString& OutError)
{
	FReferenceSkeleton NewReferenceSkeleton = Mesh.GetReferenceSkeleton();
	if (!NewReferenceSkeleton.RebuildBindMatrices(OutError))
	{
		return false;
	}

	ReferenceSkeleton = std::move(NewReferenceSkeleton);
	return true;
}

bool USkeleton::IsCompatible(const USkeletalMesh& Mesh, FString& OutError) const
{
	return HasSameBoneStructure(Mesh.GetReferenceSkeleton(), OutError);
}

bool USkeleton::IsCompatible(const USkeleton& Skeleton, FString& OutError) const
{
	return HasSameBoneStructure(Skeleton.GetReferenceSkeleton(), OutError);
}

bool USkeleton::HasSameBoneStructure(const FReferenceSkeleton& Skeleton, FString& OutError) const
{
	if (!ReferenceSkeleton.Validate(OutError) || !Skeleton.Validate(OutError))
	{
		return false;
	}

	const auto& ThisBoneInfos = ReferenceSkeleton.BoneInfo;
	const auto& BoneInfos = Skeleton.BoneInfo;

	// 두 스켈레톤의 Bone 수가 동일한지 체크
	if (ThisBoneInfos.Num() != BoneInfos.Num())
	{
		OutError = std::format("Skeleton의 Bone 수가 일치하지 않습니다. This: {}, Other: {}",
			ThisBoneInfos.Num(), BoneInfos.Num());
		return false;
	}

	for (int32 i = 0; i < ThisBoneInfos.Num(); ++i)
	{
		const auto& ThisBone = ThisBoneInfos[i];
		const auto& OtherBone = BoneInfos[i];

		// Bone 이름이 일치하는지 확인
		if (ThisBone.Name != OtherBone.Name)
		{
			OutError = std::format("Skeleton의 Bone 이름이 일치하지 않습니다. Index: {}, This: {}, Other: {}",
				i, ThisBone.Name, OtherBone.Name);
			return false;
		}

		// 부모 인덱스가 일치하는지 확인
		if (ThisBone.ParentIndex != OtherBone.ParentIndex)
		{
			OutError = std::format("Skeleton의 Bone 부모 인덱스가 일치하지 않습니다. Bone: {}, This: {}, Other: {}",
				ThisBone.Name, ThisBone.ParentIndex, OtherBone.ParentIndex);
			return false;
		}
	}

	return true;
}

bool USkeleton::HasSameReferencePose(const FReferenceSkeleton& Skeleton, FString& OutError) const
{
	if (!HasSameBoneStructure(Skeleton, OutError))
	{
		return false;
	}

	for (int32 i = 0; i < ReferenceSkeleton.BoneInfo.Num(); ++i)
	{
		const auto& ThisPose = ReferenceSkeleton.BonePose[i];
		const auto& OtherPose = Skeleton.BonePose[i];

		const double MixedDot = FQuat::Dot(ThisPose.Rotation, OtherPose.Rotation);
		const double ThisDot = FQuat::Dot(ThisPose.Rotation, ThisPose.Rotation);
		const double OtherDot = FQuat::Dot(OtherPose.Rotation, OtherPose.Rotation);

		// q와 -q는 같은 회전이며, 정규화 오차를 제거한 내적으로 비교합니다.
		const double Dot = std::abs(MixedDot) / std::sqrt(ThisDot * OtherDot);

		bool bTranslationEqual = FVector::IsNearlyEqual(ThisPose.Translation, OtherPose.Translation, BindTranslationTolerance);
		bool bRotationEqual = std::abs(1.0 - Dot) <= BindRotationDotTolerance;
		bool bScaleEqual = FVector::IsNearlyEqual(ThisPose.Scale3D, OtherPose.Scale3D, BindScaleTolerance);


		// 두 TRS가 일치하는지 체크
		if (!bTranslationEqual ||
			!bRotationEqual ||
			!bScaleEqual
		)
		{
			OutError = std::format("Bone '{}'의 로컬 바인드 포즈가 일치하지 않습니다.", ReferenceSkeleton.BoneInfo[i].Name);
			return false;
		}
	}

	return true;
}
