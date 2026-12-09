#pragma once

#include "Miniaudio.h"

class AudioContext
{
private:
	ma_engine m_engine;

public:
	void Initialize();
	void Release();

	ma_engine& GetEngine() { return m_engine;  }
};

