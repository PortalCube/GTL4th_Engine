#pragma once

#include "Core/EngineString.h"
#include "Serialization/Archive.h"
#include <filesystem>
#include <fstream>
#include <limits>

enum class EFileArchiveMode { Read, Write };

class FFileArchive final : public FArchive
{
public:
	FFileArchive(const std::filesystem::path& Path, EFileArchiveMode Mode)
	{
		SetIsPersistent(true);
		SetIsLoading(Mode == EFileArchiveMode::Read);
		SetIsSaving(Mode == EFileArchiveMode::Write);

		if (IsLoading())
		{
			Stream.open(Path, std::ios::binary | std::ios::in | std::ios::ate);
			const auto End = Stream.tellg();
			if (End < 0)
			{
				SetError();
				return;
			}
			Size = static_cast<int64>(End);
			Stream.seekg(0);
		}
		else
		{
			Stream.open(Path, std::ios::binary | std::ios::out | std::ios::trunc);
		}
		if (!Stream) SetError();
	}

	void Serialize(void* Data, int64 Length) override
	{
		if (IsError()) return;
		if (Length < 0 || Length > std::numeric_limits<std::streamsize>::max() ||
			Length > std::numeric_limits<int64>::max() - Position ||
			(IsLoading() && Length > Size - Position))
		{
			SetError();
			return;
		}
		if (Length == 0) return;

		if (IsLoading())
			Stream.read(static_cast<char*>(Data), static_cast<std::streamsize>(Length));
		else
			Stream.write(static_cast<const char*>(Data), static_cast<std::streamsize>(Length));

		if (!Stream)
		{
			SetError();
			return;
		}
		Position += Length;
		if (Position > Size) Size = Position;
	}

	int64 Tell() override { return Position; }
	int64 TotalSize() override { return Size; }

	void Seek(int64 InPosition) override
	{
		if (IsError()) return;
		if (InPosition < 0 || InPosition > Size)
		{
			SetError();
			return;
		}
		if (IsLoading()) Stream.seekg(InPosition);
		else Stream.seekp(InPosition);
		if (!Stream) SetError();
		else Position = InPosition;
	}

	bool Close()
	{
		if (Stream.is_open()) Stream.close();
		if (Stream.fail()) SetError();
		return !IsError();
	}

private:
	std::fstream Stream;
	int64 Position = 0;
	int64 Size = 0;
};
