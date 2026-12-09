#pragma once

// 각종 외부 리소스 (Texture, Sound, Level File, ...)를 파일 시스템으로부터 불러와 메모리 상에서 리소스를 소유하고 쉽게 접근할 수 있도록 돕는 클래스입니다.

// 사용예시: ResourceManager.GetTexture2D(TextureKey::IT_Player) -> Image;

#include "dwrite_3.h"

#include <vector>
#include <memory>
#include <utility>
#include <string>

#include "Resource.h"
#include "Image.h"
#include "AudioClip.h"
#include "Font.h"
#include "Texture2DWrapper.h"

#include "GraphicsContext.h"
#include "AudioContext.h"

class ResourceManager
{
private:
	// 리소스는 보통 용량이 크므로 heap에 적재

	std::vector<std::unique_ptr<Texture2DAsset>> m_textures{};
	std::vector<std::unique_ptr<AudioClip>> m_audioClips{};
	std::vector<std::unique_ptr<Font>> m_fonts{};

	IDWriteFactory6* m_dWriteFactory;
	GraphicsContext& m_graphicsContext;
	AudioContext& m_audioContext;

public:
	ResourceManager(GraphicsContext& graphicsContext, AudioContext& audioContext);

	// 리소스 매니저를 초기화합니다.
	void Initialize();

	// 리소스를 로드합니다.
	void LoadTexture2D(std::string_view key, std::string_view path);
	void LoadFont(std::string_view key, std::string_view path, std::string_view familyName, float fontSize = 24.0f);
	void LoadAudioClip(std::string_view key, std::string_view path);

	// enum 대신 string 비교를 할 수도 있겠지만 속도를 위해 enum 사용
	Texture2DAsset* GetTexture2D(std::string_view key);
	Font* GetFont(std::string_view key);
	AudioClip* GetAudioClip(std::string_view key);

	// 현재 로드된 모든 리소스를 할당 해제합니다.
	void Release();
};

