#pragma once

#include "Miniaudio.h"
#include "Resource.h"

class AudioClip : public Resource<ma_sound*>
{
public:
	AudioClip(std::string_view key, std::string_view path)
		: Resource{ nullptr, key, path }
	{
	}

	void Load(ma_engine* engine);

	~AudioClip();
};

