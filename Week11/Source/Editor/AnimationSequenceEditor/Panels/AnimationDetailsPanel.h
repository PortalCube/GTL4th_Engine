#pragma once

#include "AnimationSequenceEditorPanel.h"
#include "Animation/AnimNotifies/AnimNotifyTypes.h"
#include "Containers/Array.h"

// 본 정보는 읽기 전용으로 표시하고 Notify 속성은 입력 확정 시 반영함.
class FAnimationDetailsPanel : public FAnimationSequenceEditorPanel
{
public:
	explicit FAnimationDetailsPanel(FAnimationSequenceEditor& InEditor);

	void CancelNotifyDetails();

protected:
	void DrawContent() override;

private:
	enum class ENotifyDetailsField : uint8
	{
		None,
		Name,
		TriggerTime,
		Duration,
		SoundAsset,
		SoundVolume,
		SoundPitch,
		ShakeStrength,
		ShakeDuration
	};

	void DrawBoneDetails();
	void DrawNotifyDetails();
	void LoadNotifyDetails(const FAnimNotifyEvent& Event);
	void SynchronizeNotifyFields(const FAnimNotifyEvent& Event);
	bool CommitNotifyField(ENotifyDetailsField Field);
	bool DrawNotifySoundPicker();

	FString NotifySequencePath;
	uint32 NotifyEventId = 0;
	FAnimNotifyEvent NotifyOriginalEvent{};
	ENotifyDetailsField ActiveNotifyField = ENotifyDetailsField::None;

	TArray<char> NotifyNameBuffer;
	float NotifyTriggerTime = 0.0f;
	float NotifyDuration = 0.0f;
	FAnimNotifySoundSettings NotifySound;
	FAnimNotifyCameraShakeSettings NotifyCameraShake;
	TArray<FString> NotifySoundPaths;
	FString NotifyDetailsError;
};
