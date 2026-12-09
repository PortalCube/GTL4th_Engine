#pragma once

#include "Containers/Array.h"
#include "Core/EngineString.h"
#include "Serialization/Archive.h"
#include "Serialization/Formatter/BinaryArchiveFormatter.h"
#include <bit>
#include <limits>
#include <type_traits>
#include <utility>

// 베이크 형식에 공통인 길이 검사와 필드 전송을 담당합니다.
class FBinaryAssetArchive
{
public:
	explicit FBinaryAssetArchive(FArchive& InArchive)
		: Archive(InArchive), Formatter(InArchive)
	{
		static_assert(std::endian::native == std::endian::little);
	}

	int64 Remaining() const { return Archive.TotalSize() - Archive.Tell(); }

	bool Bytes(void* Data, uint64 Size)
	{
		if (Size > static_cast<uint64>(std::numeric_limits<int64>::max()) ||
			(Archive.IsLoading() && !Fits(Size))) return Fail();
		Formatter.Serialize(Data, Size);
		return !Archive.IsError();
	}

	bool Bytes(const void* Data, uint64 Size)
	{
		if (!Archive.IsSaving()) return Fail();
		return Bytes(const_cast<void*>(Data), Size);
	}

	template <typename T>
	bool Scalar(T& Value)
	{
		Formatter.Serialize(Value);
		return !Archive.IsError();
	}

	template <typename T>
	bool Scalar(const T& Value)
	{
		if (!Archive.IsSaving()) return Fail();
		T Copy = Value;
		return Scalar(Copy);
	}

	template <typename T>
	bool Pod(T& Value)
	{
		static_assert(std::is_trivially_copyable_v<T>);
		if constexpr (std::is_arithmetic_v<T>) return Scalar(Value);
		else return Bytes(&Value, sizeof(T));
	}

	template <typename T>
	bool Pod(const T& Value)
	{
		static_assert(std::is_trivially_copyable_v<T>);
		if (!Archive.IsSaving()) return Fail();
		if constexpr (std::is_arithmetic_v<T>) return Scalar(Value);
		else return Bytes(&Value, sizeof(T));
	}

	bool Count(uint32& Value, uint64 MinBytes, uint32 MaxCount = INT32_MAX)
	{
		if (!Scalar(Value) || Value > MaxCount || Value > INT32_MAX) return Fail();
		const int64 Available = Remaining();
		if (Available < 0 || (MinBytes != 0 && Value > static_cast<uint64>(Available) / MinBytes)) return Fail();
		return true;
	}

	using FStringValidator = bool (*)(const FString&);

	bool String(FString& Value, uint32 MaxBytes = INT32_MAX, FStringValidator Validate = nullptr)
	{
		if (Archive.IsSaving()) return String(static_cast<const FString&>(Value), MaxBytes, Validate);

		uint32 Size = 0;
		if (!Count(Size, 1, MaxBytes)) return false;
		Value.resize(Size);
		if (!Bytes(Value.data(), Size) || Value.find('\0') != FString::npos || (Validate && !Validate(Value)))
			return Fail();
		return true;
	}

	bool String(const FString& Value, uint32 MaxBytes = INT32_MAX, FStringValidator Validate = nullptr)
	{
		if (!Archive.IsSaving() || Value.size() > MaxBytes || (Validate && !Validate(Value))) return Fail();
		return Scalar(static_cast<uint32>(Value.size())) && Bytes(Value.data(), Value.size());
	}

	template <typename T>
	bool Array(TArray<T>& Values, uint32 MaxCount = INT32_MAX)
	{
		static_assert(std::is_trivially_copyable_v<T>);
		if (Archive.IsSaving()) return Array(static_cast<const TArray<T>&>(Values), MaxCount);

		uint32 Num = 0;
		if (!Count(Num, sizeof(T), MaxCount)) return false;
		Values.SetNum(static_cast<int32>(Num));
		return Bytes(Values.GetData(), uint64(Num) * sizeof(T));
	}

	template <typename T>
	bool Array(const TArray<T>& Values, uint32 MaxCount = INT32_MAX)
	{
		static_assert(std::is_trivially_copyable_v<T>);
		const auto Num = static_cast<uint32>(Values.Num());
		if (!Archive.IsSaving() || Num > MaxCount) return Fail();
		return Scalar(Num) && Bytes(Values.GetData(), uint64(Num) * sizeof(T));
	}

	template <typename T, typename F>
	bool Array(TArray<T>& Values, uint32 MinBytes, F Transfer)
	{
		if (Archive.IsSaving()) return Array(static_cast<const TArray<T>&>(Values), MinBytes, Transfer);

		uint32 Num = 0;
		if (!Count(Num, MinBytes)) return false;
		for (uint32 Index = 0; Index < Num; ++Index)
		{
			T Value{};
			if (!Transfer(*this, Value)) return Fail();
			Values.Add(std::move(Value));
		}
		return true;
	}

	template <typename T, typename F>
	bool Array(const TArray<T>& Values, uint32, F Transfer)
	{
		if (!Archive.IsSaving() || !Scalar(static_cast<uint32>(Values.Num()))) return Fail();
		for (const T& Value : Values)
		{
			if (!Transfer(*this, Value)) return Fail();
		}
		return true;
	}

private:
	bool Fits(uint64 Size) const
	{
		const int64 Available = Remaining();
		return Available >= 0 && Size <= static_cast<uint64>(Available);
	}

	bool Fail()
	{
		Archive.SetError();
		return false;
	}

	FArchive& Archive;
	FBinaryArchiveFormatter Formatter;
};
