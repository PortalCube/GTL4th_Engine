#pragma once

#include "Resource.h"
#include "Core.h"
#include "Image.h"

class GraphicsContext;

class Texture2DAsset : public Resource<Texture2D>
{
private:
	// 소멸자에서 사용할 용도
	GraphicsContext& m_graphicsContext;

public:
	Texture2DAsset(std::string_view key, std::string_view path, GraphicsContext& graphicsContext);

	void Load(const Image& image);

	~Texture2DAsset();
};