#include "Goal.h"
#include "GameWorld.h"
#include <Core.h>
#include <Scene.h>

#include <iostream>
#include <numbers>

Goal::Goal(GameWorld& gameWorld, SceneManager& sceneManager, Texture2D texture)
	: m_gameWorld{ gameWorld }
	, m_sceneManager{ sceneManager }
	, m_texture{ texture }
{
}

void Goal::Update(float deltaTime)
{
	AABB playerColider = m_gameWorld.player.GetCollider();
	AABB goalColider = GetCollider();

	if (IsColliding(playerColider, goalColider))
	{
		if (m_colideCallback)
		{
			m_colideCallback();
		}
	}

	constexpr float twoPi = 2.0f * std::numbers::pi_v<float>;
	m_currentAngle += (twoPi * m_frequency * deltaTime);

	if (m_currentAngle >= twoPi)
	{
		m_currentAngle = std::fmod(m_currentAngle, twoPi);
	}

	float yOffset = m_amplitude * std::sin(m_currentAngle);
	m_location.y += yOffset;
}

void Goal::Render(Renderer& renderer)
{
	renderer.DrawTexturedQuad(m_location, m_scale, Color4f(1.0f, 1.0f, 1.0f, 1.0f), m_texture);
}

void Goal::SetCallback(std::function<void()> callback)
{
	m_colideCallback = callback;
}
