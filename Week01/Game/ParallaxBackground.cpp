#include "ParallaxBackground.h"
#include "Renderer.h"
#include "GameObject.h"

void ParallaxBackground::AddLayer(const BackgroundLayer& layer)
{
	m_layers.push_back(layer);

	auto& instance = m_layerInstances.emplace_back();
	instance.offsetX = layer.initialOffset.x;
	instance.offsetY = layer.initialOffset.y;
}

void ParallaxBackground::Update(float deltaTime, const Vec2f& movement)
{
	for (size_t i = 0; i < m_layers.size(); ++i)
	{
		const BackgroundLayer& layer = m_layers[i];
		BackgroundLayerInstance& instance = m_layerInstances[i];
		instance.offsetX += movement.x * layer.parallaxFactor * deltaTime;
		instance.offsetY += movement.y * layer.parallaxFactor * deltaTime;
	}
}

void ParallaxBackground::Render(Renderer& renderer)
{
	for (size_t i = 0; i < m_layers.size(); ++i)
	{
		const BackgroundLayer& layer = m_layers[i];
		const BackgroundLayerInstance& instance = m_layerInstances[i];
		Vec3f position = m_pivot;
		position.x += instance.offsetX;
		position.y += instance.offsetY;
		renderer.DrawTexturedQuad(position, layer.size, { 1.0f, 1.0f, 1.0f, 1.0f }, layer.texture);
	}
}