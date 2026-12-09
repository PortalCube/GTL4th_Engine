#include "AudioContext.h"
#include <stdexcept>
#include <format>

void AudioContext::Initialize()
{
    ma_result result = ma_engine_init(nullptr, &m_engine);

    if (result != MA_SUCCESS)
    {
        int code = static_cast<int>(result);
        throw std::runtime_error(std::format("Failed to initalize sound. code: {}", code));
    }
}

void AudioContext::Release()
{
    ma_engine_uninit(&m_engine);
}