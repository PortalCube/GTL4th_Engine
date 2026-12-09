#pragma once

#include "Animation/AnimInstance.h"
#include "Animation/AnimNodes/AnimNode_StateMachine.h"
#include "Animation/AnimNodes/AnimNode_SequencePlayer.h"
#include "Animation/AnimNodes/AnimNode_BlendSpacePlayer.h"
#include "Animation/AnimNodes/AnimNode_TwoWayBlend.h"
#include "Animation/AnimNodes/AnimNode_LayeredBoneBlend.h"

#include "PlayerAnimInstance.generated.h"

// 상체 펀치 종류. 연타하면 이동 컴포넌트가 Cross → Jab → Cross … 순서로 요청한다
enum class EPlayerPunch : uint8 { Cross, Jab };

// UPlayerMovementComponent가 매 프레임 넘겨주는 이동 상태
struct FPlayerAnimInput
{
	float GroundSpeed = 0.f;   // 수평 속도 (m/s). Locomotion BlendSpace의 X
	float CrouchBlend = 0.f;   // 수평 속도 / CrouchSpeed (0~1). Crouch BlendSpace의 X
	float VerticalSpeed = 0.f; // Z 속도 (m/s)
	bool bIsGrounded = true;
	bool bIsCrouched = false;
	bool bIsRolling = false;   // 이동 컴포넌트가 구르기를 끝내면(일어나는 구간에서 일찍 끝낼 수도 있다) false
};

// APlayerCharacter 전용 AnimInstance.
//
// 노드 트리 (아래에서 위로 포즈가 흐른다)
//   RootNode = UpperBodyBlend (LayeredBoneBlend, 분기 본 spine_01, Alpha = 펀치 레이어 세기)
//   ├─ Base : StateMachine — 전신 흐름
//   │         Locomotion(Idle/Walk/Sprint BlendSpace) / Crouch(Crouch Idle/Fwd BlendSpace) / Roll / JumpStart / JumpLoop / JumpLand / Hit
//   └─ Blend: PunchSwitch (TwoWayBlend, Alpha 0 = Cross, 1 = Jab)
//             ├─ A: PunchCrossPlayer
//             └─ B: PunchJabPlayer
// 상태머신은 동시에 하나만 일어나는 동작(서기/앉기/구르기/점프)을, 상체 레이어는 그 위에 겹치는 동작(펀치)을 맡는다.
//
// RootMotionFromEverything으로 동작한다. 루트모션은 bEnableRootMotion이 켜진 시퀀스(Roll_RM)에서만 나오고,
// 그 이동량을 실제로 적용할지는 이동 컴포넌트가 정한다 (구르는 동안만 적용).
// 상체 레이어는 루트 본을 포함하지 않으므로 펀치 클립의 루트모션은 쓰이지 않는다.
UCLASS()
class UPlayerAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	UPlayerAnimInstance();

	void SetPlayerInput(const FPlayerAnimInput& InInput) { Input = InInput; }
	const FPlayerAnimInput& GetPlayerInput() const { return Input; }

	// 다음 Update에서 Roll 상태로 들어간다 (요청 한 번 = 한 Update)
	void RequestRoll() { bRollPending = true; }

	// 구르기 한 번의 재생 시간 (초). 이동 컴포넌트가 입력 잠금 시간으로 쓴다.
	float GetRollDuration() const;

	// 다음 Update에서 Hit 상태로 들어간다 (어느 상태에서든. Hit 중에 또 맞으면 처음부터)
	// 받을지 말지(구르는 중·공중이면 무시)는 이동 컴포넌트가 정하고 여기에는 재생만 요청한다
	void RequestHit() { bHitPending = true; }
	// 피격 한 번의 재생 시간 (초). 이동 컴포넌트가 입력 잠금 시간으로 쓴다. 클립이 없으면 0
	float GetHitDuration() const;

	FName GetCurrentStateName() const { return StateMachine.GetCurrentStateName(); }

	// ---- 상체 펀치 레이어 ----
	// 콤보(몇 번째 펀치인지, 연타 예약)는 이동 컴포넌트가 관리하고, 여기에는 재생/끄기만 요청한다.
	// 요청은 다음 Update에서 적용된다 (상태는 Update 흐름 안에서만 바뀐다).
	// 해당 펀치를 처음부터 재생하고 레이어를 켠다. 다른 펀치를 재생 중이면 그 펀치에서 크로스페이드한다
	void PlayPunch(EPlayerPunch Punch);
	// 레이어를 BlendOutSeconds 동안 끈다
	void StopPunch(float BlendOutSeconds);
	// 펀치 한 번의 재생 시간 (초). 클립이 없으면 0
	float GetPunchDuration(EPlayerPunch Punch) const;

	void NativeInitializeAnimation() override;
	void NativeUpdateAnimation(float DeltaSeconds) override;

private:
	void UpdatePunchLayer(float DeltaSeconds);

	FPlayerAnimInput Input;
	bool bRollPending = false;
	bool bRollRequested = false;
	bool bHitPending = false;
	bool bHitRequested = false;

	// 펀치 요청 (다음 Update에서 적용)
	bool bPunchPlayPending = false;
	EPlayerPunch PendingPunch = EPlayerPunch::Cross;
	bool bPunchStopPending = false;
	float PendingPunchBlendOut = 0.f;

	// 레이어 세기와 Cross/Jab 전환 값. Update마다 목표값으로 다가간다
	float PunchLayerAlpha = 0.f;
	float PunchLayerTarget = 0.f;
	float PunchLayerBlendTime = 0.1f;
	float PunchSwitchAlpha = 0.f;
	float PunchSwitchTarget = 0.f;

	FAnimNode_LayeredBoneBlend UpperBodyBlend;
	FAnimNode_TwoWayBlend PunchSwitch;
	FAnimNode_SequencePlayer PunchCrossPlayer;
	FAnimNode_SequencePlayer PunchJabPlayer;

	FAnimNode_StateMachine StateMachine;
	FAnimNode_BlendSpacePlayer LocomotionPlayer;
	FAnimNode_BlendSpacePlayer CrouchPlayer;
	FAnimNode_SequencePlayer RollPlayer;
	FAnimNode_SequencePlayer JumpStartPlayer;
	FAnimNode_SequencePlayer JumpLoopPlayer;
	FAnimNode_SequencePlayer JumpLandPlayer;
	FAnimNode_SequencePlayer HitPlayer;
};
