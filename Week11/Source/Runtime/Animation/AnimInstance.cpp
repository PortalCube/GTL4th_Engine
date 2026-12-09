#include "EnginePCH.h"
#include "AnimInstance.h"
#include "Animation/AnimNotifies/AnimNotifyQueue.h"
#include "Animation/AnimNotifies/AnimNotifyReceiver.h"
#include "Animation/Skeleton.h"
#include "Components/SkeletalMeshComponent.h"
#include "Containers/Map.h"
#include "GameFramework/Pawn.h"
#include "Render/SkeletalMesh.h"
#include "UObject/Casts.h"
#include "UObject/Property.h"

// 인스턴스별 큐는 초기화에서 등록하고 종료에서 분리함.
TMap<const UAnimInstance*, FAnimNotifyQueue> GAnimInstanceNotifyQueues;

// ===================== 수명 =====================

bool UAnimInstance::InitializeAnimation(USkeletalMeshComponent& Component, FString& OutError)
{
	OutError.clear();

	if (bInitialized)
	{
		UninitializeAnimation();
	}

	OwningComponent = &Component;

	// Skeleton이 없어도 인스턴스는 만들 수 있다. 이때 Evaluate 결과는 빈 포즈다.
	USkeletalMesh* Mesh = Component.GetSkeletalMesh();
	Skeleton = Mesh ? Mesh->GetSkeleton() : nullptr;

	UpdateCounter = 0;
	NextPlaybackId = 1;
	bNotifiesPending = false;
	PlaybackRecords.Reset();
	PendingInterrupts.Reset();
	DiscardRootMotion();

	// 파생 클래스가 노드 연결과 RootNode 지정을 끝낸 뒤 트리 전체를 초기화한다.
	RootNode = nullptr;
	NativeInitializeAnimation();

	if (RootNode)
	{
		RootNode->Initialize(*this);
	}

	GAnimInstanceNotifyQueues.Add(this, FAnimNotifyQueue{});
	bInitialized = true;
	return true;
}

void UAnimInstance::UninitializeAnimation()
{
	if (!bInitialized)
	{
		return;
	}

	bInitialized = false;

	// 컴포넌트와 노드 참조를 해제하기 전에 활성 State의 End를 전달함.
	FAnimNotifyQueue Queue;
	if (GAnimInstanceNotifyQueues.RemoveAndCopyValue(this, Queue) && OwningComponent)
	{
		Queue.InterruptAll(UpdateCounter);
		Queue.Dispatch(*OwningComponent);
	}
	NativeUninitializeAnimation();

	RootNode = nullptr;
	OwningComponent = nullptr;
	Skeleton = nullptr;

	PlaybackRecords.Reset();
	PendingInterrupts.Reset();
	DiscardRootMotion();
	bNotifiesPending = false;
}

// ===================== Update / Evaluate =====================

void UAnimInstance::UpdateAnimation(float DeltaSeconds)
{
	if (!bInitialized)
	{
		return;
	}

	++UpdateCounter;

	// 기록은 Update 단위다. Root Motion은 이번 Update 몫만 비우고,
	// 소비하지 않은 이전 Update의 이동량(ExtractedRootMotion)은 그대로 둔다.
	PlaybackRecords.Reset();
	UpdateRootMotion.Clear();
	bNotifiesPending = true;

	// 1) 게임 상태 → 인스턴스 변수 → 노드 입력
	NativeUpdateAnimation(DeltaSeconds);

	// 2) 트리 Update: 시간·가중치·상태 전환·재생 기록
	if (RootNode)
	{
		RootNode->Update(MakeUpdateContext(DeltaSeconds));
	}

	// 3) 이번 Update의 이동량을 누적분 뒤에 시간 순서로 이어 붙인다 (언리얼 PostUpdateAnimation).
	//    IgnoreRootMotion은 루트만 고정하고 이동량은 여기서 버린다.
	if (RootMotionMode == ERootMotionMode::RootMotionFromEverything)
	{
		ExtractedRootMotion.Accumulate(UpdateRootMotion);
	}
	UpdateRootMotion.Clear();
}

void UAnimInstance::EvaluateAnimation(FPoseContext& Output)
{
	Output.AnimInstance = this;

	if (bInitialized && RootNode)
	{
		RootNode->Evaluate(Output);
		return;
	}

	Output.ResetToRefPose();
}

FAnimationUpdateContext UAnimInstance::MakeUpdateContext(float DeltaSeconds) const
{
	FAnimationUpdateContext Context;
	Context.AnimInstance = const_cast<UAnimInstance*>(this);
	Context.DeltaSeconds = DeltaSeconds;
	Context.FinalBlendWeight = 1.0f;
	Context.UpdateId = UpdateCounter;
	Context.bGenerateNotifies = true;
	Context.bExtractRootMotion = ShouldExtractRootMotion();
	return Context;
}

// ===================== 조회 =====================

const USkeletalMesh* UAnimInstance::GetSkeletalMesh() const
{
	return OwningComponent ? OwningComponent->GetSkeletalMesh() : nullptr;
}

APawn* UAnimInstance::TryGetPawnOwner() const
{
	if (!OwningComponent)
	{
		return nullptr;
	}

	return Cast<APawn>(OwningComponent->GetOwner());
}

// ===================== 플레이어 노드용 기록 API =====================

uint64 UAnimInstance::AllocatePlaybackId()
{
	return NextPlaybackId++;
}

void UAnimInstance::RecordPlayback(const FAnimPlaybackRecord& Record)
{
	PlaybackRecords.Add(Record);
}

void UAnimInstance::InterruptPlayback(uint64 PlaybackId)
{
	if (PlaybackId == 0)
	{
		return;
	}

	for (uint64 Pending : PendingInterrupts)
	{
		if (Pending == PlaybackId)
		{
			return;
		}
	}

	PendingInterrupts.Add(PlaybackId);
}

void UAnimInstance::AccumulateRootMotion(const FRootMotionMovementParams& Delta, float Weight)
{
	if (!ShouldExtractRootMotion())
	{
		return;
	}

	UpdateRootMotion.AccumulateWithBlend(Delta, Weight);
}

void UAnimInstance::DiscardRootMotion()
{
	UpdateRootMotion.Clear();
	ExtractedRootMotion.Clear();
}

// ===================== 컴포넌트/D용 API =====================

FRootMotionMovementParams UAnimInstance::ConsumeExtractedRootMotion()
{
	// 마지막 소비 이후 쌓인 이동량 전체를 넘기고 비운다. 다음 Update 전까지의 재소비는 항등값이 된다.
	FRootMotionMovementParams Result = ExtractedRootMotion;
	ExtractedRootMotion.Clear();
	return Result;
}

void UAnimInstance::TriggerAnimNotifies()
{
	// 실제 Update가 있었을 때만 재생 기록을 한 번 전달함.
	if (!bInitialized || !OwningComponent || !bNotifiesPending)
	{
		return;
	}
	FAnimNotifyQueue* Queue = GAnimInstanceNotifyQueues.Find(this);
	if (!Queue)
	{
		return;
	}
	bNotifiesPending = false;

	// Seek 뒤 같은 PlaybackId가 계속 재생되어도 이전 State를 먼저 종료함.
	for (uint64 PlaybackId : PendingInterrupts)
	{
		Queue->Interrupt(UpdateCounter, PlaybackId);
	}
	PendingInterrupts.Reset();
	Queue->Process(UpdateCounter, PlaybackRecords);
	Queue->Dispatch(*OwningComponent);
}

void FlushAnimNotifyStates(UAnimInstance& Instance)
{
	FAnimNotifyQueue* Queue = GAnimInstanceNotifyQueues.Find(&Instance);
	USkeletalMeshComponent* Component = Instance.GetSkelMeshComponent();
	if (Queue && Component)
	{
		Queue->InterruptAll(Instance.GetUpdateCounter());
		Queue->Dispatch(*Component);
	}
}

void UAnimInstance::SetRootMotionMode(ERootMotionMode Mode)
{
	if (RootMotionMode == Mode)
	{
		return;
	}

	RootMotionMode = Mode;
	// 이전 모드에서 쌓인 이동량을 새 모드의 소비자에게 넘기지 않는다.
	DiscardRootMotion();
}

void UAnimInstance::PostEditChangeProperty(const FProperty& Property)
{
	Super::PostEditChangeProperty(Property);

	// 패널은 멤버를 직접 고치므로 SetRootMotionMode가 하는 정리를 여기서 한다.
	if (Property.Name == "RootMotionMode")
	{
		DiscardRootMotion();
	}
}
