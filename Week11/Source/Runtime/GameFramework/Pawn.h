#pragma once

#include "GameFramework/Actor.h"
#include "Pawn.generated.h"

class APlayerController;

UCLASS()
class APawn : public AActor
{
	GENERATED_BODY()
public:
	APawn();
	virtual void AddMovementInput(const FVector& WorldDirection, float ScaleValue) {}
	virtual void AddControllerYawInput(float Value) {}
	virtual void AddControllerPitchInput(float Value) {}
	// 키가 눌리거나 떼어질 때 PlayerController가 전달한다 (점프·달리기 같은 이동 외 동작용)
	virtual void OnInputKey(int32 Key, bool bPressed) {}
	// 포커스를 잃는 등으로 모든 키 상태가 지워질 때
	virtual void OnInputCleared() {}
	// 파생 클래스는 여기서 컨트롤러 설정(입력 모드 등)을 바꿀 수 있다. Super를 먼저 부른다
	virtual void PossessedBy(APlayerController* NewController) { Controller = NewController; }
	virtual void UnPossessed() { Controller = nullptr; }
	APlayerController* GetController() const { return Controller; }
private:
	APlayerController* Controller = nullptr;
};
