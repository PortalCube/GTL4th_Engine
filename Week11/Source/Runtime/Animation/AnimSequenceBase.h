#pragma once

#include "Animation/AnimationAsset.h"
#include "Animation/AnimDataModel.h"
#include "Animation/AnimNotifies/AnimNotifyTypes.h"

#include "AnimSequenceBase.generated.h"

// 샘플링은 시간 진행이나 이벤트 발생을 수행하지 않습니다.

UCLASS()
class UAnimSequenceBase : public UAnimationAsset
{
	GENERATED_BODY()

private:
	friend class UAnimDataModel;
	friend class FAnimationAssetIO;

	static bool ValidateNotify(const FAnimNotifyEvent& Event, float PlayLength, FString& OutError);
	TArray<FAnimNotifyEvent> Notifies;
	uint32 NextEventId = 1;

	UAnimDataModel* DataModel = nullptr; // Sequence가 생성하고 정리합니다.

protected:
	bool SetModelData(const FAnimSequenceData& Data, FString& OutError);

public:
	~UAnimSequenceBase() override;

	float GetPlayLength() const;
	const UAnimDataModel* GetDataModel() const;
	const TArray<FAnimNotifyEvent>& GetNotifies() const;

	bool AddNotify(const FAnimNotifyEvent& Event, uint32& OutId, FString& OutError);
	bool UpdateNotify(uint32 EventId, const FAnimNotifyEvent& Event, FString& OutError);
	bool RemoveNotify(uint32 EventId);

	virtual bool GetAnimationPose(
		FLocalPose& OutPose, const FAnimExtractContext& Context) const = 0;
};
