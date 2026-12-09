#include "EnginePCH.h"

#include "UObject/Object.h"

void FArchive::SerializeBool(bool& D)
{
	bool BoolValue = D;
	Serialize(&BoolValue, sizeof(BoolValue));

	if (IsLoading())
	{
		D = BoolValue;
	}
}

FArchive& operator<<(FArchive& Ar, FString& Value)
{
	if (Ar.IsError()) return Ar;
	if (!Ar.IsLoading() && Value.size() > INT32_MAX)
	{
		Ar.SetError();
		return Ar;
	}

	int32 Num = Ar.IsLoading() ? 0 : static_cast<int32>(Value.size());
	Ar << Num;
	if (Ar.IsError()) return Ar;
	if (Ar.IsLoading())
	{
		const int64 Size = Ar.TotalSize();
		const int64 Offset = Ar.Tell();
		if (Num < 0 || (Size >= 0 && Offset >= 0 && (Offset > Size || Num > Size - Offset)))
		{
			Ar.SetError();
			return Ar;
		}
		Value.resize(Num);
	}
	if (Num > 0)
		Ar.Serialize(Value.data(), Num);
	return Ar;
}

void FArchiveState::SetError()
{
	ArIsError = true;
}

void FArchiveState::SetIsLoading(bool bInIsLoading)
{
	ArIsLoading = bInIsLoading;
}

void FArchiveState::SetIsSaving(bool bInIsSaving)
{
	ArIsSaving = bInIsSaving;
}

void FArchiveState::SetIsTextFormat(bool bInIsTextFormat)
{
	ArIsTextFormat = bInIsTextFormat;
}

void FArchiveState::SetIsPersistent(bool bInIsPersistent)
{
	ArIsPersistent = bInIsPersistent;
}