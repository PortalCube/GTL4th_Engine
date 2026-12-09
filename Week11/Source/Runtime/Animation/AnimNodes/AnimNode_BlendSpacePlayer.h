#pragma once

#include "Animation/AnimNodes/AnimNode_AssetPlayerBase.h"

class UBlendSpace1D;
class UAnimSequence;

// B: BlendSpace1D 재생기 (Speed → Idle/Walk/Run).
// 공통 위상 P ∈ [0,1]을 유지한다. 유효 길이 L = Σ(Weight × Length), P += DeltaSeconds × PlayRate / L.
// 각 클립은 P × 자기 길이로 샘플링한다. X가 바뀌어도 P는 유지한다. 범위 밖 X는 끝 샘플로 Clamp.
// Notify는 최대 가중치 샘플만 생성한다(동률은 정렬된 앞 샘플).
struct FAnimNode_BlendSpacePlayer : public FAnimNode_AssetPlayerBase
{
	UBlendSpace1D* BlendSpace = nullptr; // 비소유
	float X = 0.0f;

	void SetBlendSpace(UBlendSpace1D* InBlendSpace);

	void Reset() override;
	void Update(const FAnimationUpdateContext& Context) override;
	void Evaluate(FPoseContext& Output) override;

	float GetCurrentAssetTime() const override;   // P × L
	float GetCurrentAssetLength() const override; // 현재 L
	bool HasFinished() const override;
	void SetPosition(float Time) override;

private:
	struct FBlendSampleWeight
	{
		int32 SampleIndex = -1;
		float Weight = 0.0f;
	};

	// X를 기준으로 인접한 두 샘플과 가중치를 구한다. 샘플 하나면 가중치 1.
	void CalculateSampleWeights(float InX, TArray<FBlendSampleWeight>& OutWeights) const;
	int32 FindDominantSample(const TArray<FBlendSampleWeight>& Weights) const;

	// 현재 가중치 기준 유효 길이 L = Σ(Weight × Length)
	float CalculateEffectiveLength(const TArray<FBlendSampleWeight>& Weights) const;

	float NormalizedTime = 0.0f; // 공통 위상 P
	TArray<FBlendSampleWeight> CachedWeights; // Update에서 확정, Evaluate는 재사용
	int32 DominantSampleIndex = -1; // Notify 대표 샘플
	bool bExtractRootMotionThisUpdate = false; // Evaluate에서 Root Lock 적용 여부
};
