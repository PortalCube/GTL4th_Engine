#include "Texture2DWrapper.h"

#include "GraphicsContext.h"

Texture2DAsset::Texture2DAsset(std::string_view key, std::string_view path, GraphicsContext& graphicsContext)
	: Resource{ Texture2D{}, key, path }
	, m_graphicsContext{ graphicsContext }
{
}

void Texture2DAsset::Load(const Image& image)
{
	m_data = m_graphicsContext.CreateTexture2D(image.GetData(), image.GetWidth(), image.GetHeight(), DXGI_FORMAT_R8G8B8A8_UNORM_SRGB);
}

Texture2DAsset::~Texture2DAsset()
{
	m_graphicsContext.ReleaseTexture2D(m_data);
}
