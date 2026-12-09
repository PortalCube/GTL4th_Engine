#pragma once

#include "Animation/AnimInstance.h"
#include "Animation/AnimNodes/AnimNode_SequencePlayer.h"
#include "Animation/AnimNodes/AnimNode_BlendSpacePlayer.h"

#include "AnimSingleNodeInstance.generated.h"

class UAnimationAsset;

// B: 단일 자산(UAnimSequence 또는 UBlendSpace1D) 재생용 인스턴스.
// 컴포넌트의 SingleNode 모드와 D의 Viewer가 사용한다.
UCLASS()
class UAnimSingleNodeInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	// 자산 종류에 맞는 플레이어를 RootNode로 연결한다. null은 해제(State End → 바인드 포즈).
	// 실패 시 기존 자산을 보존한다.
	bool SetAnimationAsset(UAnimationAsset* Asset, FString& OutError);
	UAnimationAsset* GetAnimationAsset() const { return CurrentAsset; }

	void SetPlaying(bool bInPlaying);
	void SetLooping(bool bInLooping);
	void SetPlayRate(float InPlayRate);
	void SetPosition(float Time);
	void Restart();
	void SetBlendSpaceInput(float X);

	bool IsPlaying() const;
	bool IsLooping() const;
	bool HasFinished() const;
	float GetPlayRate() const;
	float GetCurrentTime() const;
	float GetLength() const;

	void NativeInitializeAnimation() override;
	void NativeUninitializeAnimation() override;

private:
	FAnimNode_AssetPlayerBase* GetActivePlayer() const;

	UAnimationAsset* CurrentAsset = nullptr; // 비소유
	FAnimNode_SequencePlayer SequencePlayer;
	FAnimNode_BlendSpacePlayer BlendSpacePlayer;

	// 자산 교체 시에도 유지되는 재생 설정 (컴포넌트가 원본)
	float PlayRate = 1.0f;
	bool bLooping = true;
	bool bPlaying = true;
};
