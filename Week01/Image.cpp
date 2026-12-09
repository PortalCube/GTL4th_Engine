#include "Image.h"
#include "stb_image.h"

#include "WindowUtil.h"

Image::Image(std::string_view key, std::string_view path)
	: Resource{ nullptr, key, path }
{
}

void Image::Load()
{
	m_data = stbi_load(GetPath().data(), &m_width, &m_height, &m_channels, 4);
}

Image::~Image()
{
	if (m_data)
	{
		// note: 아래 함수는 단순히 free() 래퍼임
		stbi_image_free(m_data);
	}
}
