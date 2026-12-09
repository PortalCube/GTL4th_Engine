#pragma once

#include "Containers/Array.h"
#include "Math/Transform.h"
#include "MovieScene/MovieSceneFrameTime.h"

class USkeleton;
class USkeletalMesh;

// 로컬 TRS는 Skeleton의 전체 본 순서와 일치하며, 행렬 누적은 Local * ParentComponent입니다.

// TODO: [Refactor] FTransform과 FAnimBoneTransform을 통합시키기
struct FAnimBoneTransform
{
	FVector Translation = FVector::ZeroVector;
	FQuat Rotation = FQuat::Identity();
	FVector Scale3D = FVector::OneVector;

	FMatrix ToMatrix() const;
	static FAnimBoneTransform FromTransform(const FTransform& Transform);

	bool operator==(const FAnimBoneTransform& Other) const;
	bool operator!=(const FAnimBoneTransform& Other) const;
};

struct FLocalPose
{
	const USkeleton* Skeleton = nullptr; // 비소유 참조
	TArray<FAnimBoneTransform> LocalTransforms;

	void ResetToRefPose(const USkeleton& InSkeleton);
	void ResetToRefPose(const USkeletalMesh& Mesh);
	bool IsValidFor(const USkeleton& InSkeleton) const;
};

// Root Motion 추출 시 포즈의 루트 본을 어디에 고정할지 정합니다 (언리얼 ERootMotionRootLock).
// 시퀀스 자산마다 고르며 .anim 파일에 uint8로 저장됩니다. 값을 바꾸면 기존 파일과 맞지 않습니다.
enum class ERootMotionRootLock : uint8
{
	RefPose = 0,        // Skeleton 바인드 포즈의 루트 (기본값)
	AnimFirstFrame = 1, // 이 시퀀스 0초의 루트
	Zero = 2,           // 항등 변환
};

struct FAnimExtractContext
{
	float CurrentTime = 0.0f;
	// AnimInstance(RootMotionMode) 쪽의 추출 요청입니다. 시퀀스의 bEnableRootMotion도 켜져 있을 때만
	// 루트 본 전체(이동·회전·스케일)를 시퀀스의 RootMotionRootLock 기준으로 고정합니다.
	bool bExtractRootMotion = false;
	const USkeletalMesh* TargetMesh = nullptr; // 메시 없이 평가할 때는 애니메이션 소스 포즈를 사용합니다.
};
