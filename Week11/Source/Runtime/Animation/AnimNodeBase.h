#pragma once

#include "Animation/AnimationTypes.h"

class UAnimInstance;

// B: 노드 그래프 공통 구조다. 게임 스레드 전용이며 AnyThread라는 이름은 붙이지 않는다.
// Update는 시간·가중치·재생 기록, Evaluate는 포즈만 계산한다. Evaluate는 다음 Update 전까지 여러 번 호출돼도 안전해야 한다.

struct FAnimationUpdateContext
{
	UAnimInstance* AnimInstance = nullptr;
	float DeltaSeconds = 0.0f;
	float FinalBlendWeight = 1.0f; // 루트까지 누적된 가중치. Notify/Root Motion 가중치에 사용
	uint64 UpdateId = 0; // AnimInstance의 Update 횟수. 재생 기록(Record)이 어느 Update에서 나왔는지 구분한다
	bool bGenerateNotifies = true;  // 전환 출발 포즈 등에서는 false
	bool bExtractRootMotion = false;

	// 하위 노드로 내려갈 때 가중치만 바꾼 사본을 만든다.
	FAnimationUpdateContext FractionalWeight(float Weight) const;
	FAnimationUpdateContext WithoutNotifies() const;
};

struct FPoseContext
{
	UAnimInstance* AnimInstance = nullptr;
	FLocalPose Pose;

	explicit FPoseContext(UAnimInstance* InAnimInstance);

	// 대상 메시의 바인드 포즈로 초기화한다. 메시가 없으면 빈 포즈다.
	void ResetToRefPose();
};

struct FAnimNode_Base
{
	virtual ~FAnimNode_Base() = default;

	// NativeInitializeAnimation에서 노드 연결 후 RootNode부터 한 번 호출된다.
	virtual void Initialize(UAnimInstance& Instance);

	// 상태 진입·재시작 시 재생 상태를 초기화한다. 하위 링크도 Reset한다.
	virtual void Reset();

	virtual void Update(const FAnimationUpdateContext& Context) = 0;
	virtual void Evaluate(FPoseContext& Output) = 0;
};

// AnimInstance 소유 노드에 대한 비소유 링크다.
struct FPoseLink
{
	FAnimNode_Base* LinkedNode = nullptr;

	void SetLinkNode(FAnimNode_Base* InNode) { LinkedNode = InNode; }
	bool IsLinked() const { return LinkedNode != nullptr; }

	void Initialize(UAnimInstance& Instance);
	void Reset();
	void Update(const FAnimationUpdateContext& Context);
	void Evaluate(FPoseContext& Output); // 미연결 시 바인드 포즈
};
