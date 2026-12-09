#pragma once

#include "SkinnedMeshComponent.h"
#include "Animation/Skeleton.h"
#include "Animation/AnimPlaybackTypes.h"
#include "Animation/AnimationAsset.h" // UPROPERTY 오브젝트 참조용
#include "SkeletalMeshComponent.generated.h"

class UClass;
class UAnimInstance;
class UAnimSingleNodeInstance;
class FProperty;
struct FAnimNotifyContext; // D: AnimNotifies/AnimNotifyTypes.h에 추가 예정

UCLASS()
class USkeletalMeshComponent : public USkinnedMeshComponent
{
	GENERATED_BODY()

public:
	const TArray<FMeshBoneInfo>& GetBones() const;
	int32 FindBoneIndex(const FString& Name) const;
	FTransform GetBoneLocalTransform(int32 BoneIndex) const;
	void SetBoneLocalTransform(int32 BoneIndex, const FTransform& Local);
	FMatrix GetBoneComponentMatrix(int32 BoneIndex) const;
	FMatrix GetBoneWorldMatrix(int32 BoneIndex) const;
	void ResetPose();
	void RefreshBoneTransformsNow();
	bool SetEvaluatedLocalPose(const FLocalPose& Pose);
	void ClearEvaluatedLocalPose();

	// ===================== Animation (B) =====================
	USkeletalMeshComponent();
	~USkeletalMeshComponent() override;
	// ShouldTickPose면 TickPose → 포즈 갱신(Evaluate 또는 보간) → Notify 전달 → 본 업로드
	void TickComponent(float DeltaTime) override;

	// ---- 인스턴스 ----
	bool SetAnimationMode(EAnimationMode Mode, FString& OutError);
	EAnimationMode GetAnimationMode() const { return AnimationMode; }
	bool SetAnimInstanceClass(UClass* InstanceClass, FString& OutError); // UAnimInstance 파생만 허용
	UAnimInstance* GetAnimInstance() const { return AnimInstance; }
	// 인스턴스가 아직 없으면 지금 만든다 (에디터 월드처럼 Tick이 돌지 않아도 설정을 편집할 수 있게).
	// 자산이나 클래스가 지정되지 않아 만들 수 없으면 nullptr.
	UAnimInstance* GetOrCreateAnimInstance();
	UAnimSingleNodeInstance* GetSingleNodeInstance() const; // SingleNode 모드가 아니면 nullptr

	// ---- SingleNode 재생 제어 (CustomInstance 모드에서는 실패/무시) ----
	bool SetAnimation(UAnimationAsset* Asset, FString& OutError);
	bool PlayAnimation(UAnimationAsset* Asset, bool bInLooping, FString& OutError);
	void Play(bool bInLooping);  // 현재 시각에서 재개
	void Stop();                 // 일시정지. 포즈·활성 NotifyState 유지
	void Restart();
	bool IsPlaying() const;
	bool HasFinished() const;
	void SetPosition(float Seconds); // 조용한 Seek
	float GetPosition() const;
	float GetAnimationLength() const;
	void SetPlayRate(float Rate);
	float GetPlayRate() const;
	void SetLooping(bool bInLooping);
	bool IsLooping() const;
	void SetBlendSpaceInput(float X);

	// ---- Root Motion 모드 (원본은 AnimInstance의 RootMotionMode) ----
	// 인스턴스가 있으면 인스턴스에, 없으면 저장된 인스턴스 설정에 적는다.
	// Custom 모드인데 클래스가 지정되지 않았으면 적을 곳이 없어 무시된다.
	void SetRootMotionMode(ERootMotionMode Mode);
	ERootMotionMode GetRootMotionMode() const;

	// ---- 포즈 틱 (언리얼의 TickPose / ShouldTickPose 구조) ----
	// 애니메이션 시간을 진행한다. 한 프레임에 한 번만 동작하고 두 번째 호출은 무시한다.
	// Update Rate에 따라 Update를 건너뛰며, 건너뛴 시간은 다음 Update에 더해진다.
	// bNeedsValidRootMotion: Root Motion으로 이동하는 Character가 true로 넘긴다. 이때는 건너뛰지 않는다.
	void TickPose(float DeltaTime, bool bNeedsValidRootMotion);
	// TickComponent가 스스로 TickPose를 불러야 하는가. 이번 프레임에 이미 돌았거나 소유자 전용이면 false.
	virtual bool ShouldTickPose() const;
	bool PoseTickedThisFrame() const;
	// true면 TickComponent는 TickPose를 부르지 않고, 소유자(Character/Viewer)가 직접 부른다.
	void SetOnlyAllowAutonomousTickPose(bool bOnly) { bOnlyAllowAutonomousTickPose = bOnly; }
	bool IsOnlyAllowAutonomousTickPose() const { return bOnlyAllowAutonomousTickPose; }

	// Evaluate → SetEvaluatedLocalPose를 지금 바로 수행한다. Evaluation Rate와 무관하며 여러 번 호출해도 안전하다.
	void RefreshAnimationPose();
	// 마지막 소비 이후 쌓인 Root Motion을 돌려주고 비운다 (RootMotionFromEverything 모드에서만 쌓인다).
	// Character는 SetOnlyAllowAutonomousTickPose(true)로 직접 TickPose한 뒤 이것으로 꺼내 이동에 쓴다.
	FRootMotionMovementParams ConsumeRootMotion();
	void HandleAnimNotify(const FAnimNotifyContext& Context); // Owner->HandleAnimNotify로 전달

	// ---- Update Rate 최적화 (언리얼의 URO) ----
	void SetUpdateRateOptimizationsEnabled(bool bEnabled);
	bool IsUpdateRateOptimizationsEnabled() const { return bEnableUpdateRateOptimizations; }
	// UpdateRate N: N프레임마다 Update, EvaluationRate N: N프레임마다 Evaluate (UpdateRate의 배수로 맞춰진다)
	void SetAnimUpdateRates(int32 InUpdateRate, int32 InEvaluationRate);
	void SetInterpolateSkippedFrames(bool bInterpolate);
	const FAnimUpdateRateParameters& GetAnimUpdateRateParams() const { return AnimUpdateRateParams; }

	void PostEditChangeProperty(const FProperty& Property) override;

	using Super::Serialize;
	virtual void Serialize(FStructuredArchive::FRecord Record) override;

protected:
	void RefreshBoneTransforms() override;
	void OnSkeletalMeshChanged() override;

private:
	// 메시 → 자산 → 설정 → 인스턴스 순으로 재초기화한다.
	bool InitializeAnimInstance(FString& OutError);
	// Uninitialize → Notify End 전달 → 참조 해제 → 객체 정리
	void ClearAnimInstance();
	void ApplySettingsToInstance();
	// 설정 변경·메시 교체·로드/복제 후 첫 사용 시점에 인스턴스를 (재)생성한다.
	void EnsureAnimInstance();

	// ---- 인스턴스 설정 보관 ----
	// AnimInstance는 메시·자산·모드가 바뀔 때마다 다시 만들어지므로, 인스턴스의 UPROPERTY 값을
	// 컴포넌트가 대신 들고 있다가 새 인스턴스에 되돌려 넣고, 씬 파일에도 함께 저장한다.
	// 현재 AnimationMode/AnimInstanceClassName에 맞는 빈 인스턴스 객체 (초기화 전). 만들 수 없으면 nullptr.
	UAnimInstance* CreateAnimInstanceObject(FString* OutError = nullptr) const;
	// 인스턴스의 UPROPERTY 값을 보관한다 / 보관한 값을 같은 클래스의 인스턴스에 넣는다.
	void StoreInstanceSettings(UAnimInstance& Instance);
	void RestoreInstanceSettings(UAnimInstance& Instance) const;
	// 씬 파일의 "AnimInstanceSettings" 필드를 읽고 쓴다. 예전 bEnableRootMotion도 여기서 옮긴다.
	void SerializeInstanceSettings(FStructuredArchive::FRecord Record);

	// 메시가 스스로 Tick했을 때 Root Motion을 소유 액터에 직접 적용해야 하는가
	// (RootMotionFromEverything + 게임 월드. 언리얼의 Character가 아닌 액터 경로).
	bool ShouldApplyRootMotionToOwner() const;
	// Mesh Component 로컬 이동량을 월드로 바꿔 소유 액터의 루트에 적용한다. 충돌 처리는 하지 않는다.
	void ApplyRootMotionToOwner(const FRootMotionMovementParams& Motion);

	// AnimInstance Update. TickPose가 건너뛰지 않기로 한 프레임에만 부른다.
	void TickAnimation(float DeltaTime);
	// 이번 프레임의 포즈를 정한다: Evaluate하거나, 건너뛰는 프레임이면 보간/유지한다.
	void RefreshPoseForFrame();
	// UPROPERTY 설정을 AnimUpdateRateParams에 반영한다.
	// 최적화가 꺼져 있으면 Rate 1/1로 넣어 매 프레임 Update/Evaluate하게 한다.
	void ApplyUpdateRateSettings();

	TArray<FTransform> BoneSpaceTransforms;
	TArray<FAnimBoneTransform> EvaluatedLocalTransforms;
	// 보간을 켰을 때 마지막으로 Evaluate한 포즈. 건너뛰는 프레임에 이 포즈 쪽으로 다가간다.
	FLocalPose CachedEvaluatedPose;

	// ---- 영속 설정 (컴포넌트가 원본) ----
	UPROPERTY(EditAnywhere)
	EAnimationMode AnimationMode = EAnimationMode::AnimationSingleNode;
	UPROPERTY(EditAnywhere)
	UAnimationAsset* AnimationAsset = nullptr;
	// TODO(임시): PIE에서 BlendSpace를 테스트하기 위한 입력. 게임 코드가 SetBlendSpaceInput을 부르면 덮어쓴다.
	UPROPERTY(EditAnywhere)
	float BlendSpaceInput = 0.0f;
	UPROPERTY(EditAnywhere)
	FString AnimInstanceClassName; // UClass*는 경로 직렬화 대상이 아니므로 이름으로 저장
	UPROPERTY(EditAnywhere)
	float PlayRate = 1.0f;
	UPROPERTY(EditAnywhere)
	bool bLooping = true;
	UPROPERTY(EditAnywhere)
	bool bAutoPlay = true;
	// 폐기됨: 예전 씬 파일을 읽기 위해서만 남겨 둔다 (패널에 노출하지 않는다).
	// 로드 시 true였다면 인스턴스 설정의 RootMotionMode=IgnoreRootMotion으로 옮기고 false로 되돌린다.
	UPROPERTY()
	bool bEnableRootMotion = false;

	// Update Rate 최적화. 꺼져 있으면 아래 Rate와 무관하게 매 프레임 Update/Evaluate한다.
	UPROPERTY(EditAnywhere)
	bool bEnableUpdateRateOptimizations = false;
	UPROPERTY(EditAnywhere)
	int32 AnimUpdateRate = 1;
	UPROPERTY(EditAnywhere)
	int32 AnimEvaluationRate = 1;
	UPROPERTY(EditAnywhere)
	bool bInterpolateSkippedFrames = false;

	// ---- 실행 상태 (저장하지 않음) ----
	// 컴포넌트 소유. 애니메이션이 지정된 경우에만 존재하며(SingleNode 자산 또는 Custom 클래스),
	// 없으면 컴포넌트는 포즈를 건드리지 않는다(바인드/수동 편집/Viewer 직접 포즈 유지).
	UAnimInstance* AnimInstance = nullptr;
	FAnimUpdateRateParameters AnimUpdateRateParams;
	uint64 LastPoseTickFrame = 0;                         // 마지막으로 TickPose가 돈 월드 프레임 (0 = 아직 없음)
	uint32 UpdateRateShift = 0;                           // 컴포넌트마다 다른 프레임에 Update하도록 어긋내는 값
	bool bOnlyAllowAutonomousTickPose = false;
	bool bPoseRefreshPending = false;                     // TickPose 후 아직 포즈를 갱신하지 않음
	bool bAnimInstanceDirty = true;                      // 다음 사용 시 재생성 필요
	const USkeletalMesh* AnimInstanceMesh = nullptr;      // 인스턴스를 만들 때의 메시

	// 보관 중인 인스턴스 설정 (인스턴스 UPROPERTY를 JSON으로 쓴 바이트). 클래스가 같을 때만 되돌려 넣는다.
	// 씬 파일에는 이 바이트가 아니라 "AnimInstanceSettings" 필드에 프로퍼티 이름으로 저장한다.
	TArray<uint8> StoredInstanceSettings;
	FString StoredInstanceClassName;
};
