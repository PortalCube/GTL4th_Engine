#include "EnginePCH.h"
#include "AnimSingleNodeInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace1D.h"
#include "Animation/Skeleton.h"
#include "UObject/Casts.h"

// ===================== 수명 =====================

void UAnimSingleNodeInstance::NativeInitializeAnimation()
{
	// 두 플레이어 모두 인스턴스에 연결해 두면, 이후 자산 종류가 바뀌어도
	// 별도 초기화 없이 재생 기록·중단을 보낼 수 있다.
	// 시작 위치가 PlayRate 방향에 따라 정해지므로 설정을 먼저 반영한다.
	for (FAnimNode_AssetPlayerBase* Player : { static_cast<FAnimNode_AssetPlayerBase*>(&SequencePlayer),
		static_cast<FAnimNode_AssetPlayerBase*>(&BlendSpacePlayer) })
	{
		Player->bLooping = bLooping;
		Player->bPlaying = bPlaying;
		Player->PlayRate = PlayRate;
	}

	SequencePlayer.Initialize(*this);
	BlendSpacePlayer.Initialize(*this);

	RootNode = GetActivePlayer();
}

void UAnimSingleNodeInstance::NativeUninitializeAnimation()
{
	RootNode = nullptr;
}

// ===================== 자산 =====================

bool UAnimSingleNodeInstance::SetAnimationAsset(UAnimationAsset* Asset, FString& OutError)
{
	OutError.clear();

	UAnimSequence* Sequence = Asset ? Cast<UAnimSequence>(Asset) : nullptr;
	UBlendSpace1D* BlendSpace = Asset ? Cast<UBlendSpace1D>(Asset) : nullptr;
	if (Asset && !Sequence && !BlendSpace)
	{
		OutError = "AnimSingleNodeInstance: UAnimSequence 또는 UBlendSpace1D만 재생할 수 있습니다";
		return false;
	}

	// 메시 Skeleton과 호환되지 않는 자산은 거부하고 기존 자산을 유지한다.
	const USkeleton* MeshSkeleton = GetSkeleton();
	const USkeleton* AssetSkeleton = Asset ? Asset->GetSkeleton() : nullptr;
	if (Asset && MeshSkeleton && AssetSkeleton && MeshSkeleton != AssetSkeleton &&
		!MeshSkeleton->IsCompatible(*AssetSkeleton, OutError))
	{
		return false;
	}

	// 사용하지 않게 된 플레이어는 자산을 비워 기존 재생을 중단한다(State End).
	if (!Sequence)
	{
		SequencePlayer.SetSequence(nullptr);
	}
	if (!BlendSpace)
	{
		BlendSpacePlayer.SetBlendSpace(nullptr);
	}

	CurrentAsset = Asset;
	if (Sequence)
	{
		SequencePlayer.SetSequence(Sequence);
	}
	if (BlendSpace)
	{
		BlendSpacePlayer.SetBlendSpace(BlendSpace);
	}

	// null은 해제: RootNode가 없으면 EvaluateAnimation이 바인드 포즈를 낸다.
	RootNode = GetActivePlayer();
	return true;
}

FAnimNode_AssetPlayerBase* UAnimSingleNodeInstance::GetActivePlayer() const
{
	auto* Self = const_cast<UAnimSingleNodeInstance*>(this);
	if (Self->SequencePlayer.Sequence)
	{
		return &Self->SequencePlayer;
	}
	if (Self->BlendSpacePlayer.BlendSpace)
	{
		return &Self->BlendSpacePlayer;
	}
	return nullptr;
}

// ===================== 재생 제어 =====================
// 설정은 자산이 바뀌어도 유지되도록 인스턴스에 저장하고 두 플레이어에 모두 반영한다.

void UAnimSingleNodeInstance::SetPlaying(bool bInPlaying)
{
	bPlaying = bInPlaying;
	SequencePlayer.bPlaying = bInPlaying;
	BlendSpacePlayer.bPlaying = bInPlaying;
}

void UAnimSingleNodeInstance::SetLooping(bool bInLooping)
{
	bLooping = bInLooping;
	SequencePlayer.bLooping = bInLooping;
	BlendSpacePlayer.bLooping = bInLooping;
}

void UAnimSingleNodeInstance::SetPlayRate(float InPlayRate)
{
	PlayRate = InPlayRate;
	SequencePlayer.SetPlayRate(InPlayRate);
	BlendSpacePlayer.SetPlayRate(InPlayRate);
}

void UAnimSingleNodeInstance::SetPosition(float Time)
{
	if (FAnimNode_AssetPlayerBase* Player = GetActivePlayer())
	{
		Player->SetPosition(Time);
	}
}

void UAnimSingleNodeInstance::Restart()
{
	// 기존 PlaybackId를 중단하고 새 ID로 처음(역재생이면 끝)부터 시작한다.
	if (FAnimNode_AssetPlayerBase* Player = GetActivePlayer())
	{
		Player->Reset();
	}
}

void UAnimSingleNodeInstance::SetBlendSpaceInput(float X)
{
	BlendSpacePlayer.X = X;
}

// ===================== 조회 =====================

bool UAnimSingleNodeInstance::IsPlaying() const
{
	const FAnimNode_AssetPlayerBase* Player = GetActivePlayer();
	return bPlaying && Player && !Player->HasFinished();
}

bool UAnimSingleNodeInstance::IsLooping() const
{
	return bLooping;
}

bool UAnimSingleNodeInstance::HasFinished() const
{
	const FAnimNode_AssetPlayerBase* Player = GetActivePlayer();
	return Player && Player->HasFinished();
}

float UAnimSingleNodeInstance::GetPlayRate() const
{
	return PlayRate;
}

float UAnimSingleNodeInstance::GetCurrentTime() const
{
	const FAnimNode_AssetPlayerBase* Player = GetActivePlayer();
	return Player ? Player->GetCurrentAssetTime() : 0.0f;
}

float UAnimSingleNodeInstance::GetLength() const
{
	const FAnimNode_AssetPlayerBase* Player = GetActivePlayer();
	return Player ? Player->GetCurrentAssetLength() : 0.0f;
}
