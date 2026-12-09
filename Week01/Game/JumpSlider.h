#pragma once

#include "Core.h"
#include "GameObject.h"
#include "Slider.h"
#include "Player.h"

class JumpSlider : public GameObject {
public:
	JumpSlider(Player& player);

	void Update(float deltaTime) override;
	void Render(Renderer& renderer) override;

private:
	Player& m_player;

	VerticalSlider m_slider;
};