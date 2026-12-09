#pragma once

#include <string>

#include "Resource.h"

class Image : public Resource<unsigned char*>
{
private:
	int m_width = 0;
	int m_height = 0;
	int m_channels = 0;

public:
	Image(std::string_view key, std::string_view path);

	// Image 리소스를 불러와 적재합니다.
	void Load();

	int GetWidth() const { return m_width; }
	int GetHeight() const { return m_height; }
	int GetChannels() const { return m_channels; }

	~Image();
};

