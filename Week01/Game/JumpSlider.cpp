#include "JumpSlider.h"

JumpSlider::JumpSlider(Player& player)
	: m_player(player)
{
	m_slider.SetBackgroundColor(Color4f(0.5f, 0.5f, 0.5f, 1.0f));
	m_slider.SetBarColor(Color4f(0.0f, 0.5f, 0.0f, 1.0f));
}

void JumpSlider::Update(float deltaTime)
{
	m_slider.SetLocation(m_location);
	m_slider.SetScale(m_scale);

	float jumpPowerRatio = m_player.GetJumpPower() / m_player.GetMaxJumpPower();

	Vec3f startBarColor = Vec3f(0.0f, 0.5f, 0.0f);
	Vec3f endBarColor = Vec3f(1.0f, 0.0f, 0.0f);

	Vec3f finalColor = Vec3f(0.0f);

	if (jumpPowerRatio < 0.5f) {
		finalColor = startBarColor;
	}
	else {
		Vec2f rndPoint = RandomPointInCircle(0.01f);

		Vec3f jitterOffset = Vec3f(rndPoint.x, rndPoint.y, 0.0f);
		m_slider.SetLocation(m_location + jitterOffset);

		finalColor = Lerp(startBarColor, endBarColor, jumpPowerRatio);
	}
	
	m_slider.SetValue(jumpPowerRatio);
	m_slider.SetBarColor(Color4f(finalColor.x, finalColor.y, finalColor.z, 1.0f));

	m_slider.Update(deltaTime);
}

void JumpSlider::Render(Renderer& renderer)
{
	m_slider.Render(renderer);
}