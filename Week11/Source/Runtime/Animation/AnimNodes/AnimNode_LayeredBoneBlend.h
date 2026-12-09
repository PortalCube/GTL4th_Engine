#pragma once

#include "Animation/AnimNodeBase.h"
#include "Core/EngineString.h"

class USkeleton;

// 본 단위 레이어 블렌드 (언리얼 FAnimNode_LayeredBoneBlend의 축소판: 블렌드 포즈 1개, 분기 본 1개).
// BranchBoneName 본과 그 자식들만 BlendPose로 덮어쓰고, 나머지 본은 BasePose를 그대로 쓴다.
// 예) Base = 이동 상태머신, Blend = 펀치, Branch = "spine_01" → 하체는 걷고 상체만 펀치.
//
// 본별 가중치 = BoneWeight(분기 본에서의 깊이, BlendDepth) × Alpha
// - BlendDepth 0 : 분기 본부터 바로 100%
// - BlendDepth N : 분기 본 1/N, 한 단계 아래 2/N … N단계 아래부터 100% (허리를 부드럽게 꺾을 때)
//
// 회전 블렌드 공간 (언리얼 bMeshSpaceRotationBlend)
// - false: 부모 기준 로컬 회전을 섞는다. 상체는 Base의 골반 기울기를 그대로 물려받는다
//          (예: 몸을 숙이고 뛰는 달리기 위에 서서 치는 펀치를 얹으면 상체가 같이 숙여져 바닥을 친다)
// - true : 메시(컴포넌트) 기준 회전을 섞고 로컬로 되돌린다. Base의 골반이 어떻게 기울어도
//          Blend 포즈가 메시 기준으로 보던 방향을 유지한다 (상체 공격·조준 레이어에 쓴다)
// 위치·스케일은 어느 쪽이든 로컬 공간에서 섞는다.
struct FAnimNode_LayeredBoneBlend : public FAnimNode_Base
{
	FPoseLink BasePose;
	FPoseLink BlendPose;
	float Alpha = 1.0f; // 레이어 전체 세기 [0, 1]. 0이면 BlendPose는 Update·Evaluate하지 않는다
	bool bMeshSpaceRotationBlend = false;

	// 분기 본을 바꾸면 다음 Update/Evaluate에서 가중치를 다시 계산한다.
	void SetBranchBone(const FString& InBoneName, int32 InBlendDepth = 0);
	const FString& GetBranchBoneName() const { return BranchBoneName; }

	void Initialize(UAnimInstance& Instance) override;
	void Reset() override;
	void Update(const FAnimationUpdateContext& Context) override;
	void Evaluate(FPoseContext& Output) override;

private:
	// Skeleton의 본 구조에서 본별 가중치를 만든다. 같은 구조면 다시 만들지 않는다.
	void RebuildBoneWeights(const USkeleton* Skeleton);
	// 메시 기준 회전 블렌드. Output은 Base 포즈가 들어 있고, 가중치가 있는 본만 바꾼다
	void BlendInMeshSpace(FLocalPose& Output, const TArray<FAnimBoneTransform>& BlendTransforms) const;

	FString BranchBoneName;
	int32 BlendDepth = 0;

	TArray<float> BoneWeights;          // 본 인덱스별 레이어 가중치 (Alpha 곱하기 전)
	float RootBoneWeight = 0.0f;        // 루트 본(부모 없는 본)의 가중치. 0이면 Blend 쪽 Root Motion을 뽑지 않는다
	TArray<int32> ParentIndices;        // 본 인덱스별 부모 (메시 기준 회전 계산용)
	TArray<int32> ParentFirstOrder;     // 부모가 항상 자식보다 먼저 오는 본 순서
	bool bWeightsDirty = true;
	float InternalAlpha = 0.0f;         // Update에서 확정한 값. Evaluate는 이 값만 사용
};
