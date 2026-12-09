#include "WindowUtil.h"

#include <format>

// string_view를 쓸 수 있지만, 널 문자열로 끝난다는 보장이 없음 (예를 들어 string_view가 문자열의 일부를 가지고 올때)
// 일단은 const std::string& 으로 쓰는데, 언젠가 다시 생각해볼만한 문제 

std::string WindowUtil::ToString(const std::wstring& wstr)
{
	if (wstr.empty())
	{
		return "";
	}

	int sizeNeeded = WideCharToMultiByte(CP_UTF8, 0, &wstr[0], (int)wstr.size(), nullptr, 0, nullptr, nullptr);
	std::string result(sizeNeeded, 0);
	WideCharToMultiByte(CP_UTF8, 0, &wstr[0], (int)wstr.size(), &result[0], sizeNeeded, nullptr, nullptr);

	return result;
}

std::wstring WindowUtil::ToWString(const std::string& str)
{
	if (str.empty())
	{
		return L"";
	}

	int sizeNeeded = MultiByteToWideChar(CP_UTF8, 0, &str[0], (int)str.size(), nullptr, 0);
	std::wstring result(sizeNeeded, 0);
	MultiByteToWideChar(CP_UTF8, 0, &str[0], (int)str.size(), &result[0], sizeNeeded);

	return result;
}

std::exception WindowUtil::GetError(std::string_view prefixMessage, HRESULT hResult)
{
	return std::runtime_error(std::format("{}{}", prefixMessage, WindowUtil::GetErrorMessage(hResult)));
}

std::string WindowUtil::GetErrorMessage(HRESULT hResult)
{
	LPSTR messageBuffer = nullptr;
	size_t size = FormatMessageA(
		FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
		nullptr,
		hResult,
		MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
		(LPSTR)&messageBuffer,
		0,
		nullptr
	);

	if (size > 0)
	{
		return std::string{ messageBuffer };
	}
	else
	{
		return "Unknown Error";
	}
}

void WindowUtil::DebugMessage(const std::string& str)
{
	MessageBox(nullptr, ToWString(str).c_str(), L"", 0);
}
