#pragma once

#include "GameFramework/Pawn.h"
#include "Character.generated.h"

class USkeletalMeshComponent;
class UCameraComponent;
class USpringArmComponent;
class UAnimSequence;
class UBlendSpace1D;

// 담당: C. 메시 + CharacterAnimInstance를 가진 플레이어 몸.
// 이동은 PlayerController가 AddMovementInput으로, 애니메이션 진행(TickPose)은 내 Tick이 직접 부른다.
UCLASS()
class ACharacter : public APawn
{
	GENERATED_BODY()

public:
	ACharacter();

	void BeginPlay() override;
	void Tick(float DeltaTime) override;
	void AddMovementInput(const FVector& WorldDirection, float ScaleValue) override;
	void AddControllerYawInput(float Value) override;

	USkeletalMeshComponent* GetMesh() const { return Mesh; }

	// AnimInstance가 태어날 때 가져가는 재료 (CharacterAnimInstance::NativeInitializeAnimation에서 읽음)
	UBlendSpace1D* GetLocomotionBlendSpace() const { return LocomotionBlendSpace; }
	UAnimSequence* GetAttackClip() const { return AttackClip; }
	UAnimSequence* GetHitClip() const { return HitClip; }

private:
	void PrepareAnimationAssets();              // 재료 준비: 클립 로드, BlendSpace 생성
	void SetupAnimInstance();                   // 탄생 설정: 클래스 → 모드 → 자동 진행 끄기
	void UpdateAnimationInput(float DeltaTime); // 속도·키 입력 → AnimInstance
	void ApplyMovement(float DeltaTime);        // 모은 입력 → 가속·감속한 속도로 이동 + 입력 방향으로 몸 돌리기
	bool IsMovementLocked() const;              // 공격·피격 중이면 true (제자리 동작이라 이동을 멈춘다)
	void StepAnimation(float DeltaTime);        // TickPose (AnimationAPI.md 소유자 진행 순서)

	USkeletalMeshComponent* Mesh = nullptr;
	USpringArmComponent* SpringArm = nullptr;   // 카메라 붐: 머리 높이에서 뒤로 팔을 뻗고, 마우스(ControlRotation) 방향을 따른다
	UCameraComponent* Camera = nullptr;   // 없으면 시점이 액터 발밑(몸 안)이 된다 (AActor::CalcCamera)

	UAnimSequence* IdleClip = nullptr;
	UAnimSequence* WalkClip = nullptr;
	UAnimSequence* RunClip = nullptr;
	UAnimSequence* AttackClip = nullptr;
	UAnimSequence* HitClip = nullptr;
	UBlendSpace1D* LocomotionBlendSpace = nullptr;

	FVector LastLocation;          // 지난 프레임 위치 (속도 계산용 메모)
	float MoveSpeed = 4.0f;        // 최대 이동 속도 (초당). BlendSpace의 Run 샘플 값과 같게 둔다
	float WalkSampleSpeed = 1.5f;  // Walk 클립의 발걸음 속도. 발이 미끄러지면 이 값을 조정
	float Acceleration = 10.0f;    // 입력이 있을 때 초당 속도 증가량 (0 → 4까지 약 0.4초)
	float Deceleration = 12.0f;    // 입력이 없거나 이동이 잠겼을 때 초당 속도 감소량
	FVector Velocity = FVector(0.0f, 0.0f, 0.0f);   // 지금 속도 (수평)
	FVector PendingInput = FVector(0.0f, 0.0f, 0.0f);   // 이번 프레임에 PC가 넣은 이동 입력의 합
	float RotationRate = 540.0f;                        // 초당 최대 회전 각도 (클수록 빨리 돎)
};
