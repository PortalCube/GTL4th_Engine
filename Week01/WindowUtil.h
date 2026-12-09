#pragma once

#include <string>
#include <stdexcept>
#include <windows.h>

namespace WindowUtil
{
	std::string ToString(const std::wstring& wstr);
	std::wstring ToWString(const std::string& str);

	std::exception GetError(std::string_view prefixMessage, HRESULT hr);
	std::string GetErrorMessage(HRESULT hr);
	void DebugMessage(const std::string& str);

}