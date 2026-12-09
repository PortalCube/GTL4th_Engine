#include "EnginePCH.h"
#include "CharacterAnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace1D.h"
#include "GameFramework/Character.h"

namespace
{
	// 상태등록
	const FName STATE_Locomotion("Locomotion");
	const FName STATE_Attack("Attack");
	const FName STATE_Hit("Hit");
}

void UCharacterAnimInstance::NativeInitializeAnimation()
{
	// 1. 한 번 재생하는 동작은 반복하지 않는다. 반복이면 HasFinished()가 영원히 false라 "클립 끝" 출구가 안 열린다
	LocomotionPlayer.bLooping = true;
	AttackPlayer.bLooping = false;
	HitPlayer.bLooping = false;

	// 2. 재료 받아 오기: 주인 Character가 들고 있는 자산을 내 칸에 꽂는다.
	//    인스턴스가 다시 태어날 때마다 실행되므로 클립이 빠지지 않는다. 주인이 없으면(Viewer 등) 빈 칸 그대로
	if (const ACharacter* Owner = Cast<ACharacter>(TryGetPawnOwner()))
	{
		LocomotionPlayer.SetBlendSpace(Owner->GetLocomotionBlendSpace());
		AttackPlayer.SetSequence(Owner->GetAttackClip());
		HitPlayer.SetSequence(Owner->GetHitClip());
	}

	// 3. 상태·출구 등록은 처음 한 번만. InitializeAnimation이 다시 불려도 출구가 두 번 쌓이지 않게
	if (StateMachine.States.Num() == 0)
	{
		StateMachine.AddState(STATE_Locomotion, LocomotionPlayer); // 맨 먼저 = 시작 상태
		StateMachine.AddState(STATE_Attack, AttackPlayer);
		StateMachine.AddState(STATE_Hit, HitPlayer);

		// 부르는 순서 = 우선순위. 실패하면 false (이름 오타, 빈 조건)
		// AnyTransition
		StateMachine.AddAnyTransition(STATE_Hit,
			[](const UAnimInstance& I) { return static_cast<const UCharacterAnimInstance&>(I).bHitRequested; }, 0.05f);

		StateMachine.AddTransition(STATE_Locomotion, STATE_Attack,
			[](const UAnimInstance& I) { return static_cast<const UCharacterAnimInstance&>(I).bAttackRequested; }, 0.15f);

		StateMachine.AddAutoTransition(STATE_Attack, STATE_Locomotion, 0.15f);
		StateMachine.AddAutoTransition(STATE_Hit, STATE_Locomotion, 0.15f);
	}

	// 4. 루트 연결. 이 함수가 끝나면 InitializeAnimation이 RootNode->Initialize()를 부르고,
	//    상태머신 Initialize가 모든 상태 노드에 넘긴다
	RootNode = &StateMachine;
}

void UCharacterAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	// 이번 프레임에 들어온 요청만 이번 Update에서 보이게 한다 (요청 한 번 = 한 프레임)
	bAttackRequested = bAttackPending;
	bHitRequested = bHitPending;
	bAttackPending = false;
	bHitPending = false;

	// Lua가 지난 프레임에 요청한 상태를 여기서 적용한다. 상태는 Update 흐름 안에서만 바뀐다
	if (!PendingStateName.IsNone())
	{
		StateMachine.SetStateByName(PendingStateName, PendingStateBlend, bPendingStateRestart);
		PendingStateName = FName();
	}

	// 게임 값 → 노드 입력
	LocomotionPlayer.X = Input.Speed;
}

void UCharacterAnimInstance::SetScriptDriven(bool bEnable)
{
	StateMachine.bExternalControl = bEnable;
	PendingStateName = FName(); // 모드가 바뀌면 이전 모드에서 들어온 요청은 버린다
}

bool UCharacterAnimInstance::RequestState(FName StateName, float BlendSeconds, bool bRestartIfSame)
{
	// C++ 모드에서는 Lua 요청을 받지 않는다. 판단자는 하나
	if (!StateMachine.bExternalControl)
		return false;

	// 없는 이름은 지금 바로 false. Lua 쪽에서 호출한 줄에서 실수를 알 수 있게
	if (StateMachine.FindStateIndex(StateName) == -1)
		return false;

	PendingStateName = StateName;      // 한 Tick에 여러 번 부르면 마지막 요청이 이긴다
	PendingStateBlend = BlendSeconds;
	bPendingStateRestart = bRestartIfSame;
	return true;
}
