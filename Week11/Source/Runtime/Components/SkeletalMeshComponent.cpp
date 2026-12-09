#include "EnginePCH.h"
#include "SkeletalMeshComponent.h"
#include "Serialization/MathSerialization.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimNotifies/AnimNotifyReceiver.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/AnimationRuntime.h"
#include "Engine/World.h"
#include "UObject/Property.h"
#include "UObject/UObjectGlobals.h"
#include "UObject/UObjectHash.h"
#include "GameFramework/Actor.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/Formatter/JsonArchiveOutputFormatter.h"
#include "Serialization/Formatter/JsonArchiveInputFormatter.h"

const TArray<FMeshBoneInfo>& USkeletalMeshComponent::GetBones() const
{
    static const TArray<FMeshBoneInfo> Empty{};
    return GetSkeletalMesh() ? GetSkeletalMesh()->GetReferenceSkeleton().BoneInfo : Empty;
}

int32 USkeletalMeshComponent::FindBoneIndex(const FString& Name) const
{
    return GetSkeletalMesh() ? GetSkeletalMesh()->FindBoneIndex(Name) : -1;
}

FTransform USkeletalMeshComponent::GetBoneLocalTransform(int32 BoneIndex) const
{
    if (BoneIndex < 0 || BoneIndex >= BoneSpaceTransforms.Num()) return FTransform();
    if (!EvaluatedLocalTransforms.IsEmpty())
    {
        const FAnimBoneTransform& Pose = EvaluatedLocalTransforms[BoneIndex];
        return FTransform(Pose.Rotation.ToFRotator(), Pose.Translation, Pose.Scale3D);
    }
    return BoneSpaceTransforms[BoneIndex];
}

void USkeletalMeshComponent::SetBoneLocalTransform(int32 BoneIndex, const FTransform& Local)
{
    if (BoneIndex < 0 || BoneIndex >= BoneSpaceTransforms.Num()) return;
    ClearEvaluatedLocalPose();
    BoneSpaceTransforms[BoneIndex] = Local;
    MarkBoneTransformsDirty();
}

FMatrix USkeletalMeshComponent::GetBoneComponentMatrix(int32 BoneIndex) const
{
    if (BoneIndex < 0 || BoneIndex >= ComponentSpaceTransforms.Num()) return FMatrix::Identity;
    return ComponentSpaceTransforms[BoneIndex];
}

FMatrix USkeletalMeshComponent::GetBoneWorldMatrix(int32 BoneIndex) const
{
    return GetBoneComponentMatrix(BoneIndex) * GetWorldMatrix();
}

void USkeletalMeshComponent::ResetPose()
{
    OnSkeletalMeshChanged();
    MarkBoneTransformsDirty();
}

void USkeletalMeshComponent::RefreshBoneTransformsNow()
{
    UpdateBoneTransformsNow();
}

bool USkeletalMeshComponent::SetEvaluatedLocalPose(const FLocalPose& Pose)
{
    const USkeleton* Skeleton = GetSkeletalMesh() ? GetSkeletalMesh()->GetSkeleton() : nullptr;
    if (!Skeleton || !Pose.Skeleton || Pose.LocalTransforms.Num() != GetBones().Num() ||
        (Pose.Skeleton != Skeleton && !Pose.IsValidFor(*Skeleton)))
    {
        return false;
    }

    EvaluatedLocalTransforms = Pose.LocalTransforms;
    MarkBoneTransformsDirty();
    return true;
}

void USkeletalMeshComponent::ClearEvaluatedLocalPose()
{
    if (EvaluatedLocalTransforms.IsEmpty()) return;
    EvaluatedLocalTransforms.Reset();
    MarkBoneTransformsDirty();
}

void USkeletalMeshComponent::RefreshBoneTransforms()
{
    const TArray<FMeshBoneInfo>& Bones = GetBones();
    if (BoneSpaceTransforms.Num() != Bones.Num())
        OnSkeletalMeshChanged();

    ComponentSpaceTransforms.SetNum(Bones.Num());
    for (int i = 0; i < Bones.Num(); ++i)
    {
        // 평가한 Quaternion 포즈는 Euler 변환 없이 스키닝 행렬로 누적합니다.
        const FMatrix Local = EvaluatedLocalTransforms.IsEmpty()
            ? BoneSpaceTransforms[i].GetLocalMatrix()
            : EvaluatedLocalTransforms[i].ToMatrix();
        const int32 Parent = Bones[i].ParentIndex;
        ComponentSpaceTransforms[i] = Parent < 0 ? Local : Local * ComponentSpaceTransforms[Parent];
    }
}

void USkeletalMeshComponent::Serialize(FStructuredArchive::FRecord Record)
{
    Super::Serialize(Record);   // 메시를 먼저 정해서 포즈를 바인드 포즈로 초기화한다

    FArchive& Ar = Record.GetUnderlyingArchive();
    int32 Num = Ar.IsSaving() ? BoneSpaceTransforms.Num() : 0;
    FStructuredArchive::FArray PoseArray = Record.EnterArray("BonePose", Num);

    for (int32 I = 0; I < Num; ++I)
    {
        FStructuredArchive::FRecord BoneRecord = PoseArray.EnterElement().EnterRecord();
        FString Name = Ar.IsSaving() ? GetBones()[I].Name : FString();
        FTransform Local = Ar.IsSaving() ? BoneSpaceTransforms[I] : FTransform();
        BoneRecord << SA_VALUE("Name", Name) << SA_VALUE("Local", Local);

        if (Ar.IsLoading())
        {
            // 메시의 본 순서가 바뀌어도 맞도록 이름으로 찾는다
            const int32 Index = FindBoneIndex(Name);
            if (Index >= 0)
                BoneSpaceTransforms[Index] = Local;
        }
    }

    // AnimInstance의 UPROPERTY(RootMotionMode 등). 클래스를 정하는 AnimationMode/AnimInstanceClassName은 Super가 이미 읽었다.
    SerializeInstanceSettings(Record);

    if (Ar.IsLoading())
    {
        RefreshBoneTransformsNow();   // 에디터 월드에서 Tick이 안 돌아도 포즈가 바로 반영된다

        // 애니메이션 설정(AnimationMode 포함 UPROPERTY)은 Super가 읽었다. 다음 사용 시 인스턴스를 다시 만든다.
        bAnimInstanceDirty = true;
    }
}

// ===================== 인스턴스 설정 보관 =====================

UAnimInstance* USkeletalMeshComponent::CreateAnimInstanceObject(FString* OutError) const
{
    UObject* Outer = const_cast<USkeletalMeshComponent*>(this);
    if (AnimationMode == EAnimationMode::AnimationSingleNode)
        return NewObject<UAnimSingleNodeInstance>(Outer);

    if (AnimInstanceClassName.empty())
        return nullptr;   // 클래스 미지정

    UClass* InstanceClass = FindClass(AnimInstanceClassName);
    if (!InstanceClass || !InstanceClass->IsChildOf(UAnimInstance::StaticClass()))
    {
        if (OutError)
            *OutError = "SkeletalMeshComponent: AnimInstance 클래스를 찾을 수 없습니다: " + AnimInstanceClassName;
        return nullptr;
    }
    return NewObject<UAnimInstance>(Outer, InstanceClass);
}

void USkeletalMeshComponent::StoreInstanceSettings(UAnimInstance& Instance)
{
    StoredInstanceSettings.Reset();
    StoredInstanceClassName = Instance.GetClass()->Name;

    FMemoryWriter Writer(StoredInstanceSettings);
    Writer.SetIsPersistent(true);   // Transient(실행 상태)는 보관하지 않는다
    {
        // 선언 순서 = 소멸 역순: Ar(Close) → Formatter(dump → Writer)
        FJsonArchiveOutputFormatter Formatter(Writer);
        FStructuredArchive Ar(Formatter);
        Instance.GetClass()->SerializeTaggedProperties(Ar.Open(), &Instance);
        Ar.Close();
    }
    if (Writer.IsError())
    {
        StoredInstanceSettings.Reset();
        StoredInstanceClassName.clear();
    }
}

void USkeletalMeshComponent::RestoreInstanceSettings(UAnimInstance& Instance) const
{
    // 다른 클래스의 설정은 넣지 않는다. 새 클래스는 자기 기본값으로 시작한다.
    if (StoredInstanceSettings.IsEmpty() || StoredInstanceClassName != Instance.GetClass()->Name)
        return;

    FMemoryReader Reader(StoredInstanceSettings, true);
    FJsonArchiveInputFormatter Formatter(Reader);
    if (Reader.IsError())
        return;

    FStructuredArchive Ar(Formatter);
    Instance.GetClass()->SerializeTaggedProperties(Ar.Open(), &Instance);
    Ar.Close();
}

void USkeletalMeshComponent::SerializeInstanceSettings(FStructuredArchive::FRecord Record)
{
    FArchive& Ar = Record.GetUnderlyingArchive();

    if (Ar.IsSaving())
    {
        // 살아 있는 인스턴스가 원본이다. 없으면 보관해 둔 값을 임시 객체에 풀어서 쓴다.
        UAnimInstance* Source = AnimInstance;
        UAnimInstance* Temporary = nullptr;
        if (!Source && !StoredInstanceSettings.IsEmpty())
        {
            Temporary = CreateAnimInstanceObject();
            if (Temporary && Temporary->GetClass()->Name == StoredInstanceClassName)
            {
                RestoreInstanceSettings(*Temporary);
                Source = Temporary;
            }
        }

        TOptional<FStructuredArchive::FSlot> Field = Record.TryEnterField("AnimInstanceSettings", Source != nullptr);
        if (Field.IsSet())
        {
            FStructuredArchive::FRecord Settings = Field.GetValue().EnterRecord();
            FString ClassName = Source->GetClass()->Name;
            Settings << SA_VALUE("Class", ClassName);
            Source->GetClass()->SerializeTaggedProperties(Settings.EnterField("Properties"), Source);
        }
        delete Temporary;
        return;
    }

    // ---- 로드 ----
    // 살아 있는 인스턴스는 곧 다시 만들어진다. 지금 정리해야 읽은 값이 옛 인스턴스 값으로 덮이지 않는다.
    ClearAnimInstance();
    StoredInstanceSettings.Reset();
    StoredInstanceClassName.clear();

    TOptional<FStructuredArchive::FSlot> Field = Record.TryEnterField("AnimInstanceSettings", false);
    if (Field.IsSet())
    {
        FStructuredArchive::FRecord Settings = Field.GetValue().EnterRecord();
        FString ClassName;
        Settings << SA_VALUE("Class", ClassName);

        // 저장할 때의 클래스로 읽는다. 사라진 클래스면 버리고 기본값으로 시작한다.
        UClass* InstanceClass = FindClass(ClassName);
        if (InstanceClass && InstanceClass->IsChildOf(UAnimInstance::StaticClass()))
        {
            UAnimInstance* Temporary = NewObject<UAnimInstance>(this, InstanceClass);
            InstanceClass->SerializeTaggedProperties(Settings.EnterField("Properties"), Temporary);
            StoreInstanceSettings(*Temporary);
            delete Temporary;
        }
        else
        {
            HTR_LOG(Warning, "SkeletalMeshComponent: 저장된 AnimInstance 클래스를 찾을 수 없어 설정을 버립니다: {}", ClassName);
        }
    }
    else if (bEnableRootMotion)
    {
        // 예전 파일: 컴포넌트의 bool만 있었다. 그때는 추출만 하고 이동량을 버렸으므로 Ignore로 옮긴다.
        if (UAnimInstance* Temporary = CreateAnimInstanceObject())
        {
            Temporary->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
            StoreInstanceSettings(*Temporary);
            delete Temporary;
        }
    }
    bEnableRootMotion = false;
}

void USkeletalMeshComponent::OnSkeletalMeshChanged()
{
    EvaluatedLocalTransforms.Reset();
    BoneSpaceTransforms.Reset();
    if (!GetSkeletalMesh()) return;

    // 기존 수동 포즈 편집 API에만 Euler 변환을 사용합니다.
    for (const FAnimBoneTransform& Pose : GetSkeletalMesh()->GetReferenceSkeleton().BonePose)
        BoneSpaceTransforms.Add(FTransform(Pose.Rotation.ToFRotator(), Pose.Translation, Pose.Scale3D));
}

// ===================== Animation (B) =====================

USkeletalMeshComponent::USkeletalMeshComponent()
{
    // 같은 Rate를 쓰는 컴포넌트들이 한 프레임에 몰려서 Update하지 않도록 순서대로 어긋낸다.
    static uint32 NextUpdateRateShift = 0;
    UpdateRateShift = NextUpdateRateShift++;
}

USkeletalMeshComponent::~USkeletalMeshComponent()
{
    ClearAnimInstance();
}

void USkeletalMeshComponent::TickComponent(float DeltaTime)
{
    // 애니메이션 포즈를 먼저 만들고, 부모 Tick이 더티 본을 한 번에 업로드한다.
    if (ShouldTickPose())
    {
        // 스스로 진행한 경우에는 Character 같은 소비자가 없다. 언리얼처럼 RootMotionFromEverything이면
        // 메시가 직접 소유 액터를 움직인다. 이때는 이동량이 프레임마다 필요하므로 Update를 건너뛰지 않는다.
        EnsureAnimInstance();
        const bool bDrivesOwner = ShouldApplyRootMotionToOwner();
        TickPose(DeltaTime, bDrivesOwner);

        // 이동량은 소비할 때까지 누적되므로 적용하지 않더라도 꺼내서 비운다.
        const FRootMotionMovementParams Motion = ConsumeRootMotion();
        if (bDrivesOwner)
            ApplyRootMotionToOwner(Motion);
    }

    if (bPoseRefreshPending)
        RefreshPoseForFrame();

    Super::TickComponent(DeltaTime);
    // Notify가 현재 프레임의 본 행렬을 사용할 수 있게 갱신 뒤에 전달함.
    if (AnimInstance)
    {
        AnimInstance->TriggerAnimNotifies();
    }
}

// ---- 인스턴스 ----

bool USkeletalMeshComponent::SetAnimationMode(EAnimationMode Mode, FString& OutError)
{
    OutError.clear();
    if (AnimationMode == Mode && AnimInstance && !bAnimInstanceDirty)
        return true;

    const EAnimationMode PreviousMode = AnimationMode;
    AnimationMode = Mode;
    if (!InitializeAnimInstance(OutError))
    {
        // 실패 시 기존 모드를 보존한다.
        AnimationMode = PreviousMode;
        FString Ignored;
        InitializeAnimInstance(Ignored);
        return false;
    }
    return true;
}

bool USkeletalMeshComponent::SetAnimInstanceClass(UClass* InstanceClass, FString& OutError)
{
    OutError.clear();
    if (InstanceClass && !InstanceClass->IsChildOf(UAnimInstance::StaticClass()))
    {
        OutError = "SetAnimInstanceClass: UAnimInstance 파생 클래스만 지정할 수 있습니다";
        return false;
    }

    AnimInstanceClassName = InstanceClass ? InstanceClass->Name : FString();
    if (AnimationMode == EAnimationMode::AnimationCustomInstance)
        return InitializeAnimInstance(OutError);
    return true;
}

UAnimSingleNodeInstance* USkeletalMeshComponent::GetSingleNodeInstance() const
{
    return AnimationMode == EAnimationMode::AnimationSingleNode
        ? static_cast<UAnimSingleNodeInstance*>(AnimInstance)
        : nullptr;
}

bool USkeletalMeshComponent::InitializeAnimInstance(FString& OutError)
{
    OutError.clear();
    ClearAnimInstance();
    bAnimInstanceDirty = false;
    AnimInstanceMesh = GetSkeletalMesh();

    // 메시가 없으면 재생할 포즈가 없으므로 인스턴스를 만들지 않는다.
    if (!GetSkeletalMesh())
        return true;

    // 자산 미지정(SingleNode): 인스턴스를 만들지 않아 바인드/수동/외부(Viewer) 포즈를 덮어쓰지 않는다.
    if (AnimationMode == EAnimationMode::AnimationSingleNode && !AnimationAsset)
        return true;

    UAnimInstance* NewInstance = CreateAnimInstanceObject(&OutError);
    if (!NewInstance)
        return OutError.empty();   // 클래스 미지정이면 바인드/수동 포즈 유지, 클래스를 못 찾았으면 실패

    if (AnimationMode == EAnimationMode::AnimationSingleNode)
    {
        // 노드 연결 전에 자산을 넣어 두면 NativeInitializeAnimation이 RootNode로 연결한다.
        if (!static_cast<UAnimSingleNodeInstance*>(NewInstance)->SetAnimationAsset(AnimationAsset, OutError))
        {
            delete NewInstance;
            return false;
        }
    }

    AnimInstance = NewInstance;
    ApplySettingsToInstance();

    if (!AnimInstance->InitializeAnimation(*this, OutError))
    {
        ClearAnimInstance();
        return false;
    }
    return true;
}

void USkeletalMeshComponent::ClearAnimInstance()
{
    if (!AnimInstance)
        return;

    UAnimInstance* PreviousInstance = AnimInstance;
    // 다음 인스턴스가 이어받도록 인스턴스 설정(RootMotionMode 등)을 보관한다.
    StoreInstanceSettings(*PreviousInstance);

    // 종료 알림을 전달하기 전에 컴포넌트에서 이전 인스턴스를 분리함.
    AnimInstance = nullptr;
    PreviousInstance->UninitializeAnimation();
    delete PreviousInstance;
    ClearEvaluatedLocalPose();

    // 이전 인스턴스의 보간 목표와 건너뛴 시간을 새 인스턴스로 넘기지 않는다.
    CachedEvaluatedPose = FLocalPose();
    AnimUpdateRateParams.ResetFrameState();
}

void USkeletalMeshComponent::ApplySettingsToInstance()
{
    if (!AnimInstance)
        return;

    // 인스턴스 자신의 설정(RootMotionMode 등)은 보관해 둔 값에서 되돌린다.
    RestoreInstanceSettings(*AnimInstance);
    if (UAnimSingleNodeInstance* Single = GetSingleNodeInstance())
    {
        Single->SetPlayRate(PlayRate);
        Single->SetLooping(bLooping);
        Single->SetPlaying(bAutoPlay);
        Single->SetBlendSpaceInput(BlendSpaceInput);
    }
}

void USkeletalMeshComponent::EnsureAnimInstance()
{
    if (!bAnimInstanceDirty && AnimInstanceMesh == GetSkeletalMesh())
        return;

    FString Error;
    if (!InitializeAnimInstance(Error))
        HTR_LOG(Warning, "{}", Error);
}

// ---- SingleNode 재생 제어 ----

bool USkeletalMeshComponent::SetAnimation(UAnimationAsset* Asset, FString& OutError)
{
    OutError.clear();
    if (AnimationMode != EAnimationMode::AnimationSingleNode)
    {
        OutError = "SetAnimation: CustomInstance 모드에서는 사용할 수 없습니다";
        return false;
    }

    // 자산 해제: 인스턴스를 정리한다. 인스턴스가 있었다면 평가 포즈도 함께 지워 바인드 포즈로 돌아간다.
    if (!Asset)
    {
        AnimationAsset = nullptr;
        return InitializeAnimInstance(OutError);
    }

    EnsureAnimInstance();
    if (UAnimSingleNodeInstance* Single = GetSingleNodeInstance())
    {
        // 실패하면 인스턴스가 기존 자산을 유지하므로 설정도 바꾸지 않는다.
        if (!Single->SetAnimationAsset(Asset, OutError))
            return false;
        AnimationAsset = Asset;
        return true;
    }

    // 첫 자산 지정: 인스턴스가 없으므로 새 자산으로 생성한다. 실패하면 기존 상태로 되돌린다.
    UAnimationAsset* PreviousAsset = AnimationAsset;
    AnimationAsset = Asset;
    if (!InitializeAnimInstance(OutError))
    {
        AnimationAsset = PreviousAsset;
        FString Ignored;
        InitializeAnimInstance(Ignored);
        return false;
    }
    return true;
}

bool USkeletalMeshComponent::PlayAnimation(UAnimationAsset* Asset, bool bInLooping, FString& OutError)
{
    OutError.clear();
    const EAnimationMode PreviousMode = AnimationMode;
    UAnimationAsset* PreviousAsset = AnimationAsset;

    if (AnimationMode != EAnimationMode::AnimationSingleNode &&
        !SetAnimationMode(EAnimationMode::AnimationSingleNode, OutError))
    {
        return false;
    }

    if (!SetAnimation(Asset, OutError))
    {
        // 실패 시 기존 모드/자산을 보존한다.
        AnimationAsset = PreviousAsset;
        if (PreviousMode != AnimationMode)
        {
            FString Ignored;
            SetAnimationMode(PreviousMode, Ignored);
        }
        return false;
    }

    SetLooping(bInLooping);
    Restart();
    if (UAnimSingleNodeInstance* Single = GetSingleNodeInstance())
        Single->SetPlaying(true);
    return true;
}

void USkeletalMeshComponent::Play(bool bInLooping)
{
    SetLooping(bInLooping);
    if (UAnimSingleNodeInstance* Single = GetSingleNodeInstance())
        Single->SetPlaying(true);
}

void USkeletalMeshComponent::Stop()
{
    if (UAnimSingleNodeInstance* Single = GetSingleNodeInstance())
        Single->SetPlaying(false);
}

void USkeletalMeshComponent::Restart()
{
    if (UAnimSingleNodeInstance* Single = GetSingleNodeInstance())
        Single->Restart();
}

bool USkeletalMeshComponent::IsPlaying() const
{
    const UAnimSingleNodeInstance* Single = GetSingleNodeInstance();
    return Single && Single->IsPlaying();
}

bool USkeletalMeshComponent::HasFinished() const
{
    const UAnimSingleNodeInstance* Single = GetSingleNodeInstance();
    return Single && Single->HasFinished();
}

void USkeletalMeshComponent::SetPosition(float Seconds)
{
    if (UAnimSingleNodeInstance* Single = GetSingleNodeInstance())
    {
        Single->SetPosition(Seconds);
        RefreshAnimationPose();   // 정지 중에도 Seek 결과가 바로 보이도록 한다.
    }
}

float USkeletalMeshComponent::GetPosition() const
{
    const UAnimSingleNodeInstance* Single = GetSingleNodeInstance();
    return Single ? Single->GetCurrentTime() : 0.0f;
}

float USkeletalMeshComponent::GetAnimationLength() const
{
    const UAnimSingleNodeInstance* Single = GetSingleNodeInstance();
    return Single ? Single->GetLength() : 0.0f;
}

void USkeletalMeshComponent::SetPlayRate(float Rate)
{
    PlayRate = Rate;
    if (UAnimSingleNodeInstance* Single = GetSingleNodeInstance())
        Single->SetPlayRate(Rate);
}

float USkeletalMeshComponent::GetPlayRate() const
{
    return PlayRate;
}

void USkeletalMeshComponent::SetLooping(bool bInLooping)
{
    bLooping = bInLooping;
    if (UAnimSingleNodeInstance* Single = GetSingleNodeInstance())
        Single->SetLooping(bInLooping);
}

bool USkeletalMeshComponent::IsLooping() const
{
    return bLooping;
}

void USkeletalMeshComponent::SetBlendSpaceInput(float X)
{
    BlendSpaceInput = X;
    if (UAnimSingleNodeInstance* Single = GetSingleNodeInstance())
        Single->SetBlendSpaceInput(X);
}

UAnimInstance* USkeletalMeshComponent::GetOrCreateAnimInstance()
{
    EnsureAnimInstance();
    return AnimInstance;
}

void USkeletalMeshComponent::SetRootMotionMode(ERootMotionMode Mode)
{
    EnsureAnimInstance();
    if (AnimInstance)
    {
        AnimInstance->SetRootMotionMode(Mode);
        return;
    }

    // 인스턴스가 아직 없다(자산 미지정 등). 보관된 설정에 적어 두면 인스턴스가 생길 때 반영된다.
    if (UAnimInstance* Temporary = CreateAnimInstanceObject())
    {
        RestoreInstanceSettings(*Temporary);
        Temporary->SetRootMotionMode(Mode);
        StoreInstanceSettings(*Temporary);
        delete Temporary;
    }
}

ERootMotionMode USkeletalMeshComponent::GetRootMotionMode() const
{
    if (AnimInstance)
        return AnimInstance->GetRootMotionMode();

    ERootMotionMode Mode = ERootMotionMode::NoRootMotionExtraction;
    if (UAnimInstance* Temporary = CreateAnimInstanceObject())
    {
        RestoreInstanceSettings(*Temporary);
        Mode = Temporary->GetRootMotionMode();
        delete Temporary;
    }
    return Mode;
}

// ---- 포즈 틱 ----

bool USkeletalMeshComponent::PoseTickedThisFrame() const
{
    const UWorld* World = GetWorld();
    return World && LastPoseTickFrame == World->GetFrameCounter();
}

bool USkeletalMeshComponent::ShouldTickPose() const
{
    return !bOnlyAllowAutonomousTickPose && !PoseTickedThisFrame();
}

void USkeletalMeshComponent::TickPose(float DeltaTime, bool bNeedsValidRootMotion)
{
    // 소유자와 TickComponent가 같은 프레임에 둘 다 불러도 시간은 한 번만 진행한다.
    if (PoseTickedThisFrame())
        return;

    const UWorld* World = GetWorld();
    const uint64 Frame = World ? World->GetFrameCounter() : 0;
    LastPoseTickFrame = Frame;
    bPoseRefreshPending = true;

    // 로드·복제·에디터 변경 직후에도 맞도록 매번 설정을 다시 넣는다.
    ApplyUpdateRateSettings();
    AnimUpdateRateParams.Tick(Frame, UpdateRateShift, DeltaTime, bNeedsValidRootMotion);

    // 건너뛰는 프레임의 시간은 AnimUpdateRateParams가 모아 두었다가 다음 Update에 돌려준다.
    if (!AnimUpdateRateParams.ShouldSkipUpdate())
        TickAnimation(DeltaTime + AnimUpdateRateParams.GetTimeAdjustment());
}

void USkeletalMeshComponent::TickAnimation(float DeltaTime)
{
    EnsureAnimInstance();
    if (AnimInstance)
        AnimInstance->UpdateAnimation(DeltaTime);
}

void USkeletalMeshComponent::RefreshAnimationPose()
{
    if (!AnimInstance)
        return;

    // Evaluate는 상태를 바꾸지 않으므로 다음 Update 전까지 여러 번 호출해도 결과가 같다.
    FPoseContext PoseContext(AnimInstance);
    AnimInstance->EvaluateAnimation(PoseContext);

    if (!PoseContext.Pose.Skeleton || !SetEvaluatedLocalPose(PoseContext.Pose))
    {
        ClearEvaluatedLocalPose();
        CachedEvaluatedPose = FLocalPose();
        return;
    }

    // Seek처럼 바로 적용한 포즈는 보간 목표도 같이 옮겨서, 다음 프레임에 옛 목표로 되돌아가지 않게 한다.
    if (AnimUpdateRateParams.ShouldInterpolateSkippedFrames())
        CachedEvaluatedPose = std::move(PoseContext.Pose);
}

void USkeletalMeshComponent::RefreshPoseForFrame()
{
    bPoseRefreshPending = false;
    if (!AnimInstance)
        return;

    // 아직 평가한 포즈가 없으면 Rate와 무관하게 한 번 평가한다. 바인드 포즈로 몇 프레임 서 있는 것을 막는다.
    if (EvaluatedLocalTransforms.IsEmpty())
    {
        RefreshAnimationPose();
        return;
    }

    const bool bInterpolate = AnimUpdateRateParams.ShouldInterpolateSkippedFrames();
    if (!AnimUpdateRateParams.ShouldSkipEvaluation())
    {
        if (!bInterpolate)
        {
            RefreshAnimationPose();
            return;
        }

        // 보간 모드: 평가 결과를 바로 쓰지 않고 목표로만 저장한 뒤, 아래에서 그쪽으로 다가간다.
        FPoseContext PoseContext(AnimInstance);
        AnimInstance->EvaluateAnimation(PoseContext);
        if (!PoseContext.Pose.Skeleton ||
            PoseContext.Pose.LocalTransforms.Num() != EvaluatedLocalTransforms.Num())
        {
            RefreshAnimationPose();   // 본 구성이 바뀌었으면 보간 없이 바로 적용한다
            return;
        }
        CachedEvaluatedPose = std::move(PoseContext.Pose);
    }
    else if (!bInterpolate)
    {
        return;   // Evaluate를 건너뛰는 프레임: 이전 포즈를 그대로 둔다
    }

    if (CachedEvaluatedPose.LocalTransforms.Num() != EvaluatedLocalTransforms.Num())
        return;

    const float Alpha = AnimUpdateRateParams.GetInterpolationAlpha();
    for (int32 I = 0; I < EvaluatedLocalTransforms.Num(); ++I)
    {
        EvaluatedLocalTransforms[I] = FAnimationRuntime::BlendTransform(
            EvaluatedLocalTransforms[I], CachedEvaluatedPose.LocalTransforms[I], Alpha);
    }
    MarkBoneTransformsDirty();
}

FRootMotionMovementParams USkeletalMeshComponent::ConsumeRootMotion()
{
    return AnimInstance
        ? AnimInstance->ConsumeExtractedRootMotion()
        : FRootMotionMovementParams::Identity();
}

bool USkeletalMeshComponent::ShouldApplyRootMotionToOwner() const
{
    // 에디터 월드에서는 액터를 움직이지 않는다. 미리보기만으로 씬의 배치가 바뀌면 안 된다.
    const UWorld* World = GetWorld();
    return AnimInstance && GetOwner() && World && World->IsGameWorld() &&
        AnimInstance->GetRootMotionMode() == ERootMotionMode::RootMotionFromEverything;
}

void USkeletalMeshComponent::ApplyRootMotionToOwner(const FRootMotionMovementParams& Motion)
{
    AActor* OwnerActor = GetOwner();
    USceneComponent* Root = OwnerActor ? OwnerActor->GetRootComponent() : nullptr;
    if (!Motion.bHasRootMotion || !Root)
        return;

    // 이동량은 메시 컴포넌트 로컬 기준이다. 메시의 월드 회전·스케일을 반영해 월드 이동으로 바꾼다.
    const FVector MeshLocation = GetWorldLocation();
    const FVector NewMeshLocation = MeshLocation + GetWorldMatrix().TransformVector(Motion.Translation);

    const FQuat DeltaRotation = Motion.Rotation.Normalized();
    const bool bRotates = std::abs(DeltaRotation.W) < 1.0f - 1.0e-6f;
    if (!bRotates)
    {
        // 회전이 없으면 위치만 옮긴다 (Euler 변환을 거치지 않아 회전값이 흔들리지 않는다).
        Root->SetWorldLocation(Root->GetWorldLocation() + (NewMeshLocation - MeshLocation), false);
        return;
    }

    // 메시 로컬 회전 변화량 → 월드 회전 변화량
    const FQuat MeshRotation = GetWorldRotation().Quaternion().Normalized();
    const FQuat WorldDelta = (MeshRotation * DeltaRotation * MeshRotation.UnitInverse()).Normalized();

    // 메시가 루트에서 떨어져 붙어 있어도, 회전 후 메시가 NewMeshLocation에 오도록 루트 위치를 정한다.
    const FVector RootToMesh = MeshLocation - Root->GetWorldLocation();
    const FVector NewRootLocation = NewMeshLocation - WorldDelta.RotateVector(RootToMesh);
    const FQuat NewRootRotation = (WorldDelta * Root->GetWorldRotation().Quaternion()).Normalized();
    Root->SetWorldLocationAndRotation(NewRootLocation, NewRootRotation.ToFRotator(), false);
}

// ---- Update Rate 최적화 ----

void USkeletalMeshComponent::SetUpdateRateOptimizationsEnabled(bool bEnabled)
{
    bEnableUpdateRateOptimizations = bEnabled;
    ApplyUpdateRateSettings();
}

void USkeletalMeshComponent::SetAnimUpdateRates(int32 InUpdateRate, int32 InEvaluationRate)
{
    // 정리된 값(1 이상, EvaluationRate는 UpdateRate의 배수)을 설정에도 되돌려 적는다.
    FAnimUpdateRateParameters Normalized;
    Normalized.SetRates(InUpdateRate, InEvaluationRate);
    AnimUpdateRate = Normalized.UpdateRate;
    AnimEvaluationRate = Normalized.EvaluationRate;
    ApplyUpdateRateSettings();
}

void USkeletalMeshComponent::SetInterpolateSkippedFrames(bool bInterpolate)
{
    bInterpolateSkippedFrames = bInterpolate;
    ApplyUpdateRateSettings();
}

void USkeletalMeshComponent::ApplyUpdateRateSettings()
{
    if (bEnableUpdateRateOptimizations)
    {
        AnimUpdateRateParams.SetRates(AnimUpdateRate, AnimEvaluationRate);
        AnimUpdateRateParams.bInterpolateSkippedFrames = bInterpolateSkippedFrames;
    }
    else
    {
        // 꺼져 있으면 매 프레임 Update/Evaluate한다. 그동안 모아 둔 시간은 다음 Update에 그대로 반영된다.
        AnimUpdateRateParams.SetRates(1, 1);
        AnimUpdateRateParams.bInterpolateSkippedFrames = false;
    }
}

void USkeletalMeshComponent::HandleAnimNotify(const FAnimNotifyContext& Context)
{
    if (AActor* Owner = GetOwner())
    {
        DispatchActorAnimNotify(*Owner, *this, Context);
    }
}

void USkeletalMeshComponent::PostEditChangeProperty(const FProperty& Property)
{
    Super::PostEditChangeProperty(Property);

    if (Property.Name == "AnimationMode" || Property.Name == "AnimInstanceClassName")
    {
        // 다음 Tick의 EnsureAnimInstance에서 새 모드/클래스로 다시 만든다.
        bAnimInstanceDirty = true;
    }
    else if (Property.Name == "BlendSpaceInput")
    {
        SetBlendSpaceInput(BlendSpaceInput);
    }
    else if (Property.Name == "AnimationAsset")
    {
        FString Error;
        if (!SetAnimation(AnimationAsset, Error))
            HTR_LOG(Warning, "{}", Error);
    }
    else if (Property.Name == "PlayRate")
    {
        SetPlayRate(PlayRate);
    }
    else if (Property.Name == "bLooping")
    {
        SetLooping(bLooping);
    }
    else if (Property.Name == "bAutoPlay")
    {
        if (UAnimSingleNodeInstance* Single = GetSingleNodeInstance())
            Single->SetPlaying(bAutoPlay);
    }
    else if (Property.Name == "AnimUpdateRate" || Property.Name == "AnimEvaluationRate")
    {
        SetAnimUpdateRates(AnimUpdateRate, AnimEvaluationRate);
    }
    else if (Property.Name == "bEnableUpdateRateOptimizations" || Property.Name == "bInterpolateSkippedFrames")
    {
        ApplyUpdateRateSettings();
    }
}
