#include "EnginePCH.h"
#include "AnimSequenceBase.h"
#include "Animation/AnimationAssetIO.h"
#include <cmath>
#include <limits>

UAnimSequenceBase::~UAnimSequenceBase()
{
	delete DataModel;
}

bool UAnimSequenceBase::SetModelData(const FAnimSequenceData& Data, FString& OutError)
{
	if (!GetSkeleton())
	{
		OutError = "Animation: set a Skeleton before assigning sequence data";
		return false;
	}

	for (const FAnimNotifyEvent& Event : Notifies)
	{
		if (!ValidateNotify(Event, Data.PlayLength, OutError)) return false;
	}

	if (DataModel)
	{
		return DataModel->SetData(Data, *GetSkeleton(), OutError);
	}

	// Outer만으로 자동 정리되지 않으므로 실패 시에도 명시적으로 삭제합니다.
	UAnimDataModel* NewModel = NewObject<UAnimDataModel>(this);
	if (!NewModel)
	{
		OutError = "Animation: data model creation failed";
		return false;
	}

	if (!NewModel->SetData(Data, *GetSkeleton(), OutError))
	{
		delete NewModel;
		return false;
	}

	DataModel = NewModel;
	return true;
}

float UAnimSequenceBase::GetPlayLength() const
{
	return DataModel ? DataModel->GetPlayLength() : 0.0f;
}

const UAnimDataModel* UAnimSequenceBase::GetDataModel() const
{
	return DataModel;
}

const TArray<FAnimNotifyEvent>& UAnimSequenceBase::GetNotifies() const
{
	return Notifies;
}

bool UAnimSequenceBase::ValidateNotify(const FAnimNotifyEvent& Event, float PlayLength, FString& OutError)
{
	if (Event.NotifyName.IsNone() || !std::isfinite(Event.TriggerTime) || !std::isfinite(Event.Duration) ||
		Event.TriggerTime < 0.0f || Event.Duration < 0.0f ||
		Event.TriggerTime + Event.Duration > PlayLength)
	{
		OutError = "Animation: invalid notify name or time range";
		return false;
	}

	if (Event.Kind == EAnimNotifyKind::NamedEvent)
	{
		return true;
	}
	if (Event.Duration != 0.0f)
	{
		OutError = "Animation: built-in Notifies must be one-shot events";
		return false;
	}
	if (Event.Kind == EAnimNotifyKind::PlaySound)
	{
		const auto& Sound = Event.Sound;
		const bool bValidPath = Sound.AssetPath.empty() || FAnimationAssetIO::IsAssetReference(Sound.AssetPath, ".wav") || FAnimationAssetIO::IsAssetReference(Sound.AssetPath, ".mp3");
		if (bValidPath && std::isfinite(Sound.Volume) && Sound.Volume >= 0.0f && std::isfinite(Sound.Pitch) && Sound.Pitch > 0.0f)
		{
			return true;
		}
		OutError = "Animation: Play Sound requires a valid asset path, non-negative volume, and positive pitch";
		return false;
	}
	if (Event.Kind == EAnimNotifyKind::CameraShake)
	{
		const auto& Shake = Event.CameraShake;
		if (std::isfinite(Shake.Strength) && Shake.Strength > 0.0f && std::isfinite(Shake.Duration) && Shake.Duration > 0.0f)
		{
			return true;
		}
		OutError = "Animation: Camera Shake requires positive strength and duration";
		return false;
	}
	OutError = "Animation: unknown Notify kind";
	return false;
}

bool UAnimSequenceBase::AddNotify(const FAnimNotifyEvent& Event, uint32& OutId, FString& OutError)
{
	OutError.clear();
	OutId = 0;
	if (!DataModel || NextEventId == std::numeric_limits<uint32>::max())
	{
		OutError = "Animation: cannot allocate a notify ID";
		return false;
	}
	if (!ValidateNotify(Event, GetPlayLength(), OutError)) return false;

	FAnimNotifyEvent NewEvent = Event;
	NewEvent.EventId = NextEventId;
	Notifies.Add(NewEvent);
	OutId = NextEventId++;
	return true;
}

bool UAnimSequenceBase::UpdateNotify(uint32 EventId, const FAnimNotifyEvent& Event, FString& OutError)
{
	OutError.clear();
	if (!ValidateNotify(Event, GetPlayLength(), OutError)) return false;

	for (FAnimNotifyEvent& Existing : Notifies)
	{
		if (Existing.EventId != EventId) continue;
		Existing = Event;
		Existing.EventId = EventId;
		return true;
	}
	OutError = "Animation: notify ID not found";
	return false;
}

bool UAnimSequenceBase::RemoveNotify(uint32 EventId)
{
	for (int32 Index = 0; Index < Notifies.Num(); ++Index)
	{
		if (Notifies[Index].EventId != EventId) continue;
		Notifies.RemoveAt(Index);
		return true;
	}
	return false;
}
