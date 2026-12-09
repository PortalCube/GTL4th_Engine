#include "ResourceManager.h"

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include <Windows.h>
#include <string>
#include <format>
#include <stdexcept>

#include "WindowUtil.h"

#include "Core.h"

#include <iostream>

ResourceManager::ResourceManager(GraphicsContext& graphicsContext, AudioContext& audioContext)
	: m_graphicsContext{ graphicsContext }
	, m_audioContext{ audioContext }
{
}

// 리소스 초기화
// 에러 핸들링을 위해 별도 Initialize 함수 생성
void ResourceManager::Initialize()
{
	HRESULT result;

	// 1. DirectWrite Factory 생성
	result = DWriteCreateFactory(
		DWRITE_FACTORY_TYPE_SHARED,
		__uuidof(IDWriteFactory6),
		reinterpret_cast<IUnknown**>(&m_dWriteFactory)
	);

	if (FAILED(result))
	{
		throw std::runtime_error(std::format("Initialize: DWriteCreateFactory failed, {}", WindowUtil::GetErrorMessage(result)));
	}
}


// 텍스쳐 불러오기 (PNG, JPEG, BMP, GIF 등...)
void ResourceManager::LoadTexture2D(std::string_view key, std::string_view path)
{
	Image image{ key, path };
	image.Load();

	m_textures.push_back(std::make_unique<Texture2DAsset>(key, path, m_graphicsContext));
	m_textures.back()->Load(image);
}

// 사운드 불러오기 (WAV)
void ResourceManager::LoadAudioClip(std::string_view key, std::string_view path)
{
	m_audioClips.push_back(std::make_unique<AudioClip>(key, path));
	m_audioClips.back()->Load(&m_audioContext.GetEngine());
}

// 폰트 불러오기
void ResourceManager::LoadFont(std::string_view key, std::string_view path, std::string_view familyName, float fontSize)
{
	m_fonts.push_back(std::make_unique<Font>(key, path, familyName, fontSize));
	m_fonts.back()->Load(m_dWriteFactory);
}

// 사용하려는 텍스쳐 객체 포인터를 반환하는 함수
Texture2DAsset* ResourceManager::GetTexture2D(std::string_view key)
{
	for (auto& item : m_textures)
	{
		if (item->GetKey() == key)
		{
			return item.get();
		}
	}

	std::cout << "ERROR: 주어진 '" << key << "' 항목이 Texture2D에 존재하지 않습니다.\n";

	return nullptr;
}

// 사용하려는 오디오 객체 포인터를 반환하는 함수
AudioClip* ResourceManager::GetAudioClip(std::string_view key)
{
	for (auto& item : m_audioClips)
	{
		if (item->GetKey() == key)
		{
			return item.get();
		}
	}

	std::cout << "ERROR: 주어진 '" << key << "' 항목이 AudioClip에 존재하지 않습니다.\n";

	return nullptr;
}
// 사용하려는 폰트 객체 포인터를 반환하는 함수
Font* ResourceManager::GetFont(std::string_view key)
{
	for (auto& item : m_fonts)
	{
		if (item->GetKey() == key)
		{
			return item.get();
		}
	}

	std::cout << "ERROR: 주어진 '" << key << "' 항목이 Font에 존재하지 않습니다.\n";

	return nullptr;
}

void ResourceManager::Release()
{
	m_textures.clear();
	m_audioClips.clear();
	m_fonts.clear();
}
