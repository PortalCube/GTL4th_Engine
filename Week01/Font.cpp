#include "Font.h"

#include <string>
#include <format>
#include <stdexcept>

#include "WindowUtil.h"

#include "dwrite_3.h"

Font::Font(std::string_view key, std::string_view path, std::string_view familyName, float fontSize)
	: Resource{ nullptr, key, path }
	, m_familyName{ familyName }
	, m_fontSize{ fontSize }
{
}

void Font::Load(IDWriteFactory6* dWriteFactory)
{
	HRESULT result;

	// 1. FontSetBuilder 생성
	IDWriteFontSetBuilder1* fontSetBuilder;
	result = dWriteFactory->CreateFontSetBuilder(&fontSetBuilder);
	if (FAILED(result))
	{
		throw WindowUtil::GetError("LoadFont: CreateFontSetBuilder failed, ", result);
	}

	// 2. FontFile 불러오기
	IDWriteFontFile* fontFile;
	std::wstring path{ WindowUtil::ToWString(m_path) };
	result = dWriteFactory->CreateFontFileReference(path.c_str(), nullptr, &fontFile);
	if (FAILED(result))
	{
		throw WindowUtil::GetError("LoadFont: CreateFontFileReference failed, ", result);
	}

	// 3. FontSetBuilder에 FontFile 등록
	result = fontSetBuilder->AddFontFile(fontFile);
	if (FAILED(result))
	{
		throw WindowUtil::GetError("LoadFont: AddFontFile failed, ", result);
	}

	// 4. FontSetBuilder로 WriteFontSet 생성
	IDWriteFontSet* fontSet;
	result = fontSetBuilder->CreateFontSet(&fontSet);
	if (FAILED(result))
	{
		throw WindowUtil::GetError("LoadFont: CreateFontSet failed, ", result);
	}

	// 5. WriteFactory로 IDWriteFontCollection 생성
	IDWriteFontCollection2* fontCollection;
	result = dWriteFactory->CreateFontCollectionFromFontSet(
		fontSet,
		DWRITE_FONT_FAMILY_MODEL_TYPOGRAPHIC,
		&fontCollection
	);
	if (FAILED(result))
	{
		throw WindowUtil::GetError("LoadFont: CreateFontCollectionFromFontSet failed, ", result);
	}

	// 6. WriteFactory로 IDWriteTextFormat 생성
	std::wstring familyName{ WindowUtil::ToWString(m_familyName) };
	result = dWriteFactory->CreateTextFormat(
		familyName.c_str(),
		fontCollection,
		DWRITE_FONT_WEIGHT_REGULAR,
		DWRITE_FONT_STYLE_NORMAL,
		DWRITE_FONT_STRETCH_NORMAL,
		m_fontSize,
		L"ko-kr",
		&m_data
	);
	if (FAILED(result))
	{
		throw WindowUtil::GetError("LoadFont: CreateTextFormat failed, ", result);
	}

	fontSet->Release();
	fontSet = nullptr;

	fontFile->Release();
	fontFile = nullptr;

	fontSetBuilder->Release();
	fontSetBuilder = nullptr;

	m_dWriteFactory = dWriteFactory;
}

IDWriteTextLayout* Font::CreateTextLayout(const std::string& text, const D2D1_RECT_F& area) const
{
	const float width = area.right - area.left;
	const float height = area.bottom - area.top;

	IDWriteTextLayout* textLayout = nullptr;
	m_dWriteFactory->CreateTextLayout(
		std::wstring(text.begin(), text.end()).c_str(),
		static_cast<UINT32>(text.length()),
		m_data,
		width,
		height,
		&textLayout
	);

	return textLayout;
}

IDWriteTextLayout* Font::CreateTextLayout(const std::wstring& text, const D2D1_RECT_F& area) const
{
	const float width = area.right - area.left;
	const float height = area.bottom - area.top;

	IDWriteTextLayout* textLayout = nullptr;
	m_dWriteFactory->CreateTextLayout(
		text.c_str(),
		static_cast<UINT32>(text.length()),
		m_data,
		width,
		height,
		&textLayout
	);

	return textLayout;
}

Font::~Font()
{
	if (m_data)
	{
		m_data->Release();
		m_data = nullptr;
	}
}
