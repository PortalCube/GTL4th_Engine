#pragma once

#include "Math/EngineMath.h"
#include "Math/Rotator.h"

// TODO: [Refactor] FTransform과 FAnimBoneTransform을 통합시키기
// 언리얼은 FTransform의 Rotation으로 쿼터니언을 쓰고, Getter와 Setter로 FRotator를 전달하는 방식임

struct FTransform
{
	FTransform() = default;
	FTransform(FVector InL, FVector InS, FRotator InR);
	FTransform(const FRotator& InR, const FVector& InL, const FVector& InS = FVector::OneVector)
		: Location(InL), Rotation(InR), Scale(InS) {}

	static FTransform Identity;

    FMatrix GetLocalMatrix() const;

	FVector GetForward() const;
	FVector GetRight() const;
	FVector GetUp() const;
	FQuat GetOrientation() const;	

	FVector Location = FVector(0, 0, 0);
	FVector Scale = FVector(1, 1, 1);
	FRotator Rotation = FRotator(0, 0, 0);
};
