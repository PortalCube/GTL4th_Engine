#include "EnginePCH.h"
#include "PlayerMovementComponent.h"
#include "GameFramework/PlayerCharacter.h"
#include "GameFramework/PlayerAnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "UObject/Casts.h"
#include <cmath>

namespace
{
	constexpr float RotationRateDegrees = 720.f; // 이동 방향으로 도는 속도
	constexpr float AirControl = 0.3f;           // 공중에서의 가감속 비율
	constexpr float RollBlendOutTime = 0.15f;    // 구르기 클립이 끝나기 이만큼 전에 입력을 풀어 준다
	constexpr float DefaultRollDuration = 1.2f;  // 클립을 못 찾았을 때
	// 더블탭의 첫 탭이 켠/끈 달리기 토글을 구르기가 되돌리는 시간 (더블탭 판정 0.25초 + 프레임 여유)
	constexpr float SprintToggleCancelWindow = 0.3f;
	// 구르기 루트모션이 이 속도(m/s) 아래로 떨어지면 이동 구간이 끝난 것으로 본다
	constexpr float RollMotionEndSpeed = 0.1f;

	// ---- 펀치 콤보 ----
	constexpr float PunchChainRatio = 0.45f;      // 예약된 다음 펀치는 현재 펀치가 이만큼 진행된 뒤(주먹을 뻗은 직후)에 시작
	constexpr float PunchBlendOutTime = 0.15f;    // 예약 없이 끝날 때 상체 레이어가 빠지는 시간 (클립 끝에 맞춰 시작)
	constexpr float PunchCancelBlendOut = 0.1f;   // 구르기·점프로 끊길 때
	constexpr float DefaultPunchDuration = 0.9f;  // 클립을 못 찾았을 때

	// ---- 피격 ----
	constexpr float HitBlendOutTime = 0.15f;      // 피격 클립이 끝나기 이만큼 전에 입력을 풀어 준다
	constexpr float DefaultHitDuration = 0.6f;    // 클립을 못 찾았을 때

	bool IsZeroDir(const FVector& V)
	{
		return V.SizeSquared() < 1.e-8f;
	}

	FVector Horizontal(const FVector& V)
	{
		return FVector(V.X, V.Y, 0.f);
	}

	float YawOf(const FVector& Direction)
	{
		return FMath::RadiansToDegrees(std::atan2(Direction.Y, Direction.X));
	}

	float MoveTowards(float Current, float Target, float MaxDelta)
	{
		if (Current < Target) return FMath::Min(Current + MaxDelta, Target);
		return FMath::Max(Current - MaxDelta, Target);
	}
}

UPlayerMovementComponent::UPlayerMovementComponent()
{
	UpdatedComponent = nullptr; // 기반 클래스가 초기화하지 않는다. InitializeComponent에서 루트로 정해진다
	PrimaryComponentTick.bCanEverTick = true;
	// PlayerController(PrePhysics)가 입력을 넣은 뒤, 메시(PostPhysics)가 포즈를 갱신하기 전에 돈다
	PrimaryComponentTick.TickGroup = ETickingGroup::DuringPhysics;
}

void UPlayerMovementComponent::BeginPlay()
{
	Super::BeginPlay();

	if (!UpdatedComponent && GetOwner())
		SetUpdatedComponent(GetOwner()->GetRootComponent());

	// 바닥 = 시작 위치의 높이
	GroundZ = UpdatedComponent ? UpdatedComponent->GetWorldLocation().Z : 0.f;
	bIsGrounded = true;
	Velocity = FVector::ZeroVector;
}

APlayerCharacter* UPlayerMovementComponent::GetCharacter() const
{
	return Cast<APlayerCharacter>(GetOwner());
}

UPlayerAnimInstance* UPlayerMovementComponent::GetAnimInstance() const
{
	APlayerCharacter* Character = GetCharacter();
	USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : nullptr;
	return Mesh ? Cast<UPlayerAnimInstance>(Mesh->GetAnimInstance()) : nullptr;
}

float UPlayerMovementComponent::GetGroundSpeed() const
{
	return Horizontal(Velocity).Size();
}

void UPlayerMovementComponent::TickComponent(float DeltaTime)
{
	Super::TickComponent(DeltaTime);

	if (!UpdatedComponent || DeltaTime <= 0.f)
		return;

	const FVector InputDirection = Horizontal(PendingInput).GetSafeNormal();
	PendingInput = FVector::ZeroVector;
	const bool bJumpRequested = bJumpPending;
	const bool bRollRequested = bRollPending;
	const bool bCrouchToggleRequested = bCrouchTogglePending;
	const bool bSprintToggleRequested = bSprintTogglePending;
	const bool bPunchRequested = bPunchPending;
	bPunchPending = false;
	const bool bHitRequested = bHitPending;
	bHitPending = false;
	bJumpPending = bRollPending = bCrouchTogglePending = false;
	bSprintTogglePending = false;
	SprintToggleAge += DeltaTime;

	// Shift 토글: 방향키를 누르고 있을 때만, 앉아 있지 않을 때만 (구르는 중에는 무시)
	if (bSprintToggleRequested && !bIsRolling && !bIsCrouched && !IsZeroDir(InputDirection))
	{
		bSprintToggled = !bSprintToggled;
		SprintToggleAge = 0.f;
	}

	// 피격: 지상에서, 구르는 중이 아닐 때만 받는다 (구르기는 피하는 동작). 맞는 중에 또 맞으면 처음부터
	if (bHitRequested && bIsGrounded && !bIsRolling)
		StartHit();

	if (bIsRolling)
	{
		// 구르는 중에는 모든 입력을 무시한다. 이동은 아래 루트모션이 한다
		// 단, 루트모션 이동이 끝난 뒤(일어나는 구간)에 방향키를 누르고 있으면 바로 이동으로 넘어간다.
		// Roll_RM은 앞 0.87초만 이동하고 남은 0.6초는 제자리라, 끝까지 기다리면 멈췄다 출발하는 느낌이 난다
		// 앉은 채로 구른 경우는 방향키와 상관없이 일어나는 구간을 건너뛴다 (웅크린 자세에서 바로 Crouch로 블렌드)
		RollTimeRemaining -= DeltaTime;
		const bool bSkipGetUp = bRollRootMotionDone && (bIsCrouched || !IsZeroDir(InputDirection));
		if (RollTimeRemaining <= 0.f || bSkipGetUp)
			FinishRoll(InputDirection);
	}
	else if (bIsHitReacting)
	{
		// 맞는 동안은 모든 입력을 무시하고 감속만 한다 (제자리 피격 클립이라 움직이면 발이 미끄러진다)
		HitTimeRemaining -= DeltaTime;
		if (HitTimeRemaining <= 0.f)
			bIsHitReacting = false;
		UpdateGroundMovement(FVector::ZeroVector, DeltaTime);
	}
	else if (bRollRequested && bIsGrounded)
	{
		StartRoll(InputDirection);
	}
	else
	{
		// 앉기 토글은 지상에서만 받는다 (공중·구르기 중에는 무시)
		if (bCrouchToggleRequested && bIsGrounded)
		{
			bIsCrouched = !bIsCrouched;
			bSprintToggled = false;
		}
		if (bJumpRequested && bIsGrounded)
		{
			// 앉아 있으면 일어서면서 점프한다
			bIsCrouched = false;
			Velocity.Z = JumpZVelocity;
			bIsGrounded = false;
		}
		UpdateGroundMovement(InputDirection, DeltaTime);
	}

	// 상체 펀치. 이번 Tick의 구르기·점프 결정 뒤에 본다 (구르기·점프가 시작됐으면 펀치를 끊는다)
	UpdatePunch(bPunchRequested, DeltaTime);

	// 중력
	if (!bIsGrounded)
		Velocity.Z -= Gravity * DeltaTime;

	// 이동 + 바닥 판정
	FVector Location = UpdatedComponent->GetWorldLocation() + Velocity * DeltaTime;
	if (!bIsGrounded && Velocity.Z <= 0.f && Location.Z <= GroundZ)
	{
		Location.Z = GroundZ;
		Velocity.Z = 0.f;
		bIsGrounded = true;
	}
	UpdatedComponent->SetWorldLocation(Location, false);
	UpdateComponentVelocity();

	TickAnimationAndRootMotion(DeltaTime);
}

// ===================== 펀치 콤보 =====================
// 좌클릭 → Cross. 펀치 도중 클릭은 한 번만 예약되고, 현재 펀치가 PunchChainRatio를 지나면 반대 손(Jab ↔ Cross)으로 이어진다.
// 예약 없이 현재 펀치가 끝나면 콤보가 초기화되어 다음 클릭은 다시 Cross부터 시작한다.
// 구르기 중·공중에서는 클릭을 받지 않고(예약도 하지 않음), 펀치 도중 구르기·점프가 시작되면 펀치를 끊는다.
// 이동(속도·달리기·방향)은 펀치와 상관없이 그대로다. 상체만 펀치하는 것은 AnimInstance의 상체 레이어가 한다.

void UPlayerMovementComponent::UpdatePunch(bool bPunchRequested, float DeltaTime)
{
	if (bIsRolling || !bIsGrounded || bIsHitReacting)
	{
		// 상체 레이어가 남아 있으면 피격 동작의 상체를 덮어써 버리므로 맞는 동안에도 끊는다
		if (bIsPunching)
			EndPunch(PunchCancelBlendOut);
		return;
	}

	if (bPunchRequested)
	{
		if (!bIsPunching) StartPunch(EPlayerPunch::Cross);
		else bPunchQueued = true;
	}
	if (!bIsPunching)
		return;

	PunchElapsed += DeltaTime;
	if (bPunchQueued && PunchElapsed >= PunchDuration * PunchChainRatio)
	{
		StartPunch(CurrentPunch == EPlayerPunch::Cross ? EPlayerPunch::Jab : EPlayerPunch::Cross);
	}
	else if (PunchElapsed >= PunchDuration - PunchBlendOutTime)
	{
		// 예약 없이 끝까지 왔다. 클립 끝에 맞춰 레이어를 빼고 콤보를 초기화한다
		EndPunch(PunchBlendOutTime);
	}
	// 펀치는 캐릭터를 돌리지 않는다. 지금 바라보는 방향으로 친다 (이동 중이면 이동 방향 회전은 그대로)
}

void UPlayerMovementComponent::StartPunch(EPlayerPunch Punch)
{
	bIsPunching = true;
	bPunchQueued = false;
	++PunchCount;
	CurrentPunch = Punch;
	PunchElapsed = 0.f;
	PunchDuration = DefaultPunchDuration;
	if (UPlayerAnimInstance* AnimInstance = GetAnimInstance())
	{
		AnimInstance->PlayPunch(Punch);
		if (AnimInstance->GetPunchDuration(Punch) > 0.f)
			PunchDuration = AnimInstance->GetPunchDuration(Punch);
	}
}

void UPlayerMovementComponent::EndPunch(float BlendOutSeconds)
{
	bIsPunching = false;
	bPunchQueued = false;
	CurrentPunch = EPlayerPunch::Cross;   // 콤보 초기화
	if (UPlayerAnimInstance* AnimInstance = GetAnimInstance())
		AnimInstance->StopPunch(BlendOutSeconds);
}

void UPlayerMovementComponent::StartHit()
{
	bIsHitReacting = true;
	bSprintToggled = false;

	float Duration = DefaultHitDuration;
	if (UPlayerAnimInstance* AnimInstance = GetAnimInstance())
	{
		AnimInstance->RequestHit();
		if (AnimInstance->GetHitDuration() > 0.f)
			Duration = AnimInstance->GetHitDuration();
	}
	HitTimeRemaining = FMath::Max(Duration - HitBlendOutTime, 0.1f);
}

void UPlayerMovementComponent::StartRoll(const FVector& InputDirection)
{
	// 입력이 있으면 그 방향으로 즉시 돌아서 구르고, 없으면 지금 바라보는 방향으로 구른다
	if (!IsZeroDir(InputDirection))
	{
		FRotator Rotation = UpdatedComponent->GetWorldRotation();
		Rotation.Yaw = YawOf(InputDirection);
		UpdatedComponent->SetWorldRotation(Rotation, false);
		MoveDirection = InputDirection;
	}

	// 더블탭의 첫 탭이 달리기를 토글했으면 되돌린다. 그래야 달리다 구르면 달리기, 걷다 구르면 걷기가 유지된다
	if (SprintToggleAge <= SprintToggleCancelWindow)
	{
		bSprintToggled = !bSprintToggled;
		SprintToggleAge = SprintToggleCancelWindow + 1.f;
	}
	PreRollSpeed = GroundSpeed;
	bRollMovedByRootMotion = false;
	bRollRootMotionDone = false;

	bIsRolling = true;
	GroundSpeed = 0.f;
	Velocity.X = Velocity.Y = 0.f;

	float Duration = DefaultRollDuration;
	if (UPlayerAnimInstance* AnimInstance = GetAnimInstance())
	{
		AnimInstance->RequestRoll();
		if (AnimInstance->GetRollDuration() > 0.f)
			Duration = AnimInstance->GetRollDuration();
	}
	RollTimeRemaining = FMath::Max(Duration - RollBlendOutTime, 0.1f);
}

void UPlayerMovementComponent::FinishRoll(const FVector& InputDirection)
{
	bIsRolling = false;

	// 방향키를 누르고 있지 않으면 멈춘 상태로 끝낸다
	if (IsZeroDir(InputDirection))
	{
		GroundSpeed = 0.f;
		bSprintToggled = false;
		return;
	}

	MoveDirection = InputDirection;
	if (bIsCrouched)
	{
		GroundSpeed = CrouchSpeed;            // 앉은 채로 구르면 앉은 채로 이어 간다
	}
	else if (bSprintToggled)
	{
		// 달리다 구르면 구르기 직전 속도로 바로 이어 달린다
		GroundSpeed = FMath::Max(PreRollSpeed, WalkSpeed);
	}
	else
	{
		GroundSpeed = WalkSpeed;              // 걷다가 구르면 걷기로 이어 간다
	}
}

float UPlayerMovementComponent::GetTargetSpeed(bool bHasInput) const
{
	if (!bHasInput) return 0.f;
	if (bIsCrouched) return CrouchSpeed;                       // 앉은 상태에서는 Shift로 달릴 수 없다
	return bSprintToggled ? SprintSpeed : WalkSpeed;
}

void UPlayerMovementComponent::UpdateGroundMovement(const FVector& InputDirection, float DeltaTime)
{
	const bool bHasInput = !IsZeroDir(InputDirection);
	// 방향키를 모두 떼면 달리기 토글이 꺼진다 (다음 출발은 걷기부터)
	if (!bHasInput)
		bSprintToggled = false;
	const float TargetSpeed = GetTargetSpeed(bHasInput);
	const float ControlScale = bIsGrounded ? 1.f : AirControl;
	const float Rate = (TargetSpeed > GroundSpeed ? Acceleration : Deceleration) * ControlScale;

	GroundSpeed = MoveTowards(GroundSpeed, TargetSpeed, Rate * DeltaTime);

	// 입력이 없으면 마지막 방향을 유지한 채 감속한다 (달리다 멈추면 미끄러지듯 천천히 멈춤)
	// 공중에서는 방향을 유지한다. 단, 제자리 점프 후에는 이전 방향이 의미 없으므로 입력 방향을 쓴다
	if (bHasInput && (bIsGrounded || GroundSpeed < 0.1f))
		MoveDirection = InputDirection;

	Velocity.X = MoveDirection.X * GroundSpeed;
	Velocity.Y = MoveDirection.Y * GroundSpeed;

	if (bHasInput && bIsGrounded)
		RotateTowards(InputDirection, DeltaTime);
}

void UPlayerMovementComponent::RotateTowards(const FVector& Direction, float DeltaTime)
{
	FRotator Rotation = UpdatedComponent->GetWorldRotation();
	const float Delta = FMath::UnwindDegrees(YawOf(Direction) - Rotation.Yaw);
	const float MaxStep = RotationRateDegrees * DeltaTime;
	Rotation.Yaw = FMath::UnwindDegrees(Rotation.Yaw + FMath::Clamp(Delta, -MaxStep, MaxStep));
	Rotation.Pitch = 0.f;
	Rotation.Roll = 0.f;
	UpdatedComponent->SetWorldRotation(Rotation, false);
}

void UPlayerMovementComponent::TickAnimationAndRootMotion(float DeltaTime)
{
	APlayerCharacter* Character = GetCharacter();
	USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : nullptr;
	if (!Mesh)
		return;

	// 1. 이번 프레임 이동 결과를 애니메이션 입력으로
	if (UPlayerAnimInstance* AnimInstance = GetAnimInstance())
	{
		FPlayerAnimInput AnimInput;
		AnimInput.GroundSpeed = bIsRolling ? 0.f : GetGroundSpeed();
		AnimInput.CrouchBlend = (bIsRolling || CrouchSpeed <= 0.f)
			? 0.f : FMath::Clamp(GetGroundSpeed() / CrouchSpeed, 0.f, 1.f);
		AnimInput.VerticalSpeed = Velocity.Z;
		AnimInput.bIsGrounded = bIsGrounded;
		AnimInput.bIsCrouched = bIsCrouched;
		AnimInput.bIsRolling = bIsRolling;
		AnimInstance->SetPlayerInput(AnimInput);
	}

	// 2. 애니메이션 진행 (메시는 SetOnlyAllowAutonomousTickPose라 스스로 진행하지 않는다)
	Mesh->TickPose(DeltaTime, true);

	// 3. 루트모션은 매 프레임 꺼내서 비우고, 구르는 동안에만 수평 이동으로 적용한다
	const FRootMotionMovementParams RootMotion = Mesh->ConsumeRootMotion();
	if (bIsRolling)
	{
		const FVector WorldDelta = RootMotion.bHasRootMotion
			? Horizontal(Mesh->GetWorldMatrix().TransformVector(RootMotion.Translation))
			: FVector::ZeroVector;
		UpdatedComponent->SetWorldLocation(UpdatedComponent->GetWorldLocation() + WorldDelta, false);

		// 한 번 움직인 뒤 이동량이 사실상 0이 되면 "루트모션 이동 구간이 끝났다"로 본다
		const float MinStep = RollMotionEndSpeed * DeltaTime;
		const bool bMovingThisFrame = WorldDelta.SizeSquared() > MinStep * MinStep;
		if (bMovingThisFrame)
			bRollMovedByRootMotion = true;
		else if (bRollMovedByRootMotion)
			bRollRootMotionDone = true;
	}
}
