#pragma once

#include "Core.h"
#include "gameObject.h"

class Slider : public GameObject {
public:
	Slider();

	void Update(float deltaTime) override;
	virtual void Render(Renderer& renderer) = 0;

	inline void SetValue(float newValue) { m_value = newValue; }
	inline float GetValue() const { return m_value; }
	inline void SetBackgroundColor(const Color4f& color) { m_backgroundColor = color; }
	inline void SetBarColor(const Color4f& color) { m_barColor = color; }

protected:
	float m_value;

	Color4f m_backgroundColor = Color4f(0.5f, 0.5f, 0.5f, 1.0f);
	Color4f m_barColor = Color4f(0.0f, 0.5f, 0.0f, 1.0f);
};

class HorizontalSlider : public Slider {
public:
	void Render(Renderer& renderer) override;
};

class VerticalSlider : public Slider {
public:
	void Render(Renderer& renderer) override;
};