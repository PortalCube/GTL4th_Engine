#include "AudioClip.h"

#include <iostream>
#include <stdexcept>
#include <string>
#include <format>

void AudioClip::Load(ma_engine* engine)
{
	ma_result result;
	m_data = new ma_sound{};

	result = ma_sound_init_from_file(engine, m_path.data(), 0, nullptr, nullptr, m_data);

	std::cout << m_path << ": " << result << '\n';
	
	if (result != MA_SUCCESS)
	{
		int code = static_cast<int>(result);
		throw std::runtime_error(std::format("Failed to initalize sound. code: {}", code));
	}
}

AudioClip::~AudioClip()
{
	if (m_data)
	{
		ma_sound_uninit(m_data);
		delete m_data;
	}
}
