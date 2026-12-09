#include "SpriteAnimator.h"

void SpriteAnimator::SetAnimation(SpriteAnimation& animation)
{
	m_currentAnimation = &animation;
	m_elapsedTime = 0.0f;
}

void SpriteAnimator::Update(float deltaTime)
{
	if (!m_currentAnimation)
	{
		return;
	}

	int frameCount = static_cast<int>(m_currentAnimation->frames.size());
	m_normalizedTime = m_elapsedTime / m_currentAnimation->duration;

	m_currentFrameIndex = static_cast<int>(m_normalizedTime * frameCount);
	if (m_currentAnimation->loop)
	{
		m_currentFrameIndex %= frameCount;
	}
	else
	{
		if (m_currentFrameIndex >= frameCount)
		{
			m_currentFrameIndex = frameCount - 1;
		}
	}

	m_elapsedTime += deltaTime;
}