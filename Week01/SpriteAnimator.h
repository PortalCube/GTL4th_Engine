#pragma once

#include "Core.h"

struct SpriteFrame
{
	Texture2D texture;
	Vec4f uvOffsetScale = { 0.0f, 0.0f, 1.0f, 1.0f };
};

struct SpriteAnimation
{
	std::vector<SpriteFrame> frames;
	float duration;
	bool loop;
};

class SpriteAnimator 
{
public:
	void SetAnimation(SpriteAnimation& animation);

	void Update(float deltaTime);

	inline float GetNormalizedTime() const { return m_normalizedTime; }

	inline bool IsPlaying() const { return m_currentAnimation && m_normalizedTime <= 1.0f; }

	inline const SpriteFrame& GetCurrentFrame() const 
	{
		return m_currentAnimation->frames[m_currentFrameIndex];
	}

private:
	SpriteAnimation* m_currentAnimation = nullptr;

	float m_elapsedTime = 0.f;
	int m_currentFrameIndex = 0.f;
	float m_normalizedTime = 0.f;
};