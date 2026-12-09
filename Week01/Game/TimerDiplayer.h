#pragma once

#include "Core.h"
#include "GameObject.h"
#include "SpriteAnimator.h"
#include "Font.h"

class ResourceManager;

class TimerDisplayer : public GameObject
{
public:
	TimerDisplayer(ResourceManager& resourceManager);

	void Update(float deltaTime) override;
	void Render(Renderer& renderer) override;

	inline void SetTime(float time) { m_time = time; }

private:
	float m_time = 0.0f;

	Font* m_font = nullptr;

	SpriteAnimation m_timeAnimation;

	SpriteAnimator m_timeAnimator;
};