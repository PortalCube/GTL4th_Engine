#pragma once

#include "Components/MovementComponent.h"
#include "GameFramework/PlayerAnimInstance.h"   // EPlayerPunch
#include "PlayerMovementComponent.generated.h"

class APlayerCharacter;
class UPlayerAnimInstance;

// APlayerCharacter 전용 이동. 물리/충돌 없이 다음만 처리한다.
// - 걷기/달리기: 속력이 목표 속력으로 Acceleration/Deceleration만큼 다가간다 (멈출 때도 천천히 감속)
// - 점프: JumpZVelocity로 뜨고 Gravity로 떨어진다. 바닥은 BeginPlay 시점 Z 높이의 평면
// - 구르기: 입력을 잠그고 애니메이션 루트모션으로만 움직인다
// - 펀치: Cross/Jab 번갈아 치는 콤보를 관리하고 AnimInstance 상체 레이어에 재생을 요청한다 (이동은 그대로)
// - 피격: 맞으면 펀치를 끊고, 피격 클립이 끝날 때까지 입력을 잠근다 (구르는 중·공중에서는 맞지 않는다)
// 매 프레임 이동을 끝낸 뒤 메시의 TickPose를 직접 불러 애니메이션을 진행하고 루트모션을 소비한다.
UCLASS()
class UPlayerMovementComponent : public UMovementComponent
{
	GENERATED_BODY()

public:
	UPlayerMovementComponent();

	void BeginPlay() override;
	void TickComponent(float DeltaTime) override;

	// ---- 캐릭터가 넣는 입력 ----
	void AddInputVector(const FVector& WorldDirection) { PendingInput += WorldDirection; }
	// 방향키를 누르고 있을 때만 달리기를 켜고 끈다 (앉은 상태·구르는 중에는 무시)
	void RequestSprintToggle() { bSprintTogglePending = true; }
	void RequestJump() { bJumpPending = true; }
	void RequestRoll() { bRollPending = true; }
	void RequestCrouchToggle() { bCrouchTogglePending = true; }
	// 좌클릭. 펀치 도중이면 다음 펀치로 한 번 예약된다 (구르기 중·공중에서는 무시)
	void RequestPunch() { bPunchPending = true; }
	// 맞았다. 다음 Tick에 받을지 정한다 (외부: Lua 더미 등)
	void RequestHit() { bHitPending = true; }

	bool IsGrounded() const { return bIsGrounded; }
	bool IsPunching() const { return bIsPunching; }
	bool IsRolling() const { return bIsRolling; }
	bool IsCrouched() const { return bIsCrouched; }
	bool IsHitReacting() const { return bIsHitReacting; }
	// 펀치를 시작할 때마다 1씩 오른다. 콤보로 이어지는 펀치도 하나씩 센다 (외부에서 "새 펀치"를 알아챌 때)
	uint32 GetPunchCount() const { return PunchCount; }
	float GetGroundSpeed() const;

	UPROPERTY(EditAnywhere)
	float WalkSpeed = 1.5f;        // m/s

	UPROPERTY(EditAnywhere)
	float SprintSpeed = 4.5f;      // m/s. Shift로 달리기를 켰을 때의 상한

	UPROPERTY(EditAnywhere)
	float CrouchSpeed = 1.0f;      // m/s. 앉아서 걷는 속도

	UPROPERTY(EditAnywhere)
	float Acceleration = 4.0f;    // m/s^2. 목표 속력이 더 클 때

	UPROPERTY(EditAnywhere)
	float Deceleration = 6.0f;     // m/s^2. 목표 속력이 더 작을 때 (멈춤 포함)

	UPROPERTY(EditAnywhere)
	float JumpZVelocity = 4.5f;    // m/s

private:
	APlayerCharacter* GetCharacter() const;
	UPlayerAnimInstance* GetAnimInstance() const;

	void StartRoll(const FVector& InputDirection);
	void FinishRoll(const FVector& InputDirection);
	float GetTargetSpeed(bool bHasInput) const;
	void UpdateGroundMovement(const FVector& InputDirection, float DeltaTime);
	void RotateTowards(const FVector& Direction, float DeltaTime);
	void TickAnimationAndRootMotion(float DeltaTime);
	void UpdatePunch(bool bPunchRequested, float DeltaTime);
	void StartPunch(EPlayerPunch Punch);
	void EndPunch(float BlendOutSeconds);
	void StartHit();

	// 펀치 콤보 상태
	bool bPunchPending = false;
	bool bIsPunching = false;
	bool bPunchQueued = false;            // 펀치 도중 들어온 클릭 (한 번만)
	EPlayerPunch CurrentPunch = EPlayerPunch::Cross;
	float PunchElapsed = 0.f;
	float PunchDuration = 0.f;
	uint32 PunchCount = 0;

	// 피격 상태
	bool bHitPending = false;
	bool bIsHitReacting = false;
	float HitTimeRemaining = 0.f;

	FVector PendingInput = FVector::ZeroVector;
	bool bSprintTogglePending = false;
	bool bJumpPending = false;
	bool bRollPending = false;
	bool bCrouchTogglePending = false;

	bool bIsGrounded = true;
	bool bIsRolling = false;
	bool bIsCrouched = false;
	bool bSprintToggled = false;           // Shift 토글 달리기. 방향키를 모두 떼거나 앉으면 꺼진다
	float SprintToggleAge = 100.f;        // 마지막 토글 이후 시간. 더블탭 구르기가 첫 탭의 토글을 되돌릴 때 쓴다
	float PreRollSpeed = 0.f;
	bool bRollMovedByRootMotion = false;  // 이번 구르기에서 루트모션으로 움직인 적이 있는가
	bool bRollRootMotionDone = false;     // 루트모션 이동 구간이 끝났는가 (이후는 일어나는 동작)
	float RollTimeRemaining = 0.f;
	float GroundZ = 0.f;

	// 수평 이동은 속력과 방향으로 나눠 관리한다. 방향을 바꿔도 속력이 깎이지 않게
	float GroundSpeed = 0.f;
	FVector MoveDirection = FVector::ZeroVector;
};
