#pragma once

#include "gameObject.h"
#include "json.hpp"

using json = nlohmann::json;

enum PlatformType
{
	PT_Fixed,
	PT_Moving,
	PT_Fading,
	PT_Switch
};

class Renderer;
class Player;
class ResourceManager;

class Platform : public GameObject
{
public:
	Platform(ResourceManager& resourceManager, const Vec3f& location, const Vec3f& scale, const Color4f& color, const std::string& textureKey);

	virtual void Update(float deltaTime) = 0;
	virtual void Render(Renderer& renderer);

	void SetLocation(const Vec3f& location);
	void SetScale(const Vec3f& scale);
	void SetColor(const Color4f& color);

	virtual json GetJson() const = 0;
	virtual PlatformType GetType() const = 0;

	Vec3f GetInitialLocation() const;
	Vec3f GetLocation() const;
	Vec3f GetScale() const;
	Color4f GetColor() const;
	Texture2D GetTexture() const;
	std::string GetTextureKey() const;

	virtual Vec3f GetVelocity() const { return Vec3f(); }

	bool IsActive() const;

	virtual void HandleCollided(const Player& player) {}
	virtual void HandlePlayerJump(const Player& player) {}

	inline AABB GetCollider() const {
		return AABB{
			Vec3f(m_location.x - m_scale.x * 0.5f, m_location.y - m_scale.y * 0.5f, m_location.z),
			Vec3f(m_location.x + m_scale.x * 0.5f, m_location.y + m_scale.y * 0.5f, m_location.z)
		};
	}

protected:
	const Vec3f m_initialLocation;
	Color4f m_color;
	Texture2D m_texture;
	std::string m_textureKey;

	bool m_isActive;

	void DrawTexture(Renderer& renderer, const Color4f& color, const Texture2D& texture);
};

class FixedPlatform : public Platform
{
public:
	FixedPlatform(ResourceManager& resourceManager, const Vec3f& location, const Vec3f& scale, const Color4f& color, const std::string& textureKey);

	virtual void Update(float deltaTime) override;

	virtual json GetJson() const override;
	virtual PlatformType GetType() const override { return PT_Fixed; }
};

class MovingPlatform : public Platform
{
public:
	MovingPlatform(ResourceManager& resourceManager, const Vec3f& location, const Vec3f& scale, const Color4f& color,
		const Vec3f& locationA, const Vec3f& locationB, float speed, float waitDelay, const std::string& textureKey);

	virtual void Update(float deltaTime) override;

	virtual json GetJson() const override;
	virtual PlatformType GetType() const override { return PT_Moving; }
	Vec3f GetLocationA() const;
	Vec3f GetLocationB() const;
	float GetSpeed() const;

	virtual Vec3f GetVelocity() const override;

private:
	Vec3f m_locationA;
	Vec3f m_locationB;
	float m_speed;
	float m_waitDelay;

	float m_elapsedTime = 0.0f;
	bool m_movingToA = true;
	bool m_isWaiting = false;
};

class FadingPlatform : public Platform
{
public:
	FadingPlatform(ResourceManager& resourceManager, const Vec3f& location, const Vec3f& scale, const Color4f& color,
		const Color4f& targetColor, float fadeDuration, float fadeDelay, const std::string& textureKey);

	virtual void Update(float deltaTime) override;
	virtual void HandleCollided(const Player& player) override;
	
	virtual json GetJson() const override;
	virtual PlatformType GetType() const override { return PT_Fading; }
	float GetFadeDuration() const;
	float GetFadeDelay() const;
private:
	float m_fadeDuration;
	float m_fadeDelay;
	Color4f m_initialColor;
	Color4f m_targetColor;

	bool m_isWaiting = false;
	bool m_isFading = false;
	float m_waitElapsedTime = 0.0f;
	float m_fadedElapsedTime = 0.0f;
};

class SwitchPlatform : public Platform
{
public:
	SwitchPlatform(ResourceManager& resourceManager, const Vec3f& location, const Vec3f& scale, const Color4f& color,
		const Color4f& targetColor, bool isTurnedOn, const std::string& textureKey);

	virtual void Update(float deltaTime) override;
	virtual void Render(Renderer& renderer) override;

	virtual void HandlePlayerJump(const Player& player) override;

	virtual json GetJson() const override;
	virtual PlatformType GetType() const override { return PT_Switch; }

private:
	Color4f m_initialColor;
	Color4f m_targetColor;
	bool m_isTurnedOn = true;
};