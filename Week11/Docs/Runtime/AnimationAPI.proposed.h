#pragma once

// 팀 합의용 선언 명세입니다. Source에 포함하거나 빌드 입력으로 사용하지 않습니다.
// 실제 구현 시 파일을 분리하고 UCLASS/UENUM/GENERATED_BODY 및 generated.h를 추가합니다.
// 저장 멤버, 생성 코드, 내부 구현은 생략했습니다. 동작 계약은 AnimationAPI.md를 따릅니다.

#include "Asset/RenderAsset.h"
#include "Containers/Array.h"
#include "Core/NameTypes.h"
#include "Math/Transform.h"

class USkeleton;
class USkeletalMesh;
class USkeletalMeshComponent;
class UAnimInstance;
class UAnimSequence;
class APawn;
struct FAnimNode_Base;

// A/B 공통: 기존 FTransform은 Euler 회전이므로 평가 경로에서는 별도 타입을 사용합니다.
struct FAnimBoneTransform
{
    FVector Translation = FVector::ZeroVector;
    FQuat Rotation = FQuat::Identity();
    FVector Scale3D = FVector::OneVector;

    FMatrix ToMatrix() const;
    static FAnimBoneTransform FromTransform(const FTransform& Transform);
};

struct FLocalPose
{
    const USkeleton* Skeleton = nullptr; // 비소유 참조
    TArray<FAnimBoneTransform> LocalTransforms;

    void ResetToRefPose(const USkeleton& InSkeleton);
    bool IsValidFor(const USkeleton& InSkeleton) const;
};

struct FMeshBoneInfo
{
    FString Name; // 기존 FBoneInfo와 동일하게 대소문자를 구분합니다.
    int32 ParentIndex = -1;
};

struct FReferenceSkeleton
{
    TArray<FMeshBoneInfo> BoneInfo;
    TArray<FAnimBoneTransform> RefBonePose;

    int32 FindBoneIndex(const FString& Name) const;
    bool Validate(FString& OutError) const;
};

// A: 현재 AssetManager/JSON 자산 참조와 연결하기 위한 프로젝트 한정 상속입니다.
class USkeleton : public URenderAsset
{
public:
    const FReferenceSkeleton& GetReferenceSkeleton() const;
    bool Build(const USkeletalMesh& Mesh, FString& OutError);
    bool IsCompatible(const USkeletalMesh& Mesh, FString& OutError) const;
};

class UAnimationAsset : public URenderAsset
{
public:
    USkeleton* GetSkeleton() const;
    bool SetSkeleton(USkeleton* InSkeleton, FString& OutError);
};

struct FFrameRate
{
    int32 Numerator = 30;
    int32 Denominator = 1;
};

enum class EAnimationMode : uint8 { AnimationSingleNode, AnimationCustomInstance };
enum class EAnimationTickMode : uint8 { Automatic, External };

// FFbxImporter의 추가 API가 받는 옵션입니다. SDK 타입을 포함하지 않습니다.
struct FFbxAnimationImportOptions
{
    USkeleton* TargetSkeleton = nullptr;
    FFrameRate BakeRate;
};

struct FRawAnimSequenceTrack
{
    TArray<FVector> PosKeys;
    TArray<FQuat> RotKeys;
    TArray<FVector> ScaleKeys;
};

struct FBoneAnimationTrack
{
    FString Name;
    int32 BoneIndex = -1;
    FRawAnimSequenceTrack InternalTrack;
};

struct FAnimSequenceData
{
    float PlayLength = 0.0f;
    FFrameRate FrameRate;
    TArray<float> SampleTimes;
    TArray<FBoneAnimationTrack> BoneAnimationTracks;
};

class UAnimDataModel : public UObject
{
public:
    float GetPlayLength() const;
    FFrameRate GetFrameRate() const;
    int32 GetNumberOfFrames() const; // 시간 구간 수 = Max(NumberOfKeys - 1, 0)
    int32 GetNumberOfKeys() const;   // SampleTimes.Num()

    const TArray<float>& GetSampleTimes() const;
    const TArray<FBoneAnimationTrack>& GetBoneAnimationTracks() const;
    bool SetData(const FAnimSequenceData& Data, const USkeleton& Skeleton, FString& OutError);
};

// D가 스키마를 주도하고 A가 베이크 저장을 구현합니다.
struct FAnimNotifyEvent
{
    uint32 EventId = 0; // 클립 내 유일한 저장 ID. 0은 미할당입니다.
    FName NotifyName;
    float TriggerTime = 0.0f;
    float Duration = 0.0f;
};

struct FAnimExtractContext
{
    float CurrentTime = 0.0f;
    bool bExtractRootMotion = false; // true면 포즈에 Root Lock을 적용합니다.
};

class UAnimSequenceBase : public UAnimationAsset
{
public:
    float GetPlayLength() const;
    const UAnimDataModel* GetDataModel() const;
    const TArray<FAnimNotifyEvent>& GetNotifies() const;

    bool AddNotify(const FAnimNotifyEvent& Event, uint32& OutId, FString& OutError);
    bool UpdateNotify(uint32 EventId, const FAnimNotifyEvent& Event, FString& OutError);
    bool RemoveNotify(uint32 EventId);

    virtual bool GetAnimationPose(
        FLocalPose& OutPose, const FAnimExtractContext& Context) const = 0;
};

class UAnimSequence : public UAnimSequenceBase
{
public:
    bool SetData(const FAnimSequenceData& Data, FString& OutError);
    bool GetAnimationPose(FLocalPose& OutPose, const FAnimExtractContext& Context) const override;

    // 반복 처리 없이 원본 루트 트랙을 샘플링합니다.
    // Root Lock 적용 여부와 관계없이 원본 값을 반환합니다.
    bool SampleRootTransform(float Time, FAnimBoneTransform& OutRoot) const;
};

// B: 같은 Skeleton의 Sequence만 샘플에 등록합니다.
struct FBlendSample
{
    UAnimSequence* Animation = nullptr;
    FVector SampleValue = FVector::ZeroVector; // 1D에서는 X만 사용합니다.
};

class UBlendSpace : public UAnimationAsset
{
public:
    const TArray<FBlendSample>& GetBlendSamples() const;
};

class UBlendSpace1D : public UBlendSpace
{
public:
    bool AddSample(UAnimSequence* Animation, const FVector& Value, FString& OutError);
    bool Validate(FString& OutError) const;
};

// B/D 공통: 클립 끝에서 잘라 실제 이동 순서대로 전달합니다.
enum class EAnimPlaybackDirection : uint8 { Forward, Reverse };
enum class EAnimPlaybackChange : uint8 { Advance, Restart, Seek, Interrupted };

struct FAnimPlaybackSegment
{
    float StartTime = 0.0f;
    float EndTime = 0.0f;
    float ElapsedSeconds = 0.0f; // 해당 구간의 실제 경과 시간, 음수 금지
    int64 LoopIndex = 0;
    EAnimPlaybackDirection Direction = EAnimPlaybackDirection::Forward;
    bool bIncludeStart = false; // 재생 진입/루프 진입에서만 true
};

struct FAnimPlaybackRecord
{
    uint64 UpdateId = 0;
    uint64 PlaybackId = 0; // AnimInstance 안에서 재시작마다 새로 발급
    const UAnimSequence* Sequence = nullptr;
    EAnimPlaybackChange Change = EAnimPlaybackChange::Advance;
    float PreviousTime = 0.0f;
    float CurrentTime = 0.0f;
    float Weight = 1.0f;
    int32 LoopCrossings = 0;
    bool bGenerateNotifies = true;
    TArray<FAnimPlaybackSegment> Segments;
};

struct FRootMotionMovementParams
{
    bool bHasRootMotion = false;
    FVector Translation = FVector::ZeroVector;
    FQuat Rotation = FQuat::Identity();
};

struct FAnimationUpdateContext
{
    UAnimInstance* AnimInstance = nullptr;
    float DeltaSeconds = 0.0f;
    float FinalBlendWeight = 1.0f;
    uint64 UpdateId = 0;
    bool bGenerateNotifies = true;
    bool bExtractRootMotion = false;
};

struct FPoseContext
{
    UAnimInstance* AnimInstance = nullptr;
    FLocalPose Pose;

    void ResetToRefPose();
};

// B: 게임 스레드 전용입니다. AnyThread라는 이름은 붙이지 않습니다.
struct FAnimNode_Base
{
    virtual ~FAnimNode_Base() = default;
    virtual void Initialize(UAnimInstance& Instance);
    virtual void Reset();
    virtual void Update(const FAnimationUpdateContext& Context) = 0;
    virtual void Evaluate(FPoseContext& Output) = 0;
};

struct FPoseLink
{
    FAnimNode_Base* LinkedNode = nullptr; // AnimInstance 소유 노드에 대한 비소유 참조

    void Initialize(UAnimInstance& Instance);
    void Reset();
    void Update(const FAnimationUpdateContext& Context);
    void Evaluate(FPoseContext& Output); // 미연결 시 바인드 포즈
};

struct FAnimNode_AssetPlayerBase : public FAnimNode_Base
{
    float PlayRate = 1.0f;
    bool bLooping = true;
    bool bPlaying = true;

    virtual float GetCurrentAssetTime() const = 0;
    virtual float GetCurrentAssetLength() const = 0;
    virtual bool HasFinished() const = 0;
    virtual void SetPosition(float Time) = 0; // 조용한 Seek
};

struct FAnimNode_SequencePlayer : public FAnimNode_AssetPlayerBase
{
    UAnimSequence* Sequence = nullptr;

    void Reset() override;
    void Update(const FAnimationUpdateContext& Context) override;
    void Evaluate(FPoseContext& Output) override;

    float GetCurrentAssetTime() const override;
    float GetCurrentAssetLength() const override;
    bool HasFinished() const override;
    void SetPosition(float Time) override;
};

struct FAnimNode_TwoWayBlend : public FAnimNode_Base
{
    FPoseLink A;
    FPoseLink B;
    float Alpha = 0.0f;

    void Initialize(UAnimInstance& Instance) override;
    void Reset() override;
    void Update(const FAnimationUpdateContext& Context) override;
    void Evaluate(FPoseContext& Output) override;
};

struct FAnimNode_BlendSpacePlayer : public FAnimNode_AssetPlayerBase
{
    UBlendSpace1D* BlendSpace = nullptr;
    float X = 0.0f;

    void Reset() override;
    void Update(const FAnimationUpdateContext& Context) override;
    void Evaluate(FPoseContext& Output) override;

    float GetCurrentAssetTime() const override;
    float GetCurrentAssetLength() const override;
    bool HasFinished() const override;
    void SetPosition(float Time) override;
};

class FAnimationRuntime
{
public:
    // Alpha=0은 A, Alpha=1은 B입니다. Skeleton 불일치는 실패합니다.
    static bool BlendTwoPosesTogether(
        const FLocalPose& A, const FLocalPose& B, float Alpha, FLocalPose& OutPose);
};

// D: 이벤트 사본을 전달하므로 콜백 중 Notify 배열 변경에도 참조가 무효화되지 않습니다.
enum class EAnimNotifyPhase : uint8 { Trigger, Begin, Tick, End };

struct FAnimNotifyContext
{
    FAnimNotifyEvent Event;
    const UAnimSequence* Sequence = nullptr;
    uint64 UpdateId = 0;
    uint64 PlaybackId = 0;
    EAnimNotifyPhase Phase = EAnimNotifyPhase::Trigger;
    EAnimPlaybackDirection Direction = EAnimPlaybackDirection::Forward;
    float DeltaSeconds = 0.0f; // State Tick의 실제 겹친 시간
    bool bInterrupted = false;
};

class FAnimNotifyQueue
{
public:
    void Process(const FAnimPlaybackRecord& Record);
    void Interrupt(uint64 PlaybackId, uint64 UpdateId);
    void InterruptAll(uint64 UpdateId);
    void Dispatch(USkeletalMeshComponent& Component); // 전달한 큐는 비웁니다.
};

// B: Update/소비/이벤트 전달은 한 번, Evaluate는 여러 번 호출할 수 있습니다.
class UAnimInstance : public UObject
{
public:
    bool InitializeAnimation(USkeletalMeshComponent& Component, FString& OutError);
    void UninitializeAnimation();
    void UpdateAnimation(float DeltaSeconds, uint64 UpdateId);
    void EvaluateAnimation(FPoseContext& Output);

    virtual void NativeInitializeAnimation();
    virtual void NativeUpdateAnimation(float DeltaSeconds);
    virtual void NativeUninitializeAnimation();

    USkeletalMeshComponent* GetSkelMeshComponent() const;
    APawn* TryGetPawnOwner() const;
    const USkeleton* GetSkeleton() const;

    uint64 AllocatePlaybackId();
    void RecordPlayback(const FAnimPlaybackRecord& Record);
    void InterruptPlayback(uint64 PlaybackId);
    void AccumulateRootMotion(const FRootMotionMovementParams& Delta, float Weight);

    const TArray<FAnimPlaybackRecord>& GetPlaybackRecords() const;
    FRootMotionMovementParams ConsumeExtractedRootMotion(uint64 UpdateId);
    void TriggerAnimNotifies(uint64 UpdateId);

protected:
    FAnimNode_Base* RootNode = nullptr;
};

class UAnimSingleNodeInstance : public UAnimInstance
{
public:
    bool SetAnimationAsset(UAnimationAsset* Asset, FString& OutError);
    void SetPlaying(bool bPlaying);
    void SetLooping(bool bLooping);
    void SetPlayRate(float PlayRate);
    void SetPosition(float Time);
    void Restart();
    void SetBlendSpaceInput(float X);

    bool IsPlaying() const;
    bool IsLooping() const;
    bool HasFinished() const;
    float GetPlayRate() const;
    float GetCurrentTime() const;
    float GetLength() const;
};

// C: 상태 이름을 고정된 열거형 대신 C++/Lua 공통 이름으로 다룹니다.
struct FAnimNode_StateMachine : public FAnimNode_Base
{
    bool AddState(FName StateName, FAnimNode_Base& Node);
    bool SetState(FName StateName, float BlendSeconds, bool bRestart = true);
    FName GetCurrentState() const;
    bool IsCurrentStateFinished() const;

    void Initialize(UAnimInstance& Instance) override;
    void Reset() override;
    void Update(const FAnimationUpdateContext& Context) override;
    void Evaluate(FPoseContext& Output) override;
};

struct FCharacterAnimInput
{
    float Speed = 0.0f; // cm/s, 실제 수평 속력
    float VerticalSpeed = 0.0f;
    bool bIsGrounded = true;
};

// C: Lua에도 아래 상태/입력 API만 노출하고 평가기 소유권은 넘기지 않습니다.
class UCharacterAnimInstance : public UAnimInstance
{
public:
    void SetCharacterInput(const FCharacterAnimInput& Input);
    const FCharacterAnimInput& GetCharacterInput() const;
    void RequestAttack();
    void RequestHit();
    void RequestJump();

    bool SetState(FName Name, float BlendSeconds, bool bRestart = true);
    FName GetCurrentState() const;
    bool IsCurrentStateFinished() const;

    void NativeInitializeAnimation() override;
    void NativeUpdateAnimation(float DeltaSeconds) override;
};

// A: 런타임에 FBX SDK를 요구하지 않는 자산 저장 계층입니다.
class FAnimationAssetIO
{
public:
    static bool LoadSkeleton(const FString& Path, USkeleton& OutAsset, FString& OutError);
    static bool SaveSkeleton(const FString& Path, const USkeleton& Asset, FString& OutError);
    static bool LoadSequence(const FString& Path, UAnimSequence& OutAsset, FString& OutError);
    static bool SaveSequence(const FString& Path, const UAnimSequence& Asset, FString& OutError);
    static bool LoadBlendSpace(const FString& Path, UBlendSpace1D& OutAsset, FString& OutError);
    static bool SaveBlendSpace(const FString& Path, const UBlendSpace1D& Asset, FString& OutError);
};

// 아래 선언들은 기존 클래스에 추가할 멤버 목록이며 별도 클래스가 아닙니다.
/*
// USkeletalMesh (A 주도)
USkeleton* GetSkeleton() const;
bool SetSkeleton(USkeleton* Skeleton, FString& OutError);

// USkeletalMeshComponent (B 주도)
bool SetAnimationMode(EAnimationMode Mode, FString& OutError);
bool SetAnimInstanceClass(UClass* InstanceClass, FString& OutError);
UAnimInstance* GetAnimInstance() const;
UAnimSingleNodeInstance* GetSingleNodeInstance() const;

bool SetAnimation(UAnimationAsset* Asset, FString& OutError);
bool PlayAnimation(UAnimationAsset* Asset, bool bLooping, FString& OutError);
void Play(bool bLooping);
void Stop();
void Restart();
bool IsPlaying() const;
bool HasFinished() const;
void SetPosition(float Seconds);
float GetPosition() const;
float GetAnimationLength() const;
void SetPlayRate(float Rate);
float GetPlayRate() const;
void SetLooping(bool bLooping);
bool IsLooping() const;
void SetBlendSpaceInput(float X);
void SetRootMotionEnabled(bool bEnabled);
bool IsRootMotionEnabled() const;

// C의 Character와 D의 Viewer 모두 같은 경로를 사용합니다.
void SetAnimationTickMode(EAnimationTickMode Mode);
void TickAnimation(float DeltaSeconds, uint64 UpdateId);
void RefreshAnimationPose();
FRootMotionMovementParams ConsumeRootMotion(uint64 UpdateId);
void DispatchAnimNotifies(uint64 UpdateId);
void HandleAnimNotify(const FAnimNotifyContext& Context);

// AActor (C/D 합의 후 C가 추가)
virtual void HandleAnimNotify(const FAnimNotifyContext& Context);

// FFbxImporter (A, Editor 전용)
bool ReadAnimationData(const FFbxAnimationImportOptions& Options,
    TArray<FAnimSequenceData>& OutClips, TArray<FString>& OutClipNames,
    TArray<FString>& OutWarnings, FString& OutError);

// UAssetManager (A): 기존 GetAssetByPath<T>/FindLoadedAsset/RegisterAsset 재사용
// EAssetType에 Skeleton, AnimSequence, BlendSpace1D를 추가합니다.
*/
