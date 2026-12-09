#pragma once

#include "Animation/AnimSequenceBase.h"

#include "AnimSequence.generated.h"

// 유효한 Skeleton에서 샘플링 실패 시 바인드 포즈, Skeleton이 없으면 빈 포즈와 false를 반환합니다.

UCLASS()
class UAnimSequence : public UAnimSequenceBase
{
	GENERATED_BODY()

public:
	bool SetData(const FAnimSequenceData& Data, FString& OutError);
	// 유한한 시각은 [0, PlayLength]로 제한하며, 시간 진행이나 루프 처리는 하지 않습니다.
	bool GetAnimationPose(FLocalPose& OutPose, const FAnimExtractContext& Context) const override;

	// 반복 처리 없이 원본 루트 트랙을 샘플링합니다.
	// Root Lock 적용 여부와 관계없이 원본 값을 반환합니다.
	bool SampleRootTransform(float Time, FAnimBoneTransform& OutRoot) const;

	// 이 시퀀스의 루트 움직임을 Root Motion으로 추출해도 되는지 (언리얼 UAnimSequence::bEnableRootMotion).
	// 자산마다 정하고 .anim에 저장됩니다. 기본값은 꺼짐입니다.
	// 실제 추출은 "자산이 허용" + "AnimInstance의 RootMotionMode가 추출하는 모드" 둘 다일 때만 일어납니다.
	// 꺼져 있으면 루트 본은 포즈 안에서 그대로 움직이고 이동량은 만들지 않습니다.
	bool IsRootMotionEnabled() const { return bEnableRootMotion; }
	void SetRootMotionEnabled(bool bEnabled) { bEnableRootMotion = bEnabled; }

	// Root Motion 추출 중 포즈의 루트 본을 고정할 기준. 자산마다 고르고 .anim에 저장됩니다.
	ERootMotionRootLock GetRootMotionRootLock() const { return RootMotionRootLock; }
	void SetRootMotionRootLock(ERootMotionRootLock InLock) { RootMotionRootLock = InLock; }

	// RootMotionRootLock이 가리키는 루트 변환. GetAnimationPose의 고정과 Root Motion 추출이 같은 값을 씁니다.
	// Skeleton이 없으면 항등 변환과 false를 반환합니다.
	// TargetMesh가 있으면 RefPose 기준을 메시의 레퍼런스 포즈 루트로 잡습니다 (포즈 평가의 바인드 포즈와 같음).
	bool GetRootLockTransform(FAnimBoneTransform& OutRoot, const USkeletalMesh* TargetMesh = nullptr) const;

private:
	bool bEnableRootMotion = false;
	ERootMotionRootLock RootMotionRootLock = ERootMotionRootLock::RefPose;
};
