#include "Deadzone.h"

Deadzone::Deadzone(const Vec3f& location, const Vec3f& scale)
	: GameObject(location, scale)
{
}

void Deadzone::Update(float deltaTime)
{

}

void Deadzone::Render(Renderer& renderer)
{
	// Deadzone is invisible, so we don't render anything.
}

json Deadzone::GetJson() const
{
	return json{
		{"location", { m_location.x, m_location.y, m_location.z } },
		{"scale", { m_scale.x, m_scale.y, m_scale.z } }
	};
}
