#pragma once

#include "UObject/Object.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimPlaybackTypes.h"

#include "AnimInstance.generated.h"

class USkeleton;
class USkeletalMeshComponent;
class APawn;

// B: 애니메이션 실행 흐름의 기반이다.
// Initialize → (UpdateAnimation → EvaluateAnimation)* → Uninitialize
// Update는 컴포넌트의 TickPose가 프레임당 최대 한 번 부른다 (Update Rate로 건너뛸 수 있다).
// Notify 전달은 Update당 한 번, Evaluate는 여러 번 호출할 수 있다.
// Root Motion은 소비할 때까지 여러 Update에 걸쳐 누적된다.
UCLASS()
class UAnimInstance : public UObject
{
	GENERATED_BODY()

public:
	// 컴포넌트·Skeleton을 연결하고 NativeInitializeAnimation(노드 연결) 후 RootNode를 초기화한다.
	bool InitializeAnimation(USkeletalMeshComponent& Component, FString& OutError);

	// 활성 NotifyState End 전달 → 참조 해제 순서로 정리한다.
	void UninitializeAnimation();

	// NativeUpdateAnimation(입력/상태 갱신) 후 RootNode.Update.
	// DeltaSeconds에는 건너뛴 프레임의 시간이 이미 더해져 있다. 프레임당 한 번 호출은 컴포넌트가 보장한다.
	void UpdateAnimation(float DeltaSeconds);

	// RootNode.Evaluate로 포즈만 계산한다. 시간·Notify·Root Motion에 영향 없음.
	void EvaluateAnimation(FPoseContext& Output);

	virtual void NativeInitializeAnimation() {}
	virtual void NativeUpdateAnimation(float DeltaSeconds) {}
	virtual void NativeUninitializeAnimation() {}

	USkeletalMeshComponent* GetSkelMeshComponent() const { return OwningComponent; }
	const USkeletalMesh* GetSkeletalMesh() const;
	APawn* TryGetPawnOwner() const;
	const USkeleton* GetSkeleton() const { return Skeleton; }
	bool IsInitialized() const { return bInitialized; }
	uint64 GetUpdateCounter() const { return UpdateCounter; } // 지금까지 수행한 Update 횟수

	// ---- 플레이어 노드가 호출하는 기록 API ----
	uint64 AllocatePlaybackId();
	void RecordPlayback(const FAnimPlaybackRecord& Record);
	void InterruptPlayback(uint64 PlaybackId); // 해당 재생의 활성 State End 예약
	void AccumulateRootMotion(const FRootMotionMovementParams& Delta, float Weight); // 이번 Update 몫에 섞는다
	void DiscardRootMotion(); // 누적분까지 전부 버린다 (Seek, 모드 변경)

	// ---- 컴포넌트/D가 호출하는 API ----
	const TArray<FAnimPlaybackRecord>& GetPlaybackRecords() const { return PlaybackRecords; }

	// 마지막 소비 이후 모든 Update의 이동량을 합쳐 돌려주고 비운다 (언리얼과 동일).
	// RootMotionFromEverything 모드에서만 쌓인다. 소비하지 않으면 계속 쌓이므로 Update한 프레임마다 소비해야 한다.
	// 쌓인 것이 없으면 항등값.
	FRootMotionMovementParams ConsumeExtractedRootMotion();

	// 마지막 Update의 Record를 D의 FAnimNotifyQueue로 넘겨 처리한다. Update당 한 번.
	void TriggerAnimNotifies();

	// ---- Root Motion 모드 (언리얼 UAnimInstance::RootMotionMode) ----
	// 파생 클래스는 생성자에서 기본값을 정할 수 있다 (Anim Blueprint의 클래스 기본값에 해당).
	// 컴포넌트가 이 값을 인스턴스 설정으로 저장하고, 인스턴스를 다시 만들 때 되돌려 넣는다.
	void SetRootMotionMode(ERootMotionMode Mode);
	ERootMotionMode GetRootMotionMode() const { return RootMotionMode; }
	// 루트를 고정하고 이동량을 뽑는 모드인가 (Ignore, FromEverything)
	bool ShouldExtractRootMotion() const { return RootMotionMode != ERootMotionMode::NoRootMotionExtraction; }

	// 디테일 패널에서 RootMotionMode를 바꿨을 때 쌓인 이동량을 정리한다.
	void PostEditChangeProperty(const FProperty& Property) override;

protected:
	FAnimNode_Base* RootNode = nullptr; // 파생 클래스의 멤버 노드에 대한 비소유 참조

	FAnimationUpdateContext MakeUpdateContext(float DeltaSeconds) const;

private:
	USkeletalMeshComponent* OwningComponent = nullptr; // 비소유
	const USkeleton* Skeleton = nullptr;               // 비소유
	bool bInitialized = false;

	UPROPERTY(EditAnywhere)
	ERootMotionMode RootMotionMode = ERootMotionMode::NoRootMotionExtraction;

	uint64 UpdateCounter = 0;      // Update마다 1 증가. Record.UpdateId로 기록된다
	uint64 NextPlaybackId = 1;
	bool bNotifiesPending = false; // Update 후 아직 TriggerAnimNotifies를 하지 않음

	TArray<FAnimPlaybackRecord> PlaybackRecords; // 마지막 Update 기록, 다음 Update에서 교체
	TArray<uint64> PendingInterrupts;

	// 언리얼과 같은 2단 구조다 (Proxy의 Update 단위 값 → 인스턴스의 누적 값).
	FRootMotionMovementParams UpdateRootMotion;    // 진행 중인 Update에서 노드들이 가중치로 섞어 넣는 이동량
	FRootMotionMovementParams ExtractedRootMotion; // 소비할 때까지 Update들의 이동량을 시간 순서로 누적. 소비하면 비운다

	// TODO(D): FAnimNotifyQueue 도입 후 멤버로 보관
	// FAnimNotifyQueue NotifyQueue;
};
