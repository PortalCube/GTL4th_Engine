#pragma once

#include "Animation/AnimInstance.h"
#include "Animation/AnimNodes/AnimNode_StateMachine.h"
#include "Animation/AnimNodes/AnimNode_SequencePlayer.h"
#include "Animation/AnimNodes/AnimNode_BlendSpacePlayer.h"

#include "CharacterAnimInstance.generated.h"

class UAnimSequence;
class UBlendSpace1D;

struct FCharacterAnimInput
{
	float Speed = 0.f;
	float VerticalSpeed = 0.f;
	bool bIsGrounded = true;
};

UCLASS()
class UCharacterAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:

	/* Character가 부르는 입력 */
	void SetCharacterInput(const FCharacterAnimInput& InInput) { Input = InInput; }
	const FCharacterAnimInput& GetCharacterInput() const { return Input; }
	void RequestAttack() { bAttackPending = true; }
	void RequestHit() { bHitPending = true; }

	/* Lua 상태 머신용: 조종 */
	void SetScriptDriven(bool bEnable);                       // true = Lua가 판단, C++ 출구 검사 끔
	bool IsScriptDriven() const { return StateMachine.bExternalControl; }
	bool RequestState(FName StateName, float BlendSeconds, bool bRestartIfSame = false);

	/* Lua 상태 머신용: 조회 (C++ 조건이 보는 값과 같은 값) */
	FName GetCurrentStateName() const { return StateMachine.GetCurrentStateName(); }
	bool  IsCurrentStateFinished() const { return StateMachine.IsCurrentStateFinished(); }
	bool  IsAttackRequested() const { return bAttackRequested; }
	bool  IsHitRequested() const { return bHitRequested; }

	/* 자산지정? */
	void SetLocomotionBlendSpace(UBlendSpace1D* InBlendSpace) { LocomotionPlayer.SetBlendSpace(InBlendSpace); };
	void SetAttackSequence(UAnimSequence* InSequence) { AttackPlayer.SetSequence(InSequence); };
	void SetHitSequence(UAnimSequence* InSequence) { HitPlayer.SetSequence(InSequence); };

	void NativeInitializeAnimation() override;
	void NativeUpdateAnimation(float DeltaSeconds) override;

private:
	FCharacterAnimInput Input;

	bool bAttackPending = false;
	bool bHitPending = false;
	bool bAttackRequested = false;
	bool bHitRequested = false;
	
	FName PendingStateName;
	float PendingStateBlend = 0.f;
	bool  bPendingStateRestart = false;
	
	FAnimNode_StateMachine StateMachine;
	FAnimNode_BlendSpacePlayer LocomotionPlayer;
	FAnimNode_SequencePlayer AttackPlayer;
	FAnimNode_SequencePlayer HitPlayer;
};