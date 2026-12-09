#pragma once

#pragma comment(lib, "user32")
#pragma comment(lib, "d3d11")
#pragma comment(lib, "d3dcompiler")

#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>

#include "Core.h"

#pragma region
#pragma endregion

#undef DrawText

class GraphicsContext;
class Font;
class OrthoCamera;

class Renderer
{
private:
	enum class DeviceContextType
	{
		None,
		D2D,
		D3D,
	};

	struct MeshConstantBuffer
	{
		DirectX::XMMATRIX modelMatrix;
		DirectX::XMMATRIX viewProjectionMatrix;
		Color4f color;
		Vec4f uvOffsetScale;
		UINT hasTexture;
	};

	struct SamplerKey {
		D3D11_TEXTURE_ADDRESS_MODE addressU;
		D3D11_TEXTURE_ADDRESS_MODE addressV;

		bool operator==(const SamplerKey& other) const {
			return addressU == other.addressU && addressV == other.addressV;
		}
	};

	struct SamplerKeyHasher {
		std::size_t operator()(const SamplerKey& key) const {
			return std::hash<int>()(static_cast<int>(key.addressU)) ^ std::hash<int>()(static_cast<int>(key.addressV));
		}
	};
	
	GraphicsContext* m_context = nullptr;

	DeviceContextType m_lastDeviceContextType = DeviceContextType::None;

	ID3D11RasterizerState* m_rasterizerState = nullptr;
	ID3D11BlendState* m_alphaBlendState = nullptr;

	std::unordered_map<SamplerKey, ID3D11SamplerState*, SamplerKeyHasher> m_samplerStates;

	FLOAT m_clearColor[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
	D3D11_VIEWPORT m_viewportInfo = {};

	const OrthoCamera* m_orthoCamera = nullptr;

	GraphicsShader m_meshShader;
	ID3D11Buffer* m_meshConstantBuffer = nullptr;

	ID3D11Buffer* m_quadVertexBuffer = nullptr;		
	ID3D11Buffer* m_quadIndexBuffer = nullptr;

	ID2D1SolidColorBrush* m_brush = nullptr;

private:
	void CreateDefaultResources();
	void CreateMeshResources();
	void CreateQuadResources();
	void CreateTextResources();

	void ExpectDeviceContextType(DeviceContextType type);

	ID3D11SamplerState* GetOrCreateSamplerState(D3D11_TEXTURE_ADDRESS_MODE addressU, D3D11_TEXTURE_ADDRESS_MODE addressV);

public:
	void Create(GraphicsContext& context);
	void Release();

	void BeginFrame();
	void EndFrame();

	void SetEnvironment(const OrthoCamera& camera);

	void DrawQuad(const Vec3f& position, const Vec3f& size, const Color4f& color);
	void DrawTexturedQuad(const Vec3f& position, const Vec3f& size, const Color4f& color, const Texture2D& texture);
	void DrawTexturedQuad(const Vec3f& position, const Vec3f& size, const Color4f& color, const Texture2D& texture, const Vec4f& uvOffsetScale, D3D11_TEXTURE_ADDRESS_MODE addressU = D3D11_TEXTURE_ADDRESS_WRAP, D3D11_TEXTURE_ADDRESS_MODE addressV = D3D11_TEXTURE_ADDRESS_WRAP);
	void DrawText(const std::string& text, const D2D1_RECT_F& area, const Color4f& color, const Font& font, float fontSize, HorizontalAlignment hAlignment = HorizontalAlignment::Left, VerticalAlignment vAlignment = VerticalAlignment::Top);
	void DrawText(const std::wstring& text, const D2D1_RECT_F& area, const Color4f& color, const Font& font, float fontSize, HorizontalAlignment hAlignment = HorizontalAlignment::Left, VerticalAlignment vAlignment = VerticalAlignment::Top);
};
