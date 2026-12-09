#include "EnginePCH.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterAnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace1D.h"
#include "Asset/AssetManager.h"
#include "Input/InputSystem.h"

#include <cmath>

namespace
{
	const FString MeshPath = "Assets/FBX/UAL1_Standard/UAL1_Standard.fbx.bin";
	const FString AnimDir = "Assets/FBX/UAL1_Standard/Animations/";
	// 코드로 만든 BlendSpace를 AssetManager에 맡길 때 쓰는 키. 여러 Character가 하나를 같이 쓴다
	const FString LocomotionKey = "Generated/CharacterLocomotion.blendspace1d";

	// 이동을 잠그는 상태 이름 (CharacterAnimInstance의 STATE_Attack/STATE_Hit과 같은 이름)
	const FName StateAttack("Attack");
	const FName StateHit("Hit");

	UAnimSequence* LoadClip(const char* FileName)
	{
		return UAssetManager::GetAssetByPath<UAnimSequence>(AnimDir + FileName);
	}
}

// ── 생성자: 몸 조립 + Tick 순서만. 인스턴스는 만들지 않는다 ──
ACharacter::ACharacter()
{
	Mesh = CreateDefaultSubobject<USkeletalMeshComponent>("CharacterMesh");
	Mesh->SetupAttachment(GetRootComponent());   // 루트(DefaultSceneRoot)는 AActor 생성자가 만든다
	Mesh->SetSkeletalMesh(UAssetManager::GetAssetByPath<USkeletalMesh>(MeshPath));
	Mesh->SetRelativeRotation({ 0.0f, 180.0f, 0.0f });   // (Pitch, Yaw, Roll)
	// 카메라 기준 조작: 카메라는 몸이 아니라 ControlRotation(마우스)을 따른다.
	// 몸이 이동 방향으로 돌아도 화면은 그대로 → WASD = 화면 기준 앞뒤좌우 (UE 3인칭 기본 구조)
	SpringArm = CreateDefaultSubobject<USpringArmComponent>("CameraBoom");
	SpringArm->SetupAttachment(GetRootComponent());
	SpringArm->bUsePawnControlRotation = true;              // 몸 회전 대신 PC의 ControlRotation 사용
	SpringArm->TargetOffset = FVector(0.0f, 0.0f, 1.6f);    // 팔 시작점 = 머리 높이 (UAL1 Head 본 ≈ 1.57)
	SpringArm->TargetArmLength = 3.0f;                      // 머리에서 뒤로 3
	SpringArm->SocketOffset = FVector(0.0f, 0.0f, 0.3f);    // 팔 끝을 살짝 위로 → 머리 위에서 내려다보는 느낌
	SpringArm->bDrawOnlyIfSelected = true;                  // 디버그 선은 선택했을 때만

	Camera = CreateDefaultSubobject<UCameraComponent>("CharacterCamera");
	Camera->SetupAttachment(SpringArm);                     // 위치·회전은 SpringArm이 매 Tick 넣어 준다
	Camera->SetExternalInputManaged(true);

	// Lua 상태 머신 스크립트 (기본값). 시작은 C++ 판단이고, 플레이 중 L로 Lua 판단과 전환한다.
	// 다른 스크립트를 쓰려면 에디터 Details의 ScriptPath를 바꾸거나 비우면 된다
	ScriptPath = "Scripts/StateMachine_test.lua";

	// PC(PrePhysics, 이동) → 나(DuringPhysics, 속도·애니메이션) → 내 메시(PostPhysics, 업로드)
	PrimaryActorTick.TickGroup = ETickingGroup::DuringPhysics;
	Mesh->PrimaryComponentTick.TickGroup = ETickingGroup::PostPhysics;
}

// ── BeginPlay: 재료 먼저, 그다음 탄생. Super는 마지막 ──
void ACharacter::BeginPlay()
{
	if (HasBegunPlay())
		return;

	PrepareAnimationAssets();
	SetupAnimInstance();
	LastLocation = GetActorLocation();   // 첫 프레임 속도가 튀지 않게

	Super::BeginPlay();                  // 컴포넌트·Tick 등록, Lua 스크립트 로드와 Lua BeginPlay
}

void ACharacter::PrepareAnimationAssets()
{
	IdleClip   = LoadClip("Armature_Idle_Loop.anim");
	WalkClip   = LoadClip("Armature_Walk_Loop.anim");
	RunClip    = LoadClip("Armature_Jog_Fwd_Loop.anim");
	AttackClip = LoadClip("Armature_Punch_Cross.anim");
	HitClip    = LoadClip("Armature_Hit_Chest.anim");

	// 이미 다른 Character가 만들어 맡겨 뒀으면 그걸 쓴다
	LocomotionBlendSpace = Cast<UBlendSpace1D>(UAssetManager::FindLoadedAsset(LocomotionKey));
	if (LocomotionBlendSpace)
		return;

	if (!IdleClip || !WalkClip || !RunClip)
	{
		HTR_LOG(Warning, "[Character] Locomotion 클립 로드 실패");
		return;
	}

	// 샘플 X값은 실제로 낼 수 있는 속도(MoveSpeed)와 같은 단위여야 한다
	TArray<FBlendSample> Samples;
	Samples.Add({ IdleClip, FVector(0.0f, 0.0f, 0.0f) });
	Samples.Add({ WalkClip, FVector(WalkSampleSpeed, 0.0f, 0.0f) });
	Samples.Add({ RunClip,  FVector(MoveSpeed, 0.0f, 0.0f) });

	UBlendSpace1D* NewBlendSpace = NewObject<UBlendSpace1D>();
	FString Error;
	// AddSample은 Skeleton이 먼저 정해져 있어야 해서, Skeleton과 샘플을 한 번에 넣는 SetSamples를 쓴다
	if (!NewBlendSpace->SetSamples(IdleClip->GetSkeleton(), std::move(Samples), Error))
	{
		HTR_LOG(Warning, "[Character] BlendSpace 생성 실패: {}", Error);
		delete NewBlendSpace;
		return;
	}

	UAssetManager::Get().RegisterAsset(LocomotionKey, NewBlendSpace);   // 수명은 AssetManager가 관리
	LocomotionBlendSpace = NewBlendSpace;
}

void ACharacter::SetupAnimInstance()
{
	FString Error;

	// 1. 클래스 이름만 적는다 (지금 모드가 SingleNode라 여기서는 인스턴스가 안 생김)
	if (!Mesh->SetAnimInstanceClass(UCharacterAnimInstance::StaticClass(), Error))
		HTR_LOG(Warning, "[Character] {}", Error);

	// 2. 모드를 바꾸는 순간 인스턴스가 태어난다 → NativeInitializeAnimation이 재료를 가져감
	if (!Mesh->SetAnimationMode(EAnimationMode::AnimationCustomInstance, Error))
		HTR_LOG(Warning, "[Character] {}", Error);

	// 3. 컴포넌트가 스스로 시간을 돌리지 않게. TickPose는 내 Tick이 직접 부른다
	Mesh->SetOnlyAllowAutonomousTickPose(true);
}

// ── Tick: 입력 전달 → 애니메이션 스텝 ──
void ACharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	ApplyMovement(DeltaTime);        // 이동이 먼저 끝나야 속도가 이번 프레임 값이 됨
	UpdateAnimationInput(DeltaTime);
	StepAnimation(DeltaTime);
}

void ACharacter::UpdateAnimationInput(float DeltaTime)
{
	// 1. 속도 = 수평으로 움직인 거리 / 시간
	const FVector Now = GetActorLocation();
	float Speed = 0.0f;
	if (DeltaTime > 0.0f)
	{
		FVector Delta = Now - LastLocation;
		Delta.Z = 0.0f;                       // 떨어지는 동안 뛰는 모션이 나오지 않게
		Speed = Delta.Length() / DeltaTime;
	}
	LastLocation = Now;

	// 2. 매번 컴포넌트에게 묻는다. 없으면(메시·클래스 없음) 이번 프레임은 건너뜀
	UCharacterAnimInstance* Anim = Cast<UCharacterAnimInstance>(Mesh->GetAnimInstance());
	if (!Anim)
		return;

	// 3. 전달
	FCharacterAnimInput Input;
	Input.Speed = Speed;
	Anim->SetCharacterInput(Input);

	// 키보드는 플레이어가 조종하는 캐릭터만 읽는다. 씬의 다른 Character(샌드백 더미 등)는 Lua가 요청한다
	if (GetController())
	{
		if (FInputSystem::IsKeyPressed(EKeyCode::J))   // 누른 순간 한 번만 (버튼 한 번 = 요청 한 번)
			Anim->RequestAttack();
		if (FInputSystem::IsKeyPressed(EKeyCode::H))   // 테스트용 피격
			Anim->RequestHit();
	}
}

void ACharacter::StepAnimation(float DeltaTime)
{
	// AnimationAPI.md의 소유자 진행 순서. 포즈 갱신·Notify·업로드는 메시 TickComponent가 한다
	Mesh->TickPose(DeltaTime, /*bNeedsValidRootMotion*/ false);   // Root Motion 단계에서 true로
	Mesh->ConsumeRootMotion();                                    // 지금은 받아서 버림 (쌓이지 않게)
}

// ── 이동·회전: PlayerController가 입력을 넣고, 내 Tick(ApplyMovement)이 처리한다 ──
bool ACharacter::IsMovementLocked() const
{
	// 공격·피격 클립은 제자리 동작이다. 그동안 몸이 움직이면 발이 미끄러진다 (게임 규칙이라 SM이 아니라 Character가 정함)
	const UCharacterAnimInstance* Anim = Cast<UCharacterAnimInstance>(Mesh->GetAnimInstance());
	if (!Anim)
		return false;
	const FName State = Anim->GetCurrentStateName();
	return State == StateAttack || State == StateHit;
}

void ACharacter::ApplyMovement(float DeltaTime)
{
	USceneComponent* Root = GetRootComponent();
	if (!Root || DeltaTime <= 0.0f)
	{
		PendingInput = FVector(0.0f, 0.0f, 0.0f);
		return;
	}

	// 1. 입력 꺼내기: 방향(단위벡터)과 세기(0~1). PC가 넘긴 크기에는 DeltaTime이 곱해져 있으니 나눠서 되돌린다
	FVector Input = PendingInput;
	PendingInput = FVector(0.0f, 0.0f, 0.0f);
	Input.Z = 0.0f;
	const float InputLength = Input.Length();
	const bool bHasInput = InputLength > 1.e-6f;
	const FVector InputDir = bHasInput ? Input / InputLength : FVector(0.0f, 0.0f, 0.0f);
	const float InputStrength = bHasInput ? FMath::Clamp(InputLength / DeltaTime, 0.0f, 1.0f) : 0.0f;   // 대각선도 1을 넘지 않음

	// 2. 목표 속도: 공격·피격 중이면 0 (그 자리에 서서 동작)
	const bool bLocked = IsMovementLocked();
	const FVector TargetVelocity = (bHasInput && !bLocked) ? InputDir * (MoveSpeed * InputStrength) : FVector(0.0f, 0.0f, 0.0f);

	// 3. 가속·감속: 목표를 향해 초당 Acceleration(또는 Deceleration)만큼만 다가간다
	//    → Speed가 여러 프레임에 걸쳐 변해서 BlendSpace가 Idle → Walk → Run을 차례로 지나간다
	const FVector Diff = TargetVelocity - Velocity;
	const float DiffLength = Diff.Length();
	const float Rate = (bHasInput && !bLocked) ? Acceleration : Deceleration;
	const float MaxDelta = Rate * DeltaTime;
	if (DiffLength <= MaxDelta)
		Velocity = TargetVelocity;
	else
		Velocity = Velocity + Diff * (MaxDelta / DiffLength);

	// 4. 이동
	Root->SetRelativeLocation(GetActorLocation() + Velocity * DeltaTime);

	// 5. 입력 방향을 바라보기 (공격·피격 중에는 방향 유지). 목표 Yaw까지 RotationRate × dt만큼만, 짧은 쪽으로
	if (bHasInput && !bLocked)
	{
		const float TargetYaw = std::atan2(InputDir.Y, InputDir.X) * (180.0f / 3.14159265f);
		FRotator Rotation = GetActorRotation();
		const float YawDiff = std::remainder(TargetYaw - Rotation.Yaw, 360.0f);   // -180 ~ 180
		const float MaxStep = RotationRate * DeltaTime;
		Rotation.Yaw += FMath::Clamp(YawDiff, -MaxStep, MaxStep);
		Root->SetRelativeRotation(Rotation);
	}
}

void ACharacter::AddMovementInput(const FVector& WorldDirection, float ScaleValue)
{
	// 1. 수평 방향만 사용 (Pitch 제거)
	FVector Flat = WorldDirection;
	Flat.Z = 0.0f;
	const float FlatLength = Flat.Length();
	if (FlatLength <= 1.e-6f)
		return;   // 수직 시선: 수평 방향 없음

	// 2. 길이 1로 정규화 후 누적 (숙인 각도와 무관한 속도, 앞뒤·좌우 합산)
	PendingInput = PendingInput + Flat * (ScaleValue / FlatLength);
}

void ACharacter::AddControllerYawInput(float Value)
{
	// 몸 회전은 이동 방향이 정한다. 마우스 Yaw는 PC의 ControlRotation(이동 기준)에만 쓰인다
	(void)Value;
}
