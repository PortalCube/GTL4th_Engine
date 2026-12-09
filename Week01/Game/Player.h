#pragma once

#include "Core.h"

#include "gameObject.h"
#include "SpriteAnimator.h"
#include "../AudioPlayer.h"

class GameWorld;
class ResourceManager;
class Platform;

enum class PlayerState {
	Idle,
	Move,
	Charge,
	Jump
};

class Player : public GameObject
{
public:
	void Initialize(GameWorld& gameWorld, ResourceManager& resourceManager);

	void Update(float deltaTime) override;
	void Render(Renderer& renderer) override;

	inline float GetMaxJumpPower() const {
		return MaxJumpVerticalVelocity;
	}

	inline float GetJumpPower() const {
		return m_timePressedTime / MaxJumpPressedTime * MaxJumpVerticalVelocity;
	}

	inline Vec3f GetCenterPosition() const {
		return Vec3f(m_location.x, m_location.y + m_scale.y * 0.5f, m_location.z);
	}

	inline AABB GetCollider() const {
		return AABB{
			Vec3f(m_location.x - m_scale.x * 0.5f, m_location.y, m_location.z),
			Vec3f(m_location.x + m_scale.x * 0.5f, m_location.y + m_scale.y * 0.85, m_location.z)
		};
	}

	inline void SetVelocity(const Vec3f& velocity) { m_velocity = velocity; }
	inline const Vec3f& GetVelocity() const { return m_velocity; }

	inline bool GetShowTrajectory() const { return m_showTrajectory; }
	void SetShowTrajectory(bool value);

private:
	void HandleInput(float deltaTime);
	void DispatchJumpEvent();
	void GetTrajectory(int direction);

	bool HandleCollision(std::shared_ptr<Platform> platform);
	void SetAnimation(ResourceManager& resourceManager);
	void SetPlayerState(const PlayerState newState);

private:
	constexpr static float ColliderBorderWidth = 0.001f;

	constexpr static float MoveSpeed = 0.5f;

	constexpr static float MaxJumpPressedTime = 1.0f;
	constexpr static float MaxJumpHorizontalVelocity = 0.6f;	
	constexpr static float MaxJumpVerticalVelocity = 2.5f;
	
	GameWorld* m_gameWorld;

	std::shared_ptr<Platform> m_currentPlatform;

	float m_timePressedTime;

	bool m_facingRight;
	Vec3f m_velocity;
	Vec3f m_lastJumpPosition;

	bool m_showTrajectory = false;

	PlayerState m_state = PlayerState::Idle;

	SpriteAnimation m_idleAnimation;
	SpriteAnimation m_moveAnimation;
	SpriteAnimation m_chargeAnimation;
	SpriteAnimation m_jumpAnimation;
	SpriteAnimation m_dustAnimation;

	SpriteAnimator m_spriteAnimator;
	SpriteAnimator m_dustAnimator;

	AudioClip* m_jumpBeginAudioClip;
	AudioClip* m_jumpEndAudioClip;
	AudioClip* m_landingAudioClip;

	AudioPlayer m_audioPlayer;

	std::vector<Vec3f> m_trajectoryPointList;
};