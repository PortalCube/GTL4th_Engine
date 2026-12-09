#pragma once

#include <string>
#include "dwrite_3.h"

#include "Resource.h"

class Font : public Resource<IDWriteTextFormat*>
{
private:
	IDWriteFactory6* m_dWriteFactory;

	std::string m_familyName;
	float m_fontSize;

public:
	Font(std::string_view key, std::string_view path, std::string_view familyName, float fontSize);

	void Load(IDWriteFactory6* dWriteFactory);

	IDWriteTextLayout* CreateTextLayout(const std::string& text, const D2D1_RECT_F& area) const;
	IDWriteTextLayout* CreateTextLayout(const std::wstring& text, const D2D1_RECT_F& area) const;

	~Font();
};

