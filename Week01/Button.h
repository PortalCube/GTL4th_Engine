#include <InputManager.h>
#include <Renderer.h>
#include <functional>
#include <ResourceManager.h>
#include <AudioPlayer.h>
#include <optional>
#include "Core.h"

#pragma once

class Button {
public:
	Button(Vec3f position, Vec3f scale, Color4f color);
	void Render(Renderer& renderer);
	void RenderTexture(Renderer& renderer, const Texture2D& texture);
	void Update();
	void SetTexture(const Texture2D& texture) { m_texture = texture; }
	void SetTitle(std::wstring title, const Font* font, Color4f color);
	void SetTapEvent(std::function<void()> event) { m_onTapEvent = std::move(event); }
	void SetClickSound(AudioClip* clip, float volume = 1.0f);

private:
	const Vec3f m_position;
	const Vec3f m_scale;
	Color4f m_backgroundColor;
	Color4f m_fontColor;

	std::optional<Texture2D> m_texture;
	
	std::wstring m_title = L"";
	const Font* m_font = nullptr;
	std::function<void()> m_onTapEvent {};

	D2D1_RECT_F GetArea();

	AudioPlayer m_audioPlayer;
};