#pragma once

#include "Core/Types.h"
#include <cstddef>

namespace SerializationUtils
{
	template <std::size_t Size>
	constexpr uint32 MakeMagicNumber(const char (&Bytes)[Size])
	{
		// 널 문자도 허용하기 위해 Size = 5도 받음
		static_assert(Size == 4 || Size == 5);

		// char 4개를 uint32로 패킹
		return
			(static_cast<uint32>(static_cast<uint8>(Bytes[0])) << 0) |
			(static_cast<uint32>(static_cast<uint8>(Bytes[1])) << 8) |
			(static_cast<uint32>(static_cast<uint8>(Bytes[2])) << 16) |
			(static_cast<uint32>(static_cast<uint8>(Bytes[3])) << 24);
	}
}
