#include "Platform.h"
#include "Renderer.h"
#include "Player.h"
#include "ResourceManager.h"

constexpr Vec3f DEFAULT_PLATFORM_LOCATION = { 0.0f, 0.0f, 0.0f };
constexpr Vec3f DEFAULT_PLATFORM_SCALE = { 1.0f, 1.0f, 1.0f };
constexpr Color4f DEFAULT_PLATFORM_COLOR = { 0.1f, 0.1f, 0.1f, 1.0f }; // Dark gray color
constexpr Color4f DEFAULT_PLATFORM_TARGET_COLOR = { 1.0f, 1.0f, 1.0f, 1.0f }; // White color

/*
Platform
*/
Platform::Platform(ResourceManager& resourceManager, const Vec3f& location, const Vec3f& scale, const Color4f& color, const std::string& textureKey)
	: GameObject(location, scale)
	, m_initialLocation(location)
	, m_color(color), m_isActive(true),
	m_textureKey(textureKey)
{
	m_texture = resourceManager.GetTexture2D(textureKey)->GetData();
}

void Platform::Render(Renderer& renderer)
{
	if (!m_isActive)
	{
		return;
	}

	DrawTexture(renderer, m_color, m_texture);
}

void Platform::DrawTexture(Renderer& renderer, const Color4f& color, const Texture2D& texture)
{
	float wrapingCountX;
	float wrapingCountY;

	if (m_scale.x > m_scale.y)
	{
		wrapingCountX = m_scale.x / m_scale.y;
		wrapingCountY = 1.0f;
	}
	else
	{
		wrapingCountX = 1.0f;
		wrapingCountY = m_scale.y / m_scale.x;
	}

	renderer.DrawTexturedQuad(m_location, m_scale, color, texture,
		Vec4f(0.0f, 0.0f, wrapingCountX, wrapingCountY), D3D11_TEXTURE_ADDRESS_WRAP, D3D11_TEXTURE_ADDRESS_WRAP);
}

void Platform::SetLocation(const Vec3f& location)
{
	m_location = location;
}

void Platform::SetScale(const Vec3f& scale)
{
	m_scale = scale;
}

void Platform::SetColor(const Color4f& color)
{
	m_color = color;
}

Vec3f Platform::GetInitialLocation() const
{
	return m_initialLocation;
}

Vec3f Platform::GetLocation() const
{
	return m_location;
}

Vec3f Platform::GetScale() const
{
	return m_scale;
}

Color4f Platform::GetColor() const
{
	return m_color;
}

Texture2D Platform::GetTexture() const
{
	return m_texture;
}

std::string Platform::GetTextureKey() const
{
	return m_textureKey;
}

bool Platform::IsActive() const
{
	return m_isActive;
}

/*
Fixed Platform
*/
FixedPlatform::FixedPlatform(ResourceManager& resourceManager, const Vec3f& location, const Vec3f& scale, const Color4f& color, const std::string& textureKey)
	: Platform(resourceManager, location, scale, color, textureKey)
{
}

void FixedPlatform::Update(float deltaTime)
{
	// Fixed platform does not move, so no update is needed
}

json FixedPlatform::GetJson() const
{
	return json{
		{"type", PT_Fixed},
		{"location", {m_initialLocation.x, m_initialLocation.y, m_initialLocation.z}},
		{"scale", {m_scale.x, m_scale.y, m_scale.z}},
		{"color", {m_color.r, m_color.g, m_color.b, m_color.a}},
		{"textureKey", m_textureKey}
	};
}

/*
Moving Platform
*/

MovingPlatform::MovingPlatform(ResourceManager& resourceManager, const Vec3f& location, const Vec3f& scale, const Color4f& color,
	const Vec3f& locationA, const Vec3f& locationB, float speed, float waitDelay, const std::string& textureKey)
	: Platform(resourceManager, location, scale, color, textureKey)
	, m_locationA(locationA), m_locationB(locationB), m_speed(speed)
	, m_waitDelay(waitDelay)
{
}

json MovingPlatform::GetJson() const
{
	return json{
		{"type", PT_Moving},
		{"location", {m_initialLocation.x, m_initialLocation.y, m_initialLocation.z}},
		{"scale", {m_scale.x, m_scale.y, m_scale.z}},
		{"color", {m_color.r, m_color.g, m_color.b, m_color.a}},
		{"textureKey", m_textureKey},
		{"locationA", {m_locationA.x, m_locationA.y, m_locationA.z}},
		{"locationB", {m_locationB.x, m_locationB.y, m_locationB.z}},
		{"speed", m_speed},
		{"waitDelay", m_waitDelay},
	};
}

void MovingPlatform::Update(float deltaTime)
{
	Vec3f direction = m_movingToA
		? (m_locationA - m_location).Normalize()
		: (m_locationB - m_location).Normalize();

	Vec3f movement = direction * m_speed * deltaTime;

	if (m_isWaiting)
	{
		m_elapsedTime += deltaTime;
		if (m_elapsedTime >= m_waitDelay)
		{
			m_isWaiting = false;
			m_elapsedTime = 0.0f;
		}
		else
		{
			return; // Still waiting, do not move
		}

	}

	// if the platform has reached or passed its target location, switch direction and start waiting
	if (m_movingToA && Vec3f::Dot(direction, (m_locationA - m_location - movement)) <= 0.0f)
	{
		//m_location = m_locationA;
		m_movingToA = false;
		m_isWaiting = true;
	}
	else if (!m_movingToA && Vec3f::Dot(direction, (m_locationB - m_location - movement)) <= 0.0f)
	{
		//m_location = m_locationB;
		m_movingToA = true;
		m_isWaiting = true;
	}

	Translate(movement);

}

Vec3f MovingPlatform::GetLocationA() const
{
	return m_locationA;
}

Vec3f MovingPlatform::GetLocationB() const
{
	return m_locationB;
}

float MovingPlatform::GetSpeed() const
{
	return m_speed;
}

Vec3f MovingPlatform::GetVelocity() const
{
	if (m_isWaiting)
	{
		return Vec3f(); // No movement while waiting
	}

	return m_movingToA
		? (m_locationA - m_location).Normalize() * m_speed
		: (m_locationB - m_location).Normalize() * m_speed;
}

/*
Fading Platform
*/

FadingPlatform::FadingPlatform(ResourceManager& resourceManager, const Vec3f& location, const Vec3f& scale, const Color4f& color,
	const Color4f& targetColor, float fadeDuration, float fadeDelay, const std::string& textureKey)
	: Platform(resourceManager, location, scale, color, textureKey)
	, m_initialColor(color)
	, m_targetColor(targetColor)
	, m_fadeDuration(fadeDuration), m_fadeDelay(fadeDelay)
{
}

void FadingPlatform::Update(float deltaTime)
{
	if (!m_isActive)
	{
		return;
	}

	if (!m_isWaiting)
	{
		return;
	}

	if (m_isFading) // Fading in progress
	{
		m_fadedElapsedTime += deltaTime;
		Color4f newColor = {
			m_initialColor.r + (m_targetColor.r - m_initialColor.r) * (m_fadedElapsedTime / m_fadeDuration),
			m_initialColor.g + (m_targetColor.g - m_initialColor.g) * (m_fadedElapsedTime / m_fadeDuration),
			m_initialColor.b + (m_targetColor.b - m_initialColor.b) * (m_fadedElapsedTime / m_fadeDuration),
			m_initialColor.a + (m_targetColor.a - m_initialColor.a) * (m_fadedElapsedTime / m_fadeDuration)
		};
		SetColor(newColor);

		if (m_fadedElapsedTime >= m_fadeDuration)
		{
			m_isActive = false; // Platform is now invisible and inactive
		}
	}

	if (m_waitElapsedTime < m_fadeDelay) // Waiting before starting to fade
	{
		m_waitElapsedTime += deltaTime;
		return;
	}

	// Start fading if not already fading and the wait time has passed
	m_isFading = true;
}

void FadingPlatform::HandleCollided(const Player& player)
{
	m_isWaiting = true;
}

json FadingPlatform::GetJson() const
{
	return json{
		{"type", PT_Fading},
		{"location", {m_initialLocation.x, m_initialLocation.y, m_initialLocation.z}},
		{"scale", {m_scale.x, m_scale.y, m_scale.z}},
		{"color", {m_initialColor.r, m_initialColor.g, m_initialColor.b, m_initialColor.a}},
		{"textureKey", m_textureKey},
		{"targetColor", {m_targetColor.r, m_targetColor.g, m_targetColor.b, m_targetColor.a}},
		{"fadeDuration", m_fadeDuration},
		{"fadeDelay", m_fadeDelay}
	};
}

float FadingPlatform::GetFadeDuration() const
{
	return m_fadeDuration;
}

float FadingPlatform::GetFadeDelay() const
{
	return m_fadeDelay;
}


/*
Switch Platform
*/
SwitchPlatform::SwitchPlatform(ResourceManager& resourceManager, const Vec3f& location, const Vec3f& scale, const Color4f& color,
	const Color4f& targetColor, bool isTurnedOn, const std::string& textureKey)
	: Platform(resourceManager, location, scale, color, textureKey)
	, m_initialColor(color)
	, m_targetColor(targetColor)
	, m_isTurnedOn(isTurnedOn)
{
}

void SwitchPlatform::Update(float deltaTime)
{
	// Switch platform does not have any time-based behavior, so no update is needed
}

void SwitchPlatform::Render(Renderer& renderer)
{
	DrawTexture(renderer, m_isTurnedOn ? m_initialColor : m_targetColor, m_texture);
}

void SwitchPlatform::HandlePlayerJump(const Player& player)
{
	if (m_isTurnedOn)
	{
		m_isTurnedOn = false;
		m_color = m_targetColor;
		m_isActive = false; // Disable collision when switched off
	}
	else
	{
		m_isTurnedOn = true;
		m_color = m_initialColor;
		m_isActive = true; // Enable collision when switched on
	}
}

json SwitchPlatform::GetJson() const
{
	return json{
		{"type", PT_Switch},
		{"location", {m_initialLocation.x, m_initialLocation.y, m_initialLocation.z}},
		{"scale", {m_scale.x, m_scale.y, m_scale.z}},
		{"color", {m_initialColor.r, m_initialColor.g, m_initialColor.b, m_initialColor.a}},
		{"textureKey", m_textureKey},
		{"targetColor", {m_targetColor.r, m_targetColor.g, m_targetColor.b, m_targetColor.a}},
		{"isTurnedOn", m_isTurnedOn}
	};
}
