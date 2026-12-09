#pragma once

#include "Core.h"
#include "gameObject.h"
#include "json.hpp"

struct GameWorld;
class SceneManager;

using json = nlohmann::json;

class Deadzone : public GameObject
{
public:
	Deadzone(const Vec3f& location, const Vec3f& scale);

	void Update(float deltaTime) override;
	void Render(Renderer& renderer) override;

	json GetJson() const;

	inline AABB GetCollider() const {
		return AABB{
			Vec3f(m_location.x - m_scale.x * 0.5f, m_location.y - m_scale.y * 0.5f, m_location.z),
			Vec3f(m_location.x + m_scale.x * 0.5f, m_location.y + m_scale.y * 0.5f, m_location.z)
		};
	} 

private:

};