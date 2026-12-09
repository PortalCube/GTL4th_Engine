#include "AudioPlayer.h"
#include "AudioContext.h"

float clamp(float value, float min, float max)
{
	if (value < min) { return min; }
	if (value > max) { return max; }
	return value;
}

void callback(void* pUserData, ma_sound* pSound)
{
	AudioPlayer* self = static_cast<AudioPlayer*>(pUserData);

	if (!self->m_clip) { return; }

	self->m_isPlaying = false;

	ma_sound* sound = self->m_clip->GetData();

	if (!self->m_isLoop)
	{
		if (--self->m_playCount > 0)
		{
			self->m_isPlaying = true;
			ma_sound_seek_to_pcm_frame(sound, 0);
			ma_sound_start(sound);
		}
	}

	if (self->m_callback)
	{
		self->m_callback(self->m_playCount);
	}
}

AudioPlayer::AudioPlayer(float volume, bool muted)
	: AudioPlayer(nullptr, volume, muted)
{
}

AudioPlayer::AudioPlayer(AudioClip* clip, float volume, bool isMuted)
	: m_clip{ clip }
	, m_volume{ volume }
	, m_muted{ isMuted }
{
	UpdateVolume();
}

AudioPlayer::~AudioPlayer()
{
	if (m_clip)
	{
		Stop();
	}
}

void AudioPlayer::PlayInternal(int playCount, bool isLoop)
{
	if (!m_clip) { return; }

	m_isLoop = false;
	m_playCount += playCount;
	m_isPlaying = true;

	ma_sound* sound = m_clip->GetData();
	
	ma_sound_seek_to_pcm_frame(sound, 0);
	ma_sound_set_end_callback(sound, &callback, static_cast<void*>(this));
	ma_sound_set_looping(sound, isLoop);
	ma_sound_start(sound);
}

void AudioPlayer::Play(int playCount)
{
	PlayInternal(playCount, false);
}

void AudioPlayer::PlayLoop()
{
	PlayInternal(0, true);
}

void AudioPlayer::PlayOneShot()
{
	if (!m_clip) { return; }

	m_isLoop = false;
	m_playCount = 0;

	ma_sound* sound = m_clip->GetData();

	ma_sound_seek_to_pcm_frame(sound, 0);
	ma_sound_set_looping(sound, false);
	ma_sound_set_end_callback(sound, nullptr, nullptr);
	ma_sound_start(sound);
}

void AudioPlayer::Stop()
{
	if (!m_clip || !m_isPlaying) { return; }

	m_isLoop = false;
	m_playCount = 0;

	ma_sound* sound = m_clip->GetData();

	ma_sound_seek_to_pcm_frame(sound, 0);
	ma_sound_stop(sound);
}

void AudioPlayer::SetVolume(float value)
{
	m_volume = clamp(value, 0.0f, 1.0f);
	UpdateVolume();
}

void AudioPlayer::SetMuted(bool value)
{
	m_muted = value;
	UpdateVolume();
}

void AudioPlayer::SetEndCallback(std::function<void(int)> callback)
{
	m_callback = callback;
}

void AudioPlayer::ClearEndCallback()
{
	m_callback = nullptr;
}

void AudioPlayer::SetClip(AudioClip* clip)
{
	Stop(); // 기존 상태 정리
	m_clip = clip;
	UpdateVolume();
}

void AudioPlayer::UpdateVolume()
{
	if (!m_clip) { return; }

	ma_sound* sound = m_clip->GetData();

	if (m_muted)
	{
		ma_sound_set_volume(sound, m_muted ? 0.0f : 1.0f);
	}
	else
	{
		ma_sound_set_volume(sound, m_volume);
	}
}
