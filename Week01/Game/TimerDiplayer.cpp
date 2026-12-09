#include "TimerDiplayer.h"
#include "ResourceManager.h"
#include <format>

TimerDisplayer::TimerDisplayer(ResourceManager& resourceManager)
{
	m_font = resourceManager.GetFont("Font_Main");

	m_timeAnimation.frames = {
		{ resourceManager.GetTexture2D("Texture_SandClock1")->GetData() },
		{ resourceManager.GetTexture2D("Texture_SandClock1")->GetData() },
		{ resourceManager.GetTexture2D("Texture_SandClock1")->GetData() },
		{ resourceManager.GetTexture2D("Texture_SandClock1")->GetData() },
		{ resourceManager.GetTexture2D("Texture_SandClock1")->GetData() },
		{ resourceManager.GetTexture2D("Texture_SandClock1")->GetData() },
		{ resourceManager.GetTexture2D("Texture_SandClock1")->GetData() },
		{ resourceManager.GetTexture2D("Texture_SandClock1")->GetData() },
		{ resourceManager.GetTexture2D("Texture_SandClock1")->GetData() },
		{ resourceManager.GetTexture2D("Texture_SandClock1")->GetData() },
		{ resourceManager.GetTexture2D("Texture_SandClock1")->GetData() },
		{ resourceManager.GetTexture2D("Texture_SandClock1")->GetData() },
		{ resourceManager.GetTexture2D("Texture_SandClock2")->GetData() },
		{ resourceManager.GetTexture2D("Texture_SandClock3")->GetData() },
		{ resourceManager.GetTexture2D("Texture_SandClock4")->GetData() },
		{ resourceManager.GetTexture2D("Texture_SandClock5")->GetData() },
		{ resourceManager.GetTexture2D("Texture_SandClock7")->GetData() },
		{ resourceManager.GetTexture2D("Texture_SandClock8")->GetData() },
		{ resourceManager.GetTexture2D("Texture_SandClock1")->GetData() }
	};
	m_timeAnimation.duration = 0.6f;
	m_timeAnimation.loop = true;

	m_timeAnimator.SetAnimation(m_timeAnimation);
}

void TimerDisplayer::Update(float deltaTime)
{
	m_timeAnimator.Update(deltaTime);
}

void TimerDisplayer::Render(Renderer& renderer)
{
	SpriteFrame currentFrame = m_timeAnimator.GetCurrentFrame();

	AABB bounds = GetBoundsFromTransform(m_location, m_scale);
	
	Vec3f screenMin = WorldToScreen(Vec3f(bounds.min.x, bounds.max.y, 0.0f), Vec2f{ ScreenWidth, ScreenHeight});
	Vec3f screenMax = WorldToScreen(Vec3f(bounds.max.x, bounds.min.y, 0.0f), Vec2f{ ScreenWidth, ScreenHeight });

	D2D_RECT_F textArea = D2D1::RectF(
		screenMin.x, screenMin.y, screenMax.x, screenMax.y
	);

	//renderer.DrawQuad(m_location, m_scale, Color4f{ 0.0f, 0.1f, 0.6f, 1.0f });
	renderer.DrawQuad(m_location, m_scale, Color4f{ 1.0f, 0.0f, 0.8f, 0.7f });
	renderer.DrawQuad(m_location, Vec3f(m_scale.x * 0.98f, m_scale.y * 0.8f, 0.f), Color4f{0.9f, 0.9f, 0.9f, 0.7f});
	renderer.DrawText(std::format(L"{:.2f}", m_time), textArea, { 1.0f, 0.0f, 0.0f, 1.0f }, *m_font, 18, HorizontalAlignment::Center, VerticalAlignment::Center);

	float maxScale = max(m_scale.x, m_scale.y);

	const float iconRightPadding = 0.01f * maxScale;

	Vec3f iconPosition = m_location;
	iconPosition.x = bounds.min.x + iconRightPadding;

	renderer.DrawTexturedQuad(iconPosition, Vec3f(0.4f) * maxScale, Color4f{1.0f, 1.0f, 1.0f, 1.0f}, currentFrame.texture, currentFrame.uvOffsetScale);
}
