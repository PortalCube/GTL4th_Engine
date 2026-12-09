#pragma once

#include "Core/NameTypes.h"

enum class EAnimNotifyKind : uint8
{
	NamedEvent = 0,
	PlaySound = 1,
	CameraShake = 2
};

struct FAnimNotifySoundSettings
{
	FString AssetPath;
	float Volume = 1.0f;
	float Pitch = 1.0f;

	bool operator==(const FAnimNotifySoundSettings&) const = default;
};

struct FAnimNotifyCameraShakeSettings
{
	float Strength = 1.0f;
	float Duration = 0.35f;

	bool operator==(const FAnimNotifyCameraShakeSettings&) const = default;
};

// D 담당 저장 스키마입니다. 실행 문맥과 큐는 D 구현 시 이 타입을 재사용합니다.

struct FAnimNotifyEvent
{
	uint32 EventId = 0; // 클립 내 유일한 저장 ID. 0은 미할당입니다.
	FName NotifyName;
	float TriggerTime = 0.0f;
	float Duration = 0.0f;
	EAnimNotifyKind Kind = EAnimNotifyKind::NamedEvent;
	FAnimNotifySoundSettings Sound;
	FAnimNotifyCameraShakeSettings CameraShake;
};
