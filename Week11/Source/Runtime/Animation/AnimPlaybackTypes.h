#pragma once

#include "Containers/Array.h"
#include "Math/Vector.h"
#include "Math/Quat.h"
#include "AnimPlaybackTypes.generated.h"

class UAnimSequence;

// B 작성, B/D 합의 타입이다. 재생 중 생성되는 임시 상태이며 저장하지 않는다.
// FAnimNotifyEvent(저장 자산 데이터)와 같은 구조체로 사용하지 않는다.

// 컴포넌트가 어떤 AnimInstance를 사용할지 결정한다.
// SkeletalMeshComponent의 UPROPERTY로 저장된다(이름으로 직렬화). 항목 이름을 바꾸면 기존 씬 파일과 맞지 않는다.
UENUM()
enum class EAnimationMode : uint8
{
	AnimationSingleNode,     // UAnimSingleNodeInstance로 클립/BlendSpace 하나를 재생
	AnimationCustomInstance, // AnimInstanceClass로 지정한 파생 인스턴스(C의 상태 머신 등)
};

// AnimInstance가 루트 움직임을 어떻게 다룰지 정한다 (언리얼 ERootMotionMode).
// UAnimInstance의 UPROPERTY로, 컴포넌트가 인스턴스 설정과 함께 이름으로 저장한다. 항목 이름을 바꾸면 기존 씬 파일과 맞지 않는다.
// 어느 모드든 시퀀스 자산의 bEnableRootMotion이 꺼져 있으면 그 클립은 추출 대상이 아니다.
// 몽타주가 없으므로 언리얼의 RootMotionFromMontagesOnly는 두지 않는다.
UENUM()
enum class ERootMotionMode : uint8
{
	NoRootMotionExtraction,   // 추출하지 않는다. 루트 본이 포즈 안에서 그대로 움직인다
	IgnoreRootMotion,         // 추출해서 루트는 고정하되 이동량은 버린다 (제자리 재생)
	RootMotionFromEverything, // 추출한 이동량을 소비자(Character 또는 메시 컴포넌트)가 액터에 적용한다
};

// 언리얼 FAnimUpdateRateParameters의 축소판이다. 컴포넌트가 TickPose마다 Tick()으로 갱신한다.
// UpdateRate N     : N프레임에 한 번만 Update(시간·상태·Notify·Root Motion)한다.
// EvaluationRate N : N프레임에 한 번만 Evaluate(포즈 계산)한다. 항상 UpdateRate의 배수다.
// 건너뛴 Update의 시간은 버리지 않고 모았다가 다음 Update에 더한다. 재생 속도는 그대로다.
struct FAnimUpdateRateParameters
{
	int32 UpdateRate = 1;
	int32 EvaluationRate = 1;
	bool bInterpolateSkippedFrames = false; // Evaluate를 건너뛴 프레임에 마지막 평가 포즈 쪽으로 보간

	// Rate를 정리해 저장한다. 1 미만은 1로, EvaluationRate는 UpdateRate의 배수로 내림한다.
	void SetRates(int32 InUpdateRate, int32 InEvaluationRate);

	// 이번 프레임의 스킵 여부를 정한다. FrameShift는 컴포넌트마다 달라 같은 프레임에 몰리지 않게 한다.
	// bNeedsValidRootMotion이면 Update를 건너뛰지 않는다 (이동량이 프레임마다 필요하다).
	void Tick(uint64 FrameCounter, uint32 FrameShift, float DeltaTime, bool bNeedsValidRootMotion);

	bool ShouldSkipUpdate() const { return bSkipUpdate; }
	bool ShouldSkipEvaluation() const { return bSkipEvaluation; }
	bool ShouldInterpolateSkippedFrames() const { return bInterpolateSkippedFrames; }

	// 이번 Update에 더할, 건너뛴 프레임들의 누적 시간. Update하는 프레임에만 0이 아니다.
	float GetTimeAdjustment() const { return AdditionalTime; }

	// 건너뛴 프레임마다 목표 포즈 쪽으로 다가가는 비율 (언리얼과 같은 식).
	float GetInterpolationAlpha() const;

	// 최적화를 끄거나 인스턴스를 새로 만들 때 호출한다. Rate 설정은 유지한다.
	void ResetFrameState();

private:
	bool bSkipUpdate = false;
	bool bSkipEvaluation = false;
	float SkippedTime = 0.0f;    // 건너뛴 Update들의 DeltaTime 합
	float AdditionalTime = 0.0f; // 이번 Update에 넘길 시간
};

enum class EAnimPlaybackDirection : uint8
{
	Forward,
	Reverse,
};

enum class EAnimPlaybackChange : uint8
{
	Advance,     // 일반 시간 진행
	Restart,     // 새 PlaybackId로 재시작
	Seek,        // SetPosition에 의한 조용한 이동
	Interrupted, // 자산 교체/해제/상태 전환으로 중단
};

// 루프 경계를 넘지 않는 연속 재생 구간이다.
// Forward는 (Start, End], Reverse는 [End, Start). bIncludeStart면 Start도 포함한다.
struct FAnimPlaybackSegment
{
	float StartTime = 0.0f;
	float EndTime = 0.0f;
	float ElapsedSeconds = 0.0f; // 해당 구간의 실제 경과 시간, 음수 금지
	int64 LoopIndex = 0;
	EAnimPlaybackDirection Direction = EAnimPlaybackDirection::Forward;
	bool bIncludeStart = false; // 재생 진입/루프 진입에서만 true
};

// 플레이어가 Update마다 생성해 AnimInstance에 기록한다. 인스턴스는 다음 Update까지 보관한다.
struct FAnimPlaybackRecord
{
	uint64 UpdateId = 0;
	uint64 PlaybackId = 0; // AnimInstance 안에서 Restart마다 새로 발급
	const UAnimSequence* Sequence = nullptr;
	EAnimPlaybackChange Change = EAnimPlaybackChange::Advance;
	float PreviousTime = 0.0f;
	float CurrentTime = 0.0f;
	float Weight = 1.0f;
	int32 LoopCrossings = 0;
	bool bGenerateNotifies = true;
	TArray<FAnimPlaybackSegment> Segments; // 실제 이동 순서
};

// Mesh Component 로컬 공간의 루트 이동량이다. 언리얼처럼 이동·회전 전체(수직 이동, 기울기 포함)를 담는다.
// 수평 이동/yaw만 쓸지는 소비자(Character)가 정한다.
struct FRootMotionMovementParams
{
	bool bHasRootMotion = false;
	FVector Translation = FVector::ZeroVector;
	FQuat Rotation = FQuat::Identity();

	void Clear();

	// 시간 순서대로 이어 붙인다. (this 이후 Delta가 일어남 → 회전 반영 후 이동 합성)
	void Accumulate(const FRootMotionMovementParams& Delta);

	// 가중치를 반영해 누적한다. Root Motion이 없는 쪽은 항등 이동으로 취급한다.
	void AccumulateWithBlend(const FRootMotionMovementParams& Delta, float Weight);

	static FRootMotionMovementParams Identity();
};
