#pragma once

#include "GameFramework/Pawn.h"
#include "PlayerCharacter.generated.h"

class USkeletalMeshComponent;
class USpringArmComponent;
class UCameraComponent;
class UPlayerMovementComponent;

// UAL1 캐릭터 + 3인칭 카메라 + UPlayerMovementComponent.
// WASD: 카메라(ControlRotation Yaw) 기준 이동, 캐릭터는 이동 방향으로 회전
// Shift(이동 중): 달리기 토글 / Shift 두 번(0.25초 안): 구르기 / Space: 점프 / Ctrl: 앉기 토글
// 좌클릭: 상체 펀치 (연타하면 Cross ↔ Jab 번갈아, 움직이면서 칠 수 있다)
// 빙의되면 컨트롤러 입력 모드를 GameOnly로 바꾼다 → 게임 뷰포트가 마우스를 잡고(커서 숨김) 마우스 이동만으로 시점을 돌린다.
// Esc로 풀고 게임 화면 클릭으로 다시 잡는다.
UCLASS()
class APlayerCharacter : public APawn
{
	GENERATED_BODY()

public:
	APlayerCharacter();

	void Tick(float DeltaTime) override;
	void PossessedBy(APlayerController* NewController) override;
	void UnPossessed() override;

	void AddMovementInput(const FVector& WorldDirection, float ScaleValue) override;
	// 카메라만 돌리고 캐릭터는 돌리지 않는다 (ControlRotation은 PlayerController가 갱신)
	void AddControllerYawInput(float Value) override {}
	void AddControllerPitchInput(float Value) override {}
	void OnInputKey(int32 Key, bool bPressed) override;
	void OnInputCleared() override;

	USkeletalMeshComponent* GetMesh() const { return Mesh; }
	USpringArmComponent* GetSpringArm() const { return SpringArm; }
	UCameraComponent* GetCamera() const { return Camera; }
	UPlayerMovementComponent* GetPlayerMovement() const { return Movement; }

private:
	USkeletalMeshComponent* Mesh = nullptr;
	USpringArmComponent* SpringArm = nullptr;
	UCameraComponent* Camera = nullptr;
	UPlayerMovementComponent* Movement = nullptr;

	// Shift 더블탭 판정용. 마지막으로 Shift를 누른 월드 시간
	double LastShiftPressTime = -1.0;

	// 지금 TargetOffset.Z에서 빼 둔 앉기 낙차 (0 = 서 있음)
	float AppliedCrouchCameraDrop = 0.f;
};
