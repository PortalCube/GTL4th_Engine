#include "EnginePCH.h"
#include "PlayerAnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace1D.h"
#include "Asset/AssetManager.h"

namespace
{
	const FName STATE_Locomotion("Locomotion");
	const FName STATE_Crouch("Crouch");
	const FName STATE_Roll("Roll");
	const FName STATE_JumpStart("JumpStart");
	const FName STATE_JumpLoop("JumpLoop");
	const FName STATE_JumpLand("JumpLand");
	const FName STATE_Hit("Hit");

	// Idle(0) / Walk(1.5) / Sprint(4.5) — X는 수평 속도(m/s)
	constexpr const char* LocomotionBlendSpacePath = "Assets/FBX/UAL1_Standard/Animations/UAL1_IdleWalkSprint.blendspace1d";
	// Crouch Idle(0) / Crouch Fwd(1) — X는 수평 속도 / CrouchSpeed
	constexpr const char* CrouchBlendSpacePath = "Assets/FBX/UAL1_Standard/Animations/UAL1_CrouchIdleFwd.blendspace1d";
	constexpr const char* RollPath     = "Assets/FBX/UAL1_Standard_RM/Animations/Armature_Roll_RM.anim";
	constexpr const char* JumpStartPath = "Assets/FBX/UAL1_Standard_RM/Animations/Armature_Jump_Start_RM.anim";
	constexpr const char* JumpLoopPath  = "Assets/FBX/UAL1_Standard_RM/Animations/Armature_Jump_Loop_RM.anim";
	constexpr const char* JumpLandPath  = "Assets/FBX/UAL1_Standard_RM/Animations/Armature_Jump_Land_RM.anim";
	// 피격 (제자리 버전. 맞는 동안은 이동 컴포넌트가 입력을 잠근다)
	constexpr const char* HitPath       = "Assets/FBX/UAL1_Standard/Animations/Armature_Hit_Chest.anim";

	// 상체 펀치 (제자리 버전. 루트 본은 레이어에 들어가지 않는다)
	constexpr const char* PunchCrossPath = "Assets/FBX/UAL1_Standard/Animations/Armature_Punch_Cross.anim";
	constexpr const char* PunchJabPath   = "Assets/FBX/UAL1_Standard/Animations/Armature_Punch_Jab.anim";
	constexpr const char* UpperBodyBranchBone = "spine_01";
	constexpr float PunchBlendInTime = 0.1f;   // 레이어가 켜지는 시간
	constexpr float PunchSwitchTime = 0.1f;    // Cross ↔ Jab 크로스페이드 시간

	// 점프 체공 시간(약 0.9초)에 비해 원본 클립이 길어서 빠르게 재생한다
	constexpr float JumpStartPlayRate = 2.0f;
	constexpr float JumpLandPlayRate = 1.5f;
	// 착지 중 이 속도 이상으로 움직이면 Land를 끊고 Locomotion으로 돌아간다
	constexpr float LandCancelSpeed = 0.5f;

	const UPlayerAnimInstance& AsPlayer(const UAnimInstance& Instance)
	{
		return static_cast<const UPlayerAnimInstance&>(Instance);
	}

	float MoveTowards(float Current, float Target, float MaxDelta)
	{
		if (Current < Target) return FMath::Min(Current + MaxDelta, Target);
		return FMath::Max(Current - MaxDelta, Target);
	}

	template <typename T>
	T* LoadAsset(const char* Path)
	{
		T* Asset = UAssetManager::GetAssetByPath<T>(Path);
		if (!Asset)
			HTR_LOG(Warning, "[PlayerAnimInstance] 에셋을 불러오지 못했습니다: {}", Path);
		return Asset;
	}
}

UPlayerAnimInstance::UPlayerAnimInstance()
{
	// 구르기 루트모션을 뽑아야 하므로 기본값을 FromEverything으로 둔다 (Anim Blueprint 클래스 기본값에 해당)
	SetRootMotionMode(ERootMotionMode::RootMotionFromEverything);
}

float UPlayerAnimInstance::GetRollDuration() const
{
	const float Rate = RollPlayer.PlayRate > 0.f ? RollPlayer.PlayRate : 1.f;
	return RollPlayer.Sequence ? RollPlayer.Sequence->GetPlayLength() / Rate : 0.f;
}

float UPlayerAnimInstance::GetHitDuration() const
{
	const float Rate = HitPlayer.PlayRate > 0.f ? HitPlayer.PlayRate : 1.f;
	return HitPlayer.Sequence ? HitPlayer.Sequence->GetPlayLength() / Rate : 0.f;
}

void UPlayerAnimInstance::PlayPunch(EPlayerPunch Punch)
{
	bPunchPlayPending = true;
	PendingPunch = Punch;
	bPunchStopPending = false;   // 같은 프레임에 끄기와 재생이 오면 재생이 이긴다
}

void UPlayerAnimInstance::StopPunch(float BlendOutSeconds)
{
	bPunchStopPending = true;
	PendingPunchBlendOut = BlendOutSeconds;
}

float UPlayerAnimInstance::GetPunchDuration(EPlayerPunch Punch) const
{
	const FAnimNode_SequencePlayer& Player = Punch == EPlayerPunch::Jab ? PunchJabPlayer : PunchCrossPlayer;
	const float Rate = Player.PlayRate > 0.f ? Player.PlayRate : 1.f;
	return Player.Sequence ? Player.Sequence->GetPlayLength() / Rate : 0.f;
}

void UPlayerAnimInstance::UpdatePunchLayer(float DeltaSeconds)
{
	// 1. 이번 Update에 들어온 요청 적용
	if (bPunchPlayPending)
	{
		bPunchPlayPending = false;
		FAnimNode_SequencePlayer& Player = PendingPunch == EPlayerPunch::Jab ? PunchJabPlayer : PunchCrossPlayer;
		Player.Reset();   // 처음부터 다시 재생
		PunchSwitchTarget = PendingPunch == EPlayerPunch::Jab ? 1.f : 0.f;
		// 레이어가 꺼져 있었으면 이전 펀치에서 섞을 필요가 없으므로 바로 맞춘다
		if (PunchLayerAlpha <= 0.f)
			PunchSwitchAlpha = PunchSwitchTarget;
		PunchLayerTarget = 1.f;
		PunchLayerBlendTime = PunchBlendInTime;
	}
	else if (bPunchStopPending)
	{
		bPunchStopPending = false;
		PunchLayerTarget = 0.f;
		PunchLayerBlendTime = PendingPunchBlendOut;
	}

	// 2. 목표값으로 다가간다 (블렌드 시간이 0이면 즉시)
	PunchLayerAlpha = PunchLayerBlendTime > 0.f
		? MoveTowards(PunchLayerAlpha, PunchLayerTarget, DeltaSeconds / PunchLayerBlendTime)
		: PunchLayerTarget;
	PunchSwitchAlpha = MoveTowards(PunchSwitchAlpha, PunchSwitchTarget, DeltaSeconds / PunchSwitchTime);

	UpperBodyBlend.Alpha = PunchLayerAlpha;
	PunchSwitch.Alpha = PunchSwitchAlpha;
}

void UPlayerAnimInstance::NativeInitializeAnimation()
{
	// 1. 자산 연결 (AssetManager 캐시. 이미 같은 자산이면 Set*가 아무것도 하지 않는다)
	LocomotionPlayer.SetBlendSpace(LoadAsset<UBlendSpace1D>(LocomotionBlendSpacePath));
	CrouchPlayer.SetBlendSpace(LoadAsset<UBlendSpace1D>(CrouchBlendSpacePath));
	RollPlayer.SetSequence(LoadAsset<UAnimSequence>(RollPath));
	JumpStartPlayer.SetSequence(LoadAsset<UAnimSequence>(JumpStartPath));
	JumpLoopPlayer.SetSequence(LoadAsset<UAnimSequence>(JumpLoopPath));
	JumpLandPlayer.SetSequence(LoadAsset<UAnimSequence>(JumpLandPath));
	HitPlayer.SetSequence(LoadAsset<UAnimSequence>(HitPath));
	PunchCrossPlayer.SetSequence(LoadAsset<UAnimSequence>(PunchCrossPath));
	PunchJabPlayer.SetSequence(LoadAsset<UAnimSequence>(PunchJabPath));

	// 2. 반복/재생 속도. 한 번 재생하는 클립은 반복하지 않아야 "클립 끝" 출구가 열린다
	LocomotionPlayer.bLooping = true;
	CrouchPlayer.bLooping = true;
	JumpLoopPlayer.bLooping = true;
	RollPlayer.bLooping = false;
	JumpStartPlayer.bLooping = false;
	JumpLandPlayer.bLooping = false;
	HitPlayer.bLooping = false;
	PunchCrossPlayer.bLooping = false;
	PunchJabPlayer.bLooping = false;
	JumpStartPlayer.PlayRate = JumpStartPlayRate;
	JumpLandPlayer.PlayRate = JumpLandPlayRate;

	// 3. 상태·출구 등록은 처음 한 번만 (재초기화 시 출구가 두 번 쌓이지 않게)
	if (StateMachine.States.Num() == 0)
	{
		StateMachine.AddState(STATE_Locomotion, LocomotionPlayer); // 맨 먼저 = 시작 상태
		StateMachine.AddState(STATE_Crouch, CrouchPlayer);
		StateMachine.AddState(STATE_Roll, RollPlayer);
		StateMachine.AddState(STATE_JumpStart, JumpStartPlayer);
		StateMachine.AddState(STATE_JumpLoop, JumpLoopPlayer);
		StateMachine.AddState(STATE_JumpLand, JumpLandPlayer);
		StateMachine.AddState(STATE_Hit, HitPlayer);

		// 구르기: 어느 상태에서든 요청이 들어오면 (지상 판정은 이동 컴포넌트가 한다)
		StateMachine.AddAnyTransition(STATE_Roll,
			[](const UAnimInstance& I) { return AsPlayer(I).bRollRequested; }, 0.1f);

		// 피격: 어느 상태에서든 (Roll 다음 순서 = 같은 Update에 둘 다 오면 구르기가 이긴다)
		StateMachine.AddAnyTransition(STATE_Hit,
			[](const UAnimInstance& I) { return AsPlayer(I).bHitRequested; }, 0.05f);

		// Locomotion → 점프 / 앉기
		StateMachine.AddTransition(STATE_Locomotion, STATE_JumpStart,
			[](const UAnimInstance& I) { return !AsPlayer(I).Input.bIsGrounded; }, 0.1f);
		StateMachine.AddTransition(STATE_Locomotion, STATE_Crouch,
			[](const UAnimInstance& I) { return AsPlayer(I).Input.bIsCrouched; }, 0.2f);

		// Crouch → 일어서면서 점프 / 일어서기 (점프가 먼저: 같은 프레임에 둘 다 참이 된다)
		StateMachine.AddTransition(STATE_Crouch, STATE_JumpStart,
			[](const UAnimInstance& I) { return !AsPlayer(I).Input.bIsGrounded; }, 0.1f);
		StateMachine.AddTransition(STATE_Crouch, STATE_Locomotion,
			[](const UAnimInstance& I) { return !AsPlayer(I).Input.bIsCrouched; }, 0.2f);

		// JumpStart: 일찍 착지하면 Land, 아니면 클립 끝에서 Loop
		StateMachine.AddTransition(STATE_JumpStart, STATE_JumpLand,
			[](const UAnimInstance& I) { return AsPlayer(I).Input.bIsGrounded; }, 0.1f);
		StateMachine.AddAutoTransition(STATE_JumpStart, STATE_JumpLoop, 0.15f);

		// JumpLoop → 착지
		StateMachine.AddTransition(STATE_JumpLoop, STATE_JumpLand,
			[](const UAnimInstance& I) { return AsPlayer(I).Input.bIsGrounded; }, 0.1f);

		// JumpLand: 다시 점프 / 움직이기 시작하면 바로 Locomotion / 클립 끝
		StateMachine.AddTransition(STATE_JumpLand, STATE_JumpStart,
			[](const UAnimInstance& I) { return !AsPlayer(I).Input.bIsGrounded; }, 0.1f);
		StateMachine.AddTransition(STATE_JumpLand, STATE_Crouch,
			[](const UAnimInstance& I) { return AsPlayer(I).Input.bIsCrouched; }, 0.2f);
		StateMachine.AddTransition(STATE_JumpLand, STATE_Locomotion,
			[](const UAnimInstance& I) { return AsPlayer(I).Input.GroundSpeed > LandCancelSpeed; }, 0.25f);
		StateMachine.AddAutoTransition(STATE_JumpLand, STATE_Locomotion, 0.2f);

		// Roll → 이동 컴포넌트가 구르기를 끝내면 (클립 끝 직전, 또는 일어나는 구간에서 이동 입력이 있을 때).
		// 앉은 채로 굴렀으면 앉은 자세로 돌아간다. RequestRoll과 같은 Update에서 바로 빠지지 않도록 진입 직후는 막는다
		StateMachine.AddTransition(STATE_Roll, STATE_Crouch,
			[](const UAnimInstance& I)
			{
				const UPlayerAnimInstance& P = AsPlayer(I);
				return !P.Input.bIsRolling && P.Input.bIsCrouched && P.StateMachine.ElapsedTime > 0.1f;
			}, 0.2f);
		StateMachine.AddTransition(STATE_Roll, STATE_Locomotion,
			[](const UAnimInstance& I)
			{
				const UPlayerAnimInstance& P = AsPlayer(I);
				return !P.Input.bIsRolling && P.StateMachine.ElapsedTime > 0.1f;
			}, 0.2f);
		StateMachine.AddAutoTransition(STATE_Roll, STATE_Locomotion, 0.2f); // 안전장치

		// Hit → 클립이 끝나면 원래 자세로 (앉아 있었으면 Crouch, 아니면 Locomotion)
		StateMachine.AddTransition(STATE_Hit, STATE_Crouch,
			[](const UAnimInstance& I)
			{
				const UPlayerAnimInstance& P = AsPlayer(I);
				return P.Input.bIsCrouched && P.StateMachine.IsCurrentStateFinished();
			}, 0.2f);
		StateMachine.AddAutoTransition(STATE_Hit, STATE_Locomotion, 0.15f);
	}

	// 4. 상체 펀치 레이어: 상태머신 결과 위에 spine_01 아래만 펀치로 덮어쓴다
	PunchSwitch.A.SetLinkNode(&PunchCrossPlayer);
	PunchSwitch.B.SetLinkNode(&PunchJabPlayer);
	UpperBodyBlend.BasePose.SetLinkNode(&StateMachine);
	UpperBodyBlend.BlendPose.SetLinkNode(&PunchSwitch);
	UpperBodyBlend.SetBranchBone(UpperBodyBranchBone);
	// 달리기·앉기는 골반이 40° 가까이 앞으로 숙여져 있다. 로컬로 섞으면 상체가 그 기울기를 물려받아
	// 바닥을 보고 치게 되므로, 펀치 포즈가 메시 기준으로 보던 방향을 유지하게 한다
	UpperBodyBlend.bMeshSpaceRotationBlend = true;

	// 재초기화 시 펀치 상태도 처음으로
	bPunchPlayPending = bPunchStopPending = false;
	PunchLayerAlpha = PunchLayerTarget = 0.f;
	PunchSwitchAlpha = PunchSwitchTarget = 0.f;
	UpperBodyBlend.Alpha = 0.f;
	PunchSwitch.Alpha = 0.f;

	// 5. 루트 연결. InitializeAnimation이 RootNode부터 트리 전체를 Initialize한다
	RootNode = &UpperBodyBlend;
}

void UPlayerAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	// 이번 Update에 들어온 요청만 이번 출구 검사에서 보이게 한다
	bRollRequested = bRollPending;
	bRollPending = false;
	bHitRequested = bHitPending;
	bHitPending = false;

	LocomotionPlayer.X = Input.GroundSpeed;
	CrouchPlayer.X = Input.CrouchBlend;

	UpdatePunchLayer(DeltaSeconds);
}
