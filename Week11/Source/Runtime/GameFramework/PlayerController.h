#pragma once

#include "GameFramework/Actor.h"
#include "Input/InputSystem.h"
#include "PlayerController.generated.h"

class APawn;
class APlayerCameraManager;
class UCurveFloat;

UCLASS()
class APlayerController : public AActor
{
	GENERATED_BODY()
public:
	APlayerController();
	void Tick(float DeltaTime) override;
	void ProcessPlayerInput(float DeltaTime);
	void Possess(APawn* InPawn);
	void UnPossess();
	APawn* GetPawn() const { return PossessedPawn; }
	void InputKey(int32 Key, bool bDown);
	void InputAxis(EGameInputAxis Axis, float Delta);
	void ClearInputState();
	// 입력 모드 (언리얼 SetInputMode). GameOnly면 게임 뷰포트가 마우스를 잡는다
	void SetInputMode(EGameInputMode InMode) { InputMode = InMode; }
	EGameInputMode GetInputMode() const { return InputMode; }
	// 게임 뷰포트가 실제로 마우스를 잡았는지 알려 준다. 잡혀 있으면 우클릭 없이 마우스 이동만으로 시점을 돌린다
	void SetMouseCaptured(bool bCaptured) { bMouseCaptured = bCaptured; }
	bool IsMouseCaptured() const { return bMouseCaptured; }

	FRotator ControlRotation;
	//PCM을 만들고 주인을 알려준다.
	void SpawnPlayerCameraManager();
	//Wolrd Tick으로부터 전달
	void UpdateCameraManager(float DeltaTime);
	APlayerCameraManager* GetCameraManager() const { return PlayerCameraManager; }
private:

	APlayerCameraManager* PlayerCameraManager = nullptr;
	APawn* PossessedPawn = nullptr;
	bool bKeyDown[256]{};
	float MouseAxisX = 0.0f;
	float MouseAxisY = 0.0f;
	float LookSensitivity = 0.1f;
	bool bMouseCaptured = false;
	EGameInputMode InputMode = EGameInputMode::GameAndUI;
};
