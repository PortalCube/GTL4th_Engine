#pragma once
#include "AudioClip.h"
#include "Miniaudio.h"

#include <vector>
#include <unordered_map>
#include <functional>

class AudioContext;

class AudioPlayer
{
private:
	AudioContext* m_context = nullptr;
	float m_volume = 1.0f;
	bool m_muted = false;
	int m_playCount = 0;
	bool m_isLoop = false;
	bool m_isPlaying = false;

	AudioClip* m_clip;
	
	std::function<void(int)> m_callback;

public:
	AudioPlayer(float volume = 1.0f, bool muted = false);
	AudioPlayer(AudioClip* clip, float volume = 1.0f, bool muted = false);

	void Play(int playCount = 1);
	void PlayOneShot();
	void PlayLoop();

	void Stop();

	float GetVolume() const { return m_volume; }
	bool GetMuted() const { return m_muted; }

	void SetVolume(float value);
	void SetMuted(bool value);

	void SetEndCallback(std::function<void(int)> m_callback);
	void ClearEndCallback();

	// 새로운 오디오 클립으로 Player를 전환합니다.
	// 재생 중인 오디오는 즉시 정지됩니다.
	void SetClip(AudioClip* clip);
	AudioClip* GetClip() const { return m_clip; };

	friend void callback(void* pUserData, ma_sound* pSound);

	~AudioPlayer();

private:
	void PlayInternal(int playCount, bool isLoop);
	void UpdateVolume();

};
