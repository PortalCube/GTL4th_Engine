#pragma once

#include <d3d11.h>
#include <wrl/client.h>
#include <memory>
#include <optional>

#include "Core.h"
#include "Renderer.h"

class GameObject
{
public:
	GameObject()
		: m_location(0.0f, 0.0f, 0.0f)
		, m_scale(1.0f, 1.0f, 1.0f)
	{
	}

	GameObject(const Vec3f& location)
		: m_location(location)
		, m_scale(1.0f, 1.0f, 1.0f)
	{
	}

	GameObject(const Vec3f& location, const Vec3f& scale)
		: m_location(location)
		, m_scale(scale)
	{
	}

	virtual ~GameObject() = default;

	// Update one frame of the game object
	virtual void Update(float deltaTime) = 0;
	virtual void Render(Renderer& renderer) = 0;

	inline void SetLocation(const Vec3f& location) { m_location = location; }
	inline void SetScale(const Vec3f& scale) { m_scale = scale; }
	
	inline const Vec3f& GetLocation() const { return m_location; }
	inline const Vec3f& GetScale() const { return m_scale; }

	// Translate the game object by a given translation vector
	inline void Translate(const Vec3f& translation) { m_location = m_location + translation; }

protected:
	Vec3f m_location;
	Vec3f m_scale;
};
