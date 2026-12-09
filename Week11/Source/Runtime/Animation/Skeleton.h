#pragma once

#include "Asset/RenderAsset.h"
#include "Core/EngineString.h"
#include "Animation/AnimationTypes.h"

#include "Skeleton.generated.h"

class USkeletalMesh;
struct FBoneInfo;

struct FMeshBoneInfo
{
	FString Name; // 기존 FBoneInfo와 동일하게 대소문자를 구분합니다.
	int32 ParentIndex = -1;
};


// 본 계층과 로컬 레퍼런스 포즈를 담는 구조체
struct FReferenceSkeleton
{
	TArray<FMeshBoneInfo> BoneInfo;
	TArray<FAnimBoneTransform> BonePose;

	// BonePose로 만든 행렬
	TArray<FMatrix> LocalBind; // 부모 본 기준
	TArray<FMatrix> ComponentBind; // 컴포넌트 공간으로 계층 누적
	TArray<FMatrix> InverseBind; // ComponentBind의 역행렬

	FReferenceSkeleton() = default;
	explicit FReferenceSkeleton(const TArray<FBoneInfo>& Bones);

	// 각 Bind 행렬을 다시 생성합니다.
	bool RebuildBindMatrices(FString& OutError);

	// 주어진 Name과 일치하는 Bone을 찾아서 Index를 반환합니다. 없으면 -1을 반환합니다.
	int32 FindBoneIndex(const FString& Name) const;

	// 이 뼈대 구조가 올바른지 검사합니다. 문제가 있다면 OutError에 오류 내용을 담아 반환합니다.
	bool Validate(FString& OutError) const;
};


// 공유 본 계층과 애니메이션 소스의 레퍼런스 포즈를 관리하는 애셋.

UCLASS()
class USkeleton : public URenderAsset
{
	GENERATED_BODY();

private: 
	// 실제로 뼈대 정보가 담기게 될 구조체
	friend class FAnimationAssetIO;
	FReferenceSkeleton ReferenceSkeleton;

public:
	const FReferenceSkeleton& GetReferenceSkeleton() const;
	bool Build(const TArray<FBoneInfo>& Bones, FString& OutError);
	bool Build(const USkeletalMesh& Mesh, FString& OutError);
	// 메시 연결과 애니메이션 재생에서는 본 구조만 비교합니다.
	bool IsCompatible(const USkeletalMesh& Mesh, FString& OutError) const;
	bool IsCompatible(const USkeleton& Skeleton, FString& OutError) const;
	bool HasSameBoneStructure(const FReferenceSkeleton& Skeleton, FString& OutError) const;

	// 애니메이션 소스를 검증할 때는 본 구조와 로컬 레퍼런스 포즈를 비교합니다.
	bool HasSameReferencePose(const FReferenceSkeleton& Skeleton, FString& OutError) const;
};
