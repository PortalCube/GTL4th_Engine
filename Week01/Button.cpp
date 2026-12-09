#include "Button.h"
#include "InputManager.h"

Button::Button(Vec3f position, Vec3f scale, Color4f color)
	: m_position{ position }
	, m_scale{ scale }
	, m_backgroundColor{ color }
{
}

void Button::Render(Renderer& renderer)
{
	D2D1_RECT_F normArea = GetArea();
	float left = (normArea.left + 1.0f) * 400;
	float right = (normArea.right + 1.0f) * 400;
	float top = (1.0f - normArea.top) * 400;
	float bottom = (1.0f - normArea.bottom) * 400;

	D2D1_RECT_F area = D2D1::RectF(left, top, right, bottom);

	if (m_texture.has_value())
	{
		renderer.DrawTexturedQuad(m_position, m_scale, { 1.0f, 1.0f, 1.0f, 1.0f }, m_texture.value());
	}
	else
	{
		renderer.DrawQuad(m_position, m_scale, m_backgroundColor);
	}
	renderer.DrawText(m_title, area, m_fontColor, *m_font, 24, HorizontalAlignment::Center, VerticalAlignment::Center);

	InputManager& io = InputManager::GetInstance();

	Point mousePoint = io.GetMousePosition();
	Vec2f mousePos = NormalizedScreenCoordinate({ static_cast<float>(mousePoint.x), static_cast<float>(mousePoint.y) }, { 0, 0 }, { 800, 800 });
	if (IsInside({ { m_position.x - m_scale.x / 2, m_position.y - m_scale.y / 2, 1.0f }, { m_position.x + m_scale.x / 2, m_position.y + m_scale.y / 2, 1.0f } }, mousePos))
	{
		renderer.DrawQuad(m_position, m_scale, Color4f{ 0.3f, 0.3f, 0.3f, 0.1f });
	}
}

void Button::RenderTexture(Renderer& renderer, const Texture2D& texture)
{
	renderer.DrawTexturedQuad(m_position, m_scale, { 1.0f, 1.0f, 1.0f, 1.0f }, texture);
}

void Button::SetTitle(std::wstring title, const Font* font, Color4f color)
{
	m_title = title;
	m_font = font;
	m_fontColor = color;
}

void Button::SetClickSound(AudioClip* clip, float volume)
{
	m_audioPlayer.SetClip(clip);
	m_audioPlayer.SetVolume(volume);
}

void Button::Update()
{
	InputManager& inputManager = InputManager::GetInstance();

	if (inputManager.GetMouseButtonUp(MouseButton::LEFT))
	{
		const Point point = inputManager.GetMousePosition();
		const Vec2f p = { static_cast<float>(point.x), static_cast<float>(point.y) };
		const Vec2f normalized = NormalizedScreenCoordinate(p, { 0, 0 }, { 800, 800 });
		const Vec3f min = { m_position.x - m_scale.x / 2, m_position.y - m_scale.y / 2, 1.0f };
		const Vec3f max = { m_position.x + m_scale.x / 2, m_position.y + m_scale.y / 2, 1.0f };

		if (IsInside({ min, max }, normalized))
		{
			// 사운드는 콜백 유무에 관계없이 재생
			m_audioPlayer.PlayOneShot();

			if (m_onTapEvent)
			{
				m_onTapEvent();
			}
		}
	}
}

D2D1_RECT_F Button::GetArea()
{
	const Vec3f min = { m_position.x - m_scale.x / 2, m_position.y + m_scale.y / 2, 1.0f };
	const Vec3f max = { m_position.x + m_scale.x / 2, m_position.y - m_scale.y / 2, 1.0f };

	return D2D1::RectF(min.x, min.y, max.x, max.y);
}