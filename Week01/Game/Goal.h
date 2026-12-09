#pragma once

#include "Core.h"
#include "gameObject.h"

#include <functional>

struct GameWorld;
class SceneManager;

class Goal : public GameObject
{
public:
	Goal(GameWorld& gameWorld, SceneManager& sceneManager, Texture2D texture);

	void Update(float deltaTime) override;
	void Render(Renderer& renderer) override;

	void SetCallback(std::function<void()> callback);

	inline AABB GetCollider() const {
		return AABB{
			Vec3f(m_location.x - m_scale.x * 0.5f, m_location.y - m_scale.y * 0.5f, m_location.z),
			Vec3f(m_location.x + m_scale.x * 0.5f, m_location.y + m_scale.y * 0.5f, m_location.z)
		};
	}

private:
	Texture2D m_texture;
	GameWorld& m_gameWorld;
	SceneManager& m_sceneManager;

	std::function<void()> m_colideCallback;

	bool m_isColliding = false;

	const float m_amplitude = 0.001f;
	const float m_frequency = 0.5f;
	float m_currentAngle = 0.0f;
};