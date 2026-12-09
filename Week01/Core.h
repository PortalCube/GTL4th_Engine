#pragma once

#pragma comment(lib, "user32")
#pragma comment(lib, "d3d11")
#pragma comment(lib, "d3dcompiler")
#pragma comment(lib, "d2d1")

#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <d2d1_1.h>
#include <DirectXMath.h>
#include <dwrite_3.h>

#include <math.h>
#include <string>
#include <vector>
#include <algorithm>
#include <iostream>
#include <unordered_map>

enum ETypePrimitive
{
	EPT_Sphere,
	EPT_Max,
};

enum class HorizontalAlignment {
	Left,
	Center,
	Right
};

enum class VerticalAlignment {
	Top,
	Center,
	Bottom
};

struct FRectangle
{
	float left = 0.0f;
	float right = 0.0f;
	float bottom = 0.0f;
	float top = 0.0f;
};

struct Color4f {
	float r = 0.0f;
	float g = 0.0f;
	float b = 0.0f;
	float a = 1.0f;
};

struct Vec2f {
	float x, y;

	Vec2f(float xy)
		: x{ xy }
		, y{ xy }
	{
	}

	Vec2f(float _x = 0.0f, float _y = 0.0f)
		: x{ _x }
		, y{ _y }
	{
	}

	static float Distance(const Vec2f& first, const Vec2f& second)
	{
		return sqrtf(
			powf(first.x - second.x, 2) +
			powf(first.y - second.y, 2)
		);
	}

	float SqrMagnitude() const
	{
		return powf(x, 2) + powf(y, 2);
	}

	float Magnitude() const
	{
		return sqrtf(SqrMagnitude());
	}

	Vec2f Normalize() const
	{
		float magnitude = Magnitude();
		return Vec2f{ x / magnitude, y / magnitude };
	}
};

struct Vec3f
{
	float x, y, z;

	Vec3f()
		: x{ 0.0f }
		, y{ 0.0f }
		, z{ 0.0f }
	{
	}

	Vec3f(float xyz)
		: x{ xyz }
		, y{ xyz }
		, z{ xyz }
	{
	}

	constexpr Vec3f(float _x, float _y, float _z)
		: x{ _x }
		, y{ _y }
		, z{ _z }
	{
	}

	static float Distance(const Vec3f& first, const Vec3f& second)
	{
		return sqrtf(
			powf(first.x - second.x, 2) +
			powf(first.y - second.y, 2) +
			powf(first.z - second.z, 2)
		);
	}

	static float Dot(const Vec3f& first, const Vec3f& second)
	{
		return first.x * second.x + first.y * second.y + first.z * second.z;
	}

	float SqrMagnitude() const
	{
		return powf(x, 2) + powf(y, 2) + powf(z, 2);
	}

	float Magnitude() const
	{
		return sqrtf(SqrMagnitude());
	}

	Vec3f& Multiply(const Vec3f& other)
	{
		x *= other.x;
		y *= other.y;
		z *= other.z;

		return *this;
	}

	Vec3f Normalize() const
	{
		float magnitude = Magnitude();
		return Vec3f{ x / magnitude, y / magnitude, z / magnitude };
	}

	Vec3f operator-() const
	{
		return Vec3f{ -x, -y, -z };
	}

	Vec3f& operator+=(const Vec3f& other)
	{
		x += other.x;
		y += other.y;
		z += other.z;

		return *this;
	}

	Vec3f& operator*=(float other)
	{
		x *= other;
		y *= other;
		z *= other;

		return *this;
	}

	inline bool operator==(const Vec3f& other) const
	{
		return x == other.x && y == other.y && z == other.z;
	}
};

inline Vec3f operator*(const Vec3f& first, const float& second)
{
	return Vec3f{ first.x * second, first.y * second, first.z * second };
}

inline Vec3f operator/(const Vec3f& first, const float& second)
{
	return first * (1.0f / second);
}

inline Vec3f operator+(const Vec3f& first, const Vec3f& second)
{
	return Vec3f{ first.x + second.x, first.y + second.y, first.z + second.z };
}

inline Vec3f operator-(const Vec3f& first, const Vec3f& second)
{
	return first + (-second);
}

struct Vec4f
{
	float x, y, z, w;
	
	Vec4f(float _x = 0.0f, float _y = 0.0f, float _z = 0.0f, float _w = 1.0f)
		: x{ _x }
		, y{ _y }
		, z{ _z }
		, w{ _w }
	{
	}
};

struct Vertex
{
	Vec3f position;
	Vec2f uv;
};

struct AABB {
	Vec3f min;
	Vec3f max;

	AABB()
		: min{ 0.0f, 0.0f, 0.0f }
		, max{ 0.0f, 0.0f, 0.0f }
	{
	}

	AABB(const Vec3f& min, const Vec3f& max)
		: min{ min }
		, max{ max }
	{
	}
};

struct GraphicsShader {
	ID3D11VertexShader* vertex = nullptr;
	ID3D11PixelShader* pixel = nullptr;
	ID3D11InputLayout* inputLayout = nullptr;
};

struct Texture2D {
	ID3D11Texture2D* texture = nullptr;
	ID3D11ShaderResourceView* srv = nullptr;
};

#pragma endregion

#pragma region Constant Variables

constexpr FRectangle screen = { -1.0f, 1.0f, -1.0f, 1.0f };

constexpr int ScreenWidth = 800;
constexpr int ScreenHeight = 800;

constexpr int fps = 170;
constexpr double frameTime = 1000.0 / fps;

constexpr int minBallCount = 0;
constexpr int maxBallCount = 100;

constexpr float minSpeed = -0.5f;
constexpr float maxSpeed = 0.5f;

constexpr float minRadius = 0.02f;
constexpr float maxRadius = 0.10f;

constexpr float GravityScale = 0.98f * 6.0f;
constexpr Vec3f UpVec3f = { 0.0f, 1.0f, 0.0f };

#pragma endregion

#pragma region Vertex Datas

#pragma endregion

#pragma region Utility Functions

inline float clamp(float value, float minValue, float maxValue)
{
	return max(minValue, min(maxValue, value));
}

template <typename T>
void swap(T& a, T& b)
{
	T temp = a;
	a = b;
	b = temp;
} 

inline float randomRange(float min, float max)
{
	int range = static_cast<int>((max - min) * 1000) + 1;
	float value = (rand() % range) / 1000.0f;
	return min + value;
}

inline UINT GetByteSizeFromFormat(DXGI_FORMAT format)
{
	switch (format)
	{
	case DXGI_FORMAT_R32G32B32A32_FLOAT:
		return 16;
	case DXGI_FORMAT_R32G32B32_FLOAT:
		return 12;
	case DXGI_FORMAT_R16G16B16A16_FLOAT:
		return 8;
	case DXGI_FORMAT_R8G8B8A8_UNORM:
	case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
		return 4;
	case DXGI_FORMAT_R8G8B8A8_UINT:
		return 4;
	default:
		return 0; // Unknown format
	}
}

inline bool IsColliding(const AABB& a, const AABB& b)
{
	return a.min.x < b.max.x && a.max.x > b.min.x && a.min.y < b.max.y && a.max.y > b.min.y;
}

inline bool IsInside(const AABB& boundary, const Vec2f& point)
{
	return point.x >= boundary.min.x && point.x <= boundary.max.x
		&& point.y >= boundary.min.y && point.y <= boundary.max.y;
}

inline Vec2f NormalizedScreenCoordinate(const Vec2f point, Vec2f min, Vec2f max)
{
	float x = (std::clamp(point.x, min.x, max.x));
	float y = (std::clamp(point.y, min.y, max.y));
	float halfWidth = (max.x - min.x) / 2;
	float halfHeight = (max.y - min.y) / 2;
	float nx = (x / halfWidth) - 1.0f;
	float ny = 1.0f - (point.y / halfHeight);
	return Vec2f(nx, ny);
}

inline Vec3f WorldToScreen(const Vec3f& worldPos, const Vec2f& screenSize)
{
	float x = (worldPos.x + 1.0f) * 0.5f * screenSize.x;
	float y = (1.0f - (worldPos.y + 1.0f) * 0.5f) * screenSize.y;
	return Vec3f(x, y, 0.0f);
}

inline AABB GetBoundsFromTransform(const Vec3f& position, const Vec3f& scale)
{
	Vec3f halfScale = scale * 0.5f;
	return AABB{ position - halfScale, position + halfScale };
}

inline Vec3f Lerp(const Vec3f& start, const Vec3f& end, float t)
{
	return start + (end - start) * t;
}

inline Vec2f RandomPointInCircle(float radius)
{
	float rndRadius = randomRange(0.0f, 1.0f);
	Vec2f rndPoint = { randomRange(-1.0f, 1.0f), randomRange(-1.0f, 1.0f) };
	return Vec2f(rndPoint.x * rndRadius * radius, rndPoint.y * rndRadius * radius);
}

inline DWRITE_TEXT_ALIGNMENT ConvertToDWriteTextAlignment(HorizontalAlignment alignment)
{
	switch (alignment)
	{
	case HorizontalAlignment::Left:
		return DWRITE_TEXT_ALIGNMENT_LEADING;
	case HorizontalAlignment::Center:
		return DWRITE_TEXT_ALIGNMENT_CENTER;
	case HorizontalAlignment::Right:
		return DWRITE_TEXT_ALIGNMENT_TRAILING;
	default:
		return DWRITE_TEXT_ALIGNMENT_LEADING;
	}
}

inline DWRITE_PARAGRAPH_ALIGNMENT ConvertToDWriteParagraphAlignment(VerticalAlignment alignment)
{
	switch (alignment)
	{
	case VerticalAlignment::Top:
		return DWRITE_PARAGRAPH_ALIGNMENT_NEAR;
	case VerticalAlignment::Center:
		return DWRITE_PARAGRAPH_ALIGNMENT_CENTER;
	case VerticalAlignment::Bottom:
		return DWRITE_PARAGRAPH_ALIGNMENT_FAR;
	default:
		return DWRITE_PARAGRAPH_ALIGNMENT_NEAR;
	}
}