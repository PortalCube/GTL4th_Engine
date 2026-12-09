#include "EnginePCH.h"
#include "Actor.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimNotifies/AnimNotifyContext.h"
#include "Animation/AnimNotifies/AnimNotifyReceiver.h"
#include "Asset/AssetManager.h"
#include "Asset/AssetUtils.h"
#include "Camera/CameraShakeBase.h"
#include "Engine/Classes/Sound/SoundWave.h"
#include "Engine/GameplayStatics.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/ParticleSubUVComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Containers/Map.h"
#include "Core/EngineLog.h"
#include "UObject/Object.h"

#include "Script/LuaScriptInstance.h"
#include "Script/LuaBindings.h"

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include <algorithm>
enum class EAttachmentRule;

TMap<const AActor*, TSharedPtr<FActorAnimNotifyReceiver>> GActorAnimNotifyReceivers;


AActor::AActor()
{
	PrimaryActorTick.Target = this;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>("DefaultSceneRoot"));
}

AActor::~AActor()
{
	TArray<UActorComponent*> ToDelete = Components;
	Components.Reset();
	RootComponent = nullptr;

	for (UActorComponent* Component : ToDelete)
	{
		delete Component;
	}
	UnbindActorAnimNotify(*this);
}

void AActor::BeginPlay()
{
	if (bHasBegunPlay || !World || !World->HasBegunPlay()) return;
	RegisterAllComponents();
	bHasBegunPlay = true;
	for (UActorComponent* Component : Components)
		if (Component) Component->BeginPlayComponent();

	if (!ScriptPath.empty())
	{
		Script = new FLuaScriptInstance();
		Script->Load(this, ScriptPath);
		PrimaryActorTick.bCanEverTick = true;
	}

	RegisterAllActorTickFunctions(true);

	if (Script)
		Script->Call("BeginPlay");
}

void AActor::TickActor(float DeltaTime)
{
	Tick(DeltaTime);
	if (Script)
		Script->Tick(DeltaTime);
}

void AActor::EndPlay()
{
	// 스크립트와 본 참조가 살아 있을 때 활성 NotifyState를 종료함.
	const TArray<UActorComponent*> ComponentsToFinish = Components;
	for (UActorComponent* Component : ComponentsToFinish)
	{
		if (std::find(Components.begin(), Components.end(), Component) == Components.end())
		{
			continue;
		}
		USkeletalMeshComponent* Mesh = Cast<USkeletalMeshComponent>(Component);
		UAnimInstance* Instance = Mesh ? Mesh->GetAnimInstance() : nullptr;
		if (Instance)
		{
			FlushAnimNotifyStates(*Instance);
		}
	}

	if (!Script)
		return;

	Script->Call("EndPlay");
	if (World) World->GetCoroutineScheduler().StopAll(this);
	FLuaBindings::ReleaseCallbacks(this);       // 델리게이트에 걸린 Lua 함수 해제 (단계 8 안전장치 참고)
	delete Script;
	Script = nullptr;
}

void AActor::RegisterAllActorTickFunctions(bool bRegister)
{
	if (bRegister && !World)
		return;

	// bCanEverTick이 꺼진 함수는 등록하지 않으므로 정적 메시 액터는 매 프레임 순회 대상에서 빠진다.
	auto Apply = [&](FTickFunction& Function)
		{
			if (bRegister)
				Function.RegisterTickFunction(World->GetTickTaskManager());
			else
				Function.UnRegisterTickFunction();
		};

	Apply(PrimaryActorTick);
	for (UActorComponent* Component : Components)
	{
		if (Component)
			Component->RegisterComponentTickFunctions(bRegister);
	}
}

void AActor::Serialize(FStructuredArchive::FRecord Record)
{
	Super::Serialize(Record);   // "Properties"

	FArchive& Ar = Record.GetUnderlyingArchive();

	if (Ar.HasAnyPortFlags(EPropertyPortFlags::PPF_Duplicate))
	{
		int32 Num = Components.Num();
		FStructuredArchive::FArray ActorArray = Record.EnterArray("Components", Num);
		if (Ar.IsLoading())
			Components.SetNum(Num);
		for (int32 i = 0; i < Num; ++i)
		{
			UObject* Obj = Components[i];
			ActorArray.EnterElement() << Obj;
			Components[i] = static_cast<UActorComponent*>(Obj);
		}

		UObject* WorldObj = World;
		UObject* LevelObj = Level;
		UObject* RootObj = RootComponent;
		Record << SA_VALUE("OwningWorld", WorldObj);
		Record << SA_VALUE("OwningLevel", LevelObj);
		Record << SA_VALUE("RootComponent", RootObj);
		World = static_cast<UWorld*>(WorldObj);
		Level = static_cast<ULevel*>(LevelObj);
		RootComponent = static_cast<USceneComponent*>(RootObj);
		return;
	}

	TArray<UActorComponent*> SavedComponents;
	if (Ar.IsSaving())
	{
		for (UActorComponent* Component : Components)
		{
			if (Component)
			{
				SavedComponents.Add(Component);
			}

		}
	}

	struct FPendingAttachment
	{
		USceneComponent* Child;
		FString ParentName;
	};
	TArray<FPendingAttachment> PendingAttachments;

	int32 Num = SavedComponents.Num();
	FStructuredArchive::FArray ComponentArray = Record.EnterArray("Components", Num);
	for (int32 i = 0; i < Num; ++i)
	{
		FStructuredArchive::FRecord ComponentRecord = ComponentArray.EnterElement().EnterRecord();
		FString ParentName;

		if (Ar.IsSaving())
		{
			UActorComponent* Component = SavedComponents[i];
			FString Name = Component->GetName();
			FString ClassName = Component->GetClass()->Name;
			if (USceneComponent* SceneComponent = Cast<USceneComponent>(Component))
			{
				ParentName = SceneComponent->GetAttachParent() ? SceneComponent->GetAttachParent()->GetName() : "";
			}
			ComponentRecord << SA_VALUE("Name", Name) << SA_VALUE("Class", ClassName) << SA_VALUE("Parent", ParentName);
			Component->Serialize(ComponentRecord);
			continue;
		}

		FString Name, ClassName;
		ComponentRecord << SA_VALUE("Name", Name) << SA_VALUE("Class", ClassName) << SA_VALUE("Parent", ParentName);

		UActorComponent* Component = FindComponentByName(FName(Name));
		if (!Component)
		{
			UClass* ComponentClass = FindClass(ClassName);

			if (!ComponentClass || !ComponentClass->IsChildOf(UActorComponent::StaticClass()))
			{
				HTR_LOG(Warning, "Load: unknown component class '{}'", ClassName);
				continue;
			}

			Component = AddComponent(ComponentClass, FName(Name));
		}

		if (!Component || Component->GetClass()->Name != ClassName)
		{
			HTR_LOG(Warning, "Load: component {} ({}) failed", Name, ClassName);
			continue;
		}

		// AddComponent는 SceneComponent를 기본 Root에 자동 부착한다. 저장 데이터에서
		// Parent가 비어 있으면 이 자동 부착을 먼저 풀어 Transform을 독립 월드 Transform으로 읽는다.
		if (USceneComponent* SceneComponent = Cast<USceneComponent>(Component);
			SceneComponent && ParentName.empty() && SceneComponent != RootComponent)
		{
			SceneComponent->DetachFromParent(EAttachmentRule::KeepRelative);
		}

		Component->Serialize(ComponentRecord);
		if (USceneComponent* SceneComponent = Cast<USceneComponent>(Component))
		{
			if (!ParentName.empty())
			{
				PendingAttachments.Add({ SceneComponent, ParentName });
			}
		}
	}

	for (const FPendingAttachment& Attachment : PendingAttachments)
	{
		USceneComponent* ParentComponent = Cast<USceneComponent>(FindComponentByName(FName(Attachment.ParentName)));
		if (ParentComponent)
		{
			Attachment.Child->SetupAttachment(ParentComponent);
		}
	}
}


void AActor::RemoveOwnedComponent(UActorComponent* Component)
{
	for (uint32 i = 0; i < Components.Num(); ++i)
	{
		if (Components[i] == Component)
		{
			Components.RemoveAt(i, 1);
			break;
		}
	}

	if (RootComponent == Component)
	{
		RootComponent = nullptr;
	}
}

FVector AActor::GetActorLocation() const
{
	if (RootComponent)
	{
		return RootComponent->GetWorldLocation();
	}
	return FVector::ZeroVector;
}

FRotator AActor::GetActorRotation() const
{
	if (RootComponent)
	{
		return RootComponent->GetWorldRotation();
	}
	return FRotator();
}

FVector AActor::GetActorScale3D() const
{
	if (RootComponent)
	{
		return RootComponent->GetWorldScale3D();
	}
	return FVector::OneVector;
}

FQuat AActor::GetActorQuat() const
{
	if (RootComponent)
	{
		return RootComponent->GetWorldRotation().Quaternion();
	}
	return FQuat::Identity();
}

FTransform AActor::GetActorTransform() const
{
	if (RootComponent)
	{
		return FTransform(
			RootComponent->GetWorldRotation(),
			RootComponent->GetWorldLocation(),
			RootComponent->GetWorldScale3D()
		);

		// return FTransform(RootComponent->GetWorldMatrix());
	}
	return FTransform::Identity;
}

bool AActor::Destroy()
{
	if (!World)
		return false;

	return World->DestroyActor(this);
}

UActorComponent* AActor::AddComponent(UClass* ComponentClass, FName Name)
{
	if (!ComponentClass || !ComponentClass->IsChildOf(UActorComponent::StaticClass()))
	{
		return nullptr;
	}


	if (FName(Name) == FName("None"))
	{
		Name = MakeUniqueObjectName(this, ComponentClass);
	}

	UActorComponent* NewComponent = NewObject<UActorComponent>(this, ComponentClass, Name);
	if (!NewComponent) { return nullptr; }

	if (USceneComponent* SceneComponent = Cast<USceneComponent>(NewComponent))
	{
		SceneComponent->SetupAttachment(RootComponent, EAttachmentRule::KeepRelative);
	}

	NewComponent->SetOwner(this);
	Components.Add(NewComponent);
	NewComponent->RegisterComponent();

	return NewComponent;
}

void AActor::DestroyComponent(UActorComponent* Component)
{
	if (!Component)
		return;

	if (Component == RootComponent)
	{
		HTR_LOG(Warning, "DefaultSceneRoot cannot be deleted.");
		return;
	}

	if (USceneComponent* Parent = Cast<USceneComponent>(Component))
	{
		TArray<USceneComponent*> Children = Parent->GetAttachChildren();
		for (USceneComponent* Candidate : Children)
		{
			if (!Candidate) { continue; }

			Candidate->DetachFromParent(EAttachmentRule::KeepWorld);
			Candidate->SetupAttachment(Parent->GetAttachParent(), EAttachmentRule::KeepWorld);
		}
	}

	Component->UnregisterComponent();
	RemoveOwnedComponent(Component);
	delete Component;
	return;
}

void AActor::OnDefaultSubobjectCreated(UObject* Subobject)
{
	if (UActorComponent* Component = Cast<UActorComponent>(Subobject))
	{
		Component->SetOwner(this);
		Components.Add(Component);
	}
}

UActorComponent* AActor::FindComponentByName(FName Name) const
{
	for (UActorComponent* Component : Components)
		if (Component && Component->GetFName() == Name)
			return Component;
	return nullptr;
}

void AActor::RegisterAllComponents()
{
	if (!World) return;

	for (UActorComponent* Component : Components)
	{
		if (Component && !Component->IsRegistered())
			Component->RegisterComponentWithWorld(World);
	}
}

void AActor::UnregisterAllComponents()
{
	for (UActorComponent* Component : Components)
	{
		if (Component && Component->IsRegistered())
			Component->UnregisterComponent();
	}
}

bool AActor::TryGetActorBounds(FBox& OutBounds) const
{
	bool bHasBounds = false;

	for (UActorComponent* Component : Components)
	{
		UPrimitiveComponent* Primitive = Cast<UPrimitiveComponent>(Component);
		if (!Primitive)
			continue;

		FBox PrimitiveBounds = Primitive->CalcBounds();
		if (bHasBounds)
		{
			OutBounds.Expand(PrimitiveBounds);
		}
		else
		{
			OutBounds = PrimitiveBounds;
			bHasBounds = true;
		}
	}

	return bHasBounds;
}

void AActor::NotifyActorBeginOverlap(AActor* OtherActor)
{
	// TODO(A): if (Script) Script->Call("OnBeginOverlap", OtherActor);
	//          sol.hpp는 LuaScriptInstance.cpp 안에서만 include하도록 비템플릿 진입점을 거친다
	if (Script)
		Script->Call("OnBeginOverlap", OtherActor);
}

void AActor::NotifyActorEndOverlap(AActor* OtherActor)
{
	// TODO(A): if (Script) Script->Call("OnEndOverlap", OtherActor);
	if (Script)
		Script->Call("OnEndOverlap", OtherActor);
}

void AActor::NotifyHit(AActor* OtherActor)
{
	// TODO(A): if (Script) Script->Call("OnHit", OtherActor);
	if (Script)
		Script->Call("OnHit", OtherActor);

}

void AActor::NotifyDeath(AActor* OtherActor)
{
	if (Script)
		Script->Call("OnDeath", OtherActor);
}

void BindActorAnimNotify(AActor& Actor, FActorAnimNotifyReceiver Receiver)
{
	if (Receiver)
	{
		GActorAnimNotifyReceivers.FindOrAdd(&Actor) = MakeShared<FActorAnimNotifyReceiver>(std::move(Receiver));
	}
	else
	{
		UnbindActorAnimNotify(Actor);
	}
}

void UnbindActorAnimNotify(const AActor& Actor)
{
	GActorAnimNotifyReceivers.Remove(&Actor);
}

void DispatchActorAnimNotify(AActor& Actor, USkeletalMeshComponent& Component, const FAnimNotifyContext& Context)
{
	const UWorld* World = Actor.GetWorld();
	if (!World || (!World->IsGameWorld() && World->GetWorldType() != EWorldType::EditorPreview))
	{
		return;
	}

	if (World->IsPlayInEditor() && Context.Kind == EAnimNotifyKind::NamedEvent && Context.Phase == EAnimNotifyPhase::Trigger)
	{
		HTR_LOG(Info, "[AnimNotify] Named Event '{}' at {:.3f}s", Context.NotifyName.ToString(), Context.AnimationTime);
	}

	if (Context.Phase == EAnimNotifyPhase::Trigger && Context.Kind == EAnimNotifyKind::PlaySound && !Context.Sound.AssetPath.empty())
	{
		const FString Path = FAssetUtils::ResolveAssetFilePath(Context.Sound.AssetPath);
		if (USoundWave* Sound = Path.empty() ? nullptr : UAssetManager::Get().LoadSound(Path))
		{
			if (World->IsGameWorld())
			{
				UGameplayStatics::PlaySoundAtLocation(World, Sound, Component.GetWorldLocation(), Context.Sound.Volume, Context.Sound.Pitch);
			}
			else
			{
				UGameplayStatics::PlaySound2D(World, Sound, Context.Sound.Volume, Context.Sound.Pitch);
			}
		}
	}
	if (Context.Phase == EAnimNotifyPhase::Trigger && Context.Kind == EAnimNotifyKind::CameraShake && World->IsGameWorld())
	{
		APlayerController* Controller = World->GetPlayerController();
		APlayerCameraManager* Camera = Controller ? Controller->GetCameraManager() : nullptr;
		if (UCameraShakeBase* Shake = Camera ? Camera->StartCameraShake(UCameraShakeBase::StaticClass(), Context.CameraShake.Strength) : nullptr)
		{
			// 공유 기본값 대신 이번 재생 인스턴스에만 프리셋을 적용함.
			Shake->Duration = Context.CameraShake.Duration;
			Shake->BlendInTime = std::min(0.05f, Shake->Duration * 0.25f);
			Shake->BlendOutTime = std::min(0.15f, Shake->Duration * 0.5f);
			Shake->RotationPitch = { 2.0f, 10.0f };
			Shake->RotationYaw = { 1.0f, 13.0f };
			Shake->StartShake(Context.CameraShake.Strength);
		}
	}

	const TSharedPtr<FActorAnimNotifyReceiver> Receiver = GActorAnimNotifyReceivers.FindRef(&Actor);
	if (Receiver)
	{
		(*Receiver)(Component, Context);
		return;
	}
	if (Context.Kind != EAnimNotifyKind::NamedEvent || !World->IsGameWorld() || !Actor.Script)
	{
		return;
	}

	// 게임 Actor의 Lua 스크립트는 Notify 이름과 단계에 해당하는 함수를 받음.
	const char* Prefix = "OnAnimNotify_";
	float Seconds = Context.AnimationTime;
	switch (Context.Phase)
	{
	case EAnimNotifyPhase::Trigger:
		break;
	case EAnimNotifyPhase::Begin:
		Prefix = "OnAnimNotifyBegin_";
		break;
	case EAnimNotifyPhase::Tick:
		Prefix = "OnAnimNotifyTick_";
		Seconds = Context.StateTickSeconds;
		break;
	case EAnimNotifyPhase::End:
		Prefix = "OnAnimNotifyEnd_";
		break;
	}

	const FString CallbackName = Prefix + Context.NotifyName.ToString();
	Actor.Script->Call(CallbackName.c_str(), Seconds);
}

bool AActor::IsOverlappingActor(const AActor* Other) const
{
	if (!Other)
		return false;

	for (UActorComponent* Component : Components)
	{
		UPrimitiveComponent* Primitive =
			Cast<UPrimitiveComponent>(Component);

		if (!Primitive)
			continue;

		for (const FOverlapInfo& Info :
			Primitive->GetOverlapInfos())
		{
			if (Info.OtherComp &&
				Info.OtherComp->GetOwner() == Other)
			{
				return true;
			}
		}
	}

	return false;	return false;
}

void AActor::GetOverlappingActors(TArray<AActor*>& OutActors) const
{
	OutActors.Reset();
	TSet<AActor*> Seen;
	for (UActorComponent* Component : Components)
	{
		const UPrimitiveComponent* Primitive = Cast<UPrimitiveComponent>(Component);
		if (!Primitive || !Primitive->IsRegistered()) continue;
		for (const FOverlapInfo& Info : Primitive->GetOverlapInfos())
		{
			if (!Info.OtherComp || !Info.OtherComp->IsRegistered()) continue;
			AActor* Other = Info.OtherComp->GetOwner();
			if (Other && Other != this && Other->GetWorld() == GetWorld() && Seen.Add(Other))
				OutActors.Add(Other);
		}
	}
}

void AActor::CalcCamera(float DeltaTime, FMinimalViewInfo& OutPOV)
{

	// 카메라있음 -> 정보 전달
	for (UActorComponent* Component : GetComponents())
	{
		if (UCameraComponent* Camera = Cast<UCameraComponent>(Component))
		{
			Camera->GetCameraView(DeltaTime, OutPOV);
			return;
		}
	}
	// 카메라없음 -> 액터자신
	OutPOV.Location = GetActorLocation();
	OutPOV.Rotation = GetActorRotation();
}
