#pragma once

#include "Core.h"

class GraphicsContext {
private:
	ID3D11Device* m_device = nullptr;
	ID3D11DeviceContext* m_deviceContext = nullptr;

	ID2D1Device* m_d2dDevice = nullptr;
	ID2D1DeviceContext* m_d2dDeviceContext = nullptr;

	IDXGISwapChain* m_swapChain = nullptr;

	ID3D11Texture2D* m_frameBuffer = nullptr;
	ID3D11RenderTargetView* m_frameBufferRTV = nullptr;

	ID2D1Bitmap1* m_d2dTargetBitmap = nullptr;

	float m_frameBufferWidth = 0.0f;
	float m_frameBufferHeight = 0.0f;

private:
	void CreateDeviceAndSwapChain(HWND hWindow);
	void Create2DDevice();
	void CreateFrameBuffer();
	void Create2DFrameBuffer();

	void ReleaseDeviceAndSwapChain();
	void ReleaseFrameBuffer();
	void Release2DDevice();
	void Release2DFrameBuffer();

public:
	void Create(HWND hWindow);
	void Release();
	void SwapBuffer();

	template <typename T>
	ID3D11Buffer* CreateVertexBuffer(T* vertices, size_t count)
	{
		D3D11_BUFFER_DESC vertexBufferDesc = {};
		vertexBufferDesc.ByteWidth = static_cast<UINT>(sizeof(T) * count);
		vertexBufferDesc.Usage = D3D11_USAGE_DEFAULT;
		vertexBufferDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;

		D3D11_SUBRESOURCE_DATA vertexBufferSRD = {};
		vertexBufferSRD.pSysMem = vertices;

		ID3D11Buffer* vertexBuffer;
		m_device->CreateBuffer(&vertexBufferDesc, &vertexBufferSRD, &vertexBuffer);

		return vertexBuffer;
	}

	void ReleaseVertexBuffer(ID3D11Buffer* vertexBuffer);

	ID3D11Buffer* CreateIndexBuffer(UINT* indices, size_t count);
	void ReleaseIndexBuffer(ID3D11Buffer* indexBuffer);

	ID3D11Buffer* CreateConstantBuffer(size_t size);

	template <typename T>
	void UpdateConstantBuffer(ID3D11Buffer* constantBuffer, const T& data) 
	{
		D3D11_MAPPED_SUBRESOURCE constantBufferMSR;

		m_deviceContext->Map(constantBuffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &constantBufferMSR);
		memcpy(constantBufferMSR.pData, &data, sizeof(T));
		m_deviceContext->Unmap(constantBuffer, 0);
	}

	void ReleaseConstantBuffer(ID3D11Buffer* constantBuffer);

	GraphicsShader CreateShader(const std::string& shaderPath, const std::vector<D3D11_INPUT_ELEMENT_DESC>& inputLayoutDesc);
	void ReleaseShader(GraphicsShader& shader);

	Texture2D CreateTexture2D(const void* data, UINT width, UINT height, DXGI_FORMAT format);
	void ReleaseTexture2D(Texture2D& texture);

	inline ID3D11Device* GetDevice() const { return m_device; }
	inline ID3D11DeviceContext* GetDeviceContext() const { return m_deviceContext; }
	inline ID2D1Device* Get2DDevice() const { return m_d2dDevice; }
	inline ID2D1DeviceContext* Get2DDeviceContext() const { return m_d2dDeviceContext; }
	inline ID3D11RenderTargetView* GetFrameBufferRTV() const { return m_frameBufferRTV; }
	inline float GetFrameBufferWidth() const { return m_frameBufferWidth; }
	inline float GetFrameBufferHeight() const { return m_frameBufferHeight; }
};