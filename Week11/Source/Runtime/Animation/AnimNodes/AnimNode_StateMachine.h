#pragma once

#include "Core/NameTypes.h"
#include "Containers/Array.h"
#include <functional>
#include "Animation/AnimationTypes.h"
#include "Animation/AnimNodeBase.h"

// 참조·포인터로만 쓰므로 include 대신 전방 선언
class UAnimInstance;
struct FAnimNode_AssetPlayerBase;

using FTransitionCondition = std::function<bool(const UAnimInstance&)>;

// 상태의 조건
struct FStateTransition 
{
	FTransitionCondition Condition; //조건, 판정방법 함수
	bool bAutoFinish = false; 
	int32 TargetState = -1; // 목적지
	float BlendSeconds = 0.15f; // 섞는 시간
};

struct FAnimState // 상태 하나
{
	FName Name; // 상태 이름	
	FPoseLink Node; // 이 상태의 포즈를 가리키는 노드
	TArray<FStateTransition> Transitions; // 출구목록(우선순위순), 수많은 상태중에 내가 갈수있는곳은 정해져있다.
	FAnimNode_AssetPlayerBase* AssetPlayer = nullptr;
};

struct FAnimNode_StateMachine : public FAnimNode_Base
{

	TArray<FAnimState> States; // 상태 목록
	TArray<FStateTransition> AnyTransitions; // 어디서든 갈수있는 출구목록
	
	// 프레임마다 바뀌는 변수
	int32 CurrentState = -1; // 현재 상태 인덱스
	float ElapsedTime = 0.0f; // 현재 상태에서 경과시간
	
	// 섞기와 관련된 변수
	FLocalPose LastOutputPose; // 이전 상태의 포즈
	FLocalPose SnapshotPose; // 이전 상태의 포즈를 저장하는 스냅샷
	float BlendDuration = 0.0f; // 섞는 시간
	float BlendElapsedTime = 0.0f; // 섞기 시작후 경과시간
	bool IsBlend() const { return BlendElapsedTime < BlendDuration; } // 섞는중인지 확인
	
	//Lua Binding 관련
	bool bExternalControl = false; // 외부에서 상태를 강제로 바꾸는지 여부
	bool SetStateByName(FName StateName, float BlendSeconds, bool bRestartIfSame = false);
	FName GetCurrentStateName() const;
	bool IsCurrentStateFinished() const;



	/* FAnimNode_Base */
	void Initialize(UAnimInstance& Instance) override;
	void Reset() override;
	void Update(const FAnimationUpdateContext& Context) override;
	void Evaluate(FPoseContext& Output) override;

	/* 등록 */
	bool AddState(FName StateName, FAnimNode_Base& Node);
	bool AddTransition(FName From, FName To, FTransitionCondition Condition, float BlendSeconds);
	bool AddAutoTransition(FName From, FName To, float BlendSeconds);
	bool AddAnyTransition(FName To, FTransitionCondition Condition, float BlendSeconds);

	/* 실행 */
	//FName으로 등록된 State 검색
	int32 FindStateIndex(FName StateName) const;
	// State 등록
	void SetState(int32 StateIndex, float BlendSeconds);
	// 출구 State의 조건이 맞으면 return
	const FStateTransition* FindTransition(const UAnimInstance& Instance) const;
	// 지금이 다음State로 넘어갈 조건인지 확인
	bool IsTransitionTrue(const FStateTransition& T, const UAnimInstance& Instance) const;
	
};

