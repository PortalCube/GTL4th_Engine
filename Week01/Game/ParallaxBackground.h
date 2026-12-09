#pragma once

#include "Core.h"

class Renderer;

struct BackgroundLayer
{
	Texture2D texture;
	float parallaxFactor;
	Vec3f initialOffset;
	Vec3f size;
};

class ParallaxBackground
{
public:
	inline void SetPivot(const Vec3f& pivot) { m_pivot = { pivot.x, pivot.y - 0.1f, pivot.z }; }

	void AddLayer(const BackgroundLayer& layer);

	void Update(float deltaTime, const Vec2f& movement);
	void Render(Renderer& renderer);

private:
	struct BackgroundLayerInstance 
	{
		float offsetX;
		float offsetY;
	};

	Vec3f m_pivot;

	std::vector<BackgroundLayer> m_layers;
	std::vector<BackgroundLayerInstance> m_layerInstances;
};