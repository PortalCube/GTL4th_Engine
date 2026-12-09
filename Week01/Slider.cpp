#include "Slider.h"

Slider::Slider()
	: m_value{ 0.0f }
{
}

void Slider::Update(float deltaTime)
{
	// Nothing to do
}

void HorizontalSlider::Render(Renderer& renderer)
{
	float maxSize = m_scale.x;
	float presentedSize = maxSize * m_value;

	renderer.DrawQuad(m_location, Vec3f(maxSize, m_scale.y, m_scale.z), m_backgroundColor);
	renderer.DrawQuad(Vec3f(m_location.x - (maxSize - presentedSize) * 0.5f, m_location.y, m_location.z), Vec3f(presentedSize, m_scale.y, m_scale.z), m_barColor);
}

void VerticalSlider::Render(Renderer& renderer)
{
	float maxSize = m_scale.y;
	float presentedSize = maxSize * m_value;

	renderer.DrawQuad(m_location, Vec3f(m_scale.x, maxSize, m_scale.z), m_backgroundColor);
	renderer.DrawQuad(Vec3f(m_location.x, m_location.y - (maxSize - presentedSize) * 0.5f, m_location.z), Vec3f(m_scale.x, presentedSize, m_scale.z), m_barColor);
}
