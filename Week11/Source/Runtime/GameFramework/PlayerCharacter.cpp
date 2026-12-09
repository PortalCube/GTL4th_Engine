#include "EnginePCH.h"
#include "PlayerCharacter.h"
#include "GameFramework/PlayerMovementComponent.h"
#include "GameFramework/PlayerAnimInstance.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/PlayerController.h"
#include "Components/SkeletalMeshComponent.h"
#include "Camera/CameraComponent.h"
#include "Asset/AssetManager.h"
#include "Input/KeyCode.h"
#include <chrono>

namespace
{
	constexpr const char* CharacterMeshPath = "Assets/FBX/UAL1_Standard/UAL1_Standard.fbx.bin";
	constexpr double ShiftDoubleTapSeconds = 0.25;
	constexpr float StandingCameraHeight = 1.5f;
	constexpr float CrouchCameraDrop = 0.5f;    // 앉으면 TargetOffset.Z에서 이만큼 내린다
	constexpr float CameraHeightInterpSpeed = 8.0f; // 1/s

	double NowSeconds()
	{
		using namespace std::chrono;
		return duration<double>(steady_clock::now().time_since_epoch()).count();
	}
}

APlayerCharacter::APlayerCharacter()
{
	SetActorEnableCollision(false);

	USceneComponent* Root = GetRootComponent();

	// 메시: UAL1 애니메이션은 -X로 전진하므로 180도 돌려서 액터 전방(+X)과 맞춘다
	Mesh = CreateDefaultSubobject<USkeletalMeshComponent>("CharacterMesh");
	Mesh->SetupAttachment(Root);
	Mesh->SetRelativeRotation(FRotator(0.f, 180.f, 0.f));
	Mesh->SetSkeletalMesh(UAssetManager::GetAssetByPath<USkeletalMesh>(CharacterMeshPath));
	// 애니메이션 시간은 이동 컴포넌트가 이동 후 직접 진행한다 (루트모션 소비를 위해)
	Mesh->SetOnlyAllowAutonomousTickPose(true);
	Mesh->PrimaryComponentTick.TickGroup = ETickingGroup::PostPhysics;
	FString Error;
	if (!Mesh->SetAnimInstanceClass(UPlayerAnimInstance::StaticClass(), Error) ||
		!Mesh->SetAnimationMode(EAnimationMode::AnimationCustomInstance, Error))
	{
		HTR_LOG(Warning, "[PlayerCharacter] AnimInstance 설정 실패: {}", Error);
	}

	// 3인칭 카메라: 마우스 우클릭 드래그로 도는 ControlRotation을 따라간다
	SpringArm = CreateDefaultSubobject<USpringArmComponent>("SpringArm");
	SpringArm->SetupAttachment(Root);
	SpringArm->TargetArmLength = 4.0f;
	SpringArm->TargetOffset = FVector(0.f, 0.f, StandingCameraHeight);
	SpringArm->bUsePawnControlRotation = true;
	SpringArm->bEnableCameraLag = true;
	SpringArm->CameraLagSpeed = 12.0f;
	SpringArm->bDrawDebug = false;

	Camera = CreateDefaultSubobject<UCameraComponent>("Camera");
	Camera->SetupAttachment(SpringArm);
	Camera->SetExternalInputManaged(true);

	Movement = CreateDefaultSubobject<UPlayerMovementComponent>("PlayerMovement");
}

void APlayerCharacter::PossessedBy(APlayerController* NewController)
{
	Super::PossessedBy(NewController);
	// 3인칭 액션 조작: 마우스를 게임이 가져간다 (언리얼 SetInputMode(FInputModeGameOnly))
	if (NewController)
		NewController->SetInputMode(EGameInputMode::GameOnly);
}

void APlayerCharacter::UnPossessed()
{
	if (APlayerController* PC = GetController())
		PC->SetInputMode(EGameInputMode::GameAndUI);
	Super::UnPossessed();
}

void APlayerCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	// 앉으면 카메라 높이를 부드럽게 낮춘다.
	// TargetOffset.Z를 절대값으로 덮어쓰지 않고 "앉기 낙차"의 변화량만 더한다
	// → PIE 중 디테일 패널에서 바꾼 TargetOffset.Z가 유지된다.
	if (SpringArm && Movement)
	{
		const float TargetDrop = Movement->IsCrouched() ? CrouchCameraDrop : 0.f;
		const float Alpha = FMath::Clamp(DeltaTime * CameraHeightInterpSpeed, 0.f, 1.f);
		const float NewDrop = AppliedCrouchCameraDrop + (TargetDrop - AppliedCrouchCameraDrop) * Alpha;
		SpringArm->TargetOffset.Z -= NewDrop - AppliedCrouchCameraDrop;
		AppliedCrouchCameraDrop = NewDrop;
	}
}

void APlayerCharacter::AddMovementInput(const FVector& WorldDirection, float ScaleValue)
{
	// PlayerController는 ScaleValue에 DeltaTime을 곱해 넘긴다. 방향만 쓴다
	if (Movement && ScaleValue != 0.f)
		Movement->AddInputVector(WorldDirection * (ScaleValue > 0.f ? 1.f : -1.f));
}

void APlayerCharacter::OnInputKey(int32 Key, bool bPressed)
{
	if (!Movement)
		return;

	if (Key == static_cast<int32>(EKeyCode::Shift))
	{
		if (bPressed)
		{
			const double Now = NowSeconds();
			if (LastShiftPressTime >= 0.0 && Now - LastShiftPressTime <= ShiftDoubleTapSeconds)
			{
				Movement->RequestRoll();
				LastShiftPressTime = -1.0; // 세 번째 탭이 또 구르기가 되지 않게
			}
			else
			{
				// 첫 탭은 달리기 토글. 바로 두 번째 탭이 오면 이동 컴포넌트가 이 토글을 되돌리고 구른다
				Movement->RequestSprintToggle();
				LastShiftPressTime = Now;
			}
		}
	}
	else if (Key == static_cast<int32>(EKeyCode::Space) && bPressed)
	{
		Movement->RequestJump();
	}
	else if (Key == static_cast<int32>(EKeyCode::Control) && bPressed)
	{
		Movement->RequestCrouchToggle();
	}
	else if (Key == static_cast<int32>(EKeyCode::LButton) && bPressed)
	{
		// 상체 펀치 (Cross → Jab 번갈아). 콤보는 이동 컴포넌트가 관리한다
		Movement->RequestPunch();
	}
}

void APlayerCharacter::OnInputCleared()
{
	LastShiftPressTime = -1.0;
}
