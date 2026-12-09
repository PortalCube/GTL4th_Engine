#include "GraphicsContext.h"


void GraphicsContext::Create(HWND hWindow)
{
	CreateDeviceAndSwapChain(hWindow);
	CreateFrameBuffer();
	Create2DDevice();
	Create2DFrameBuffer();
}

void GraphicsContext::CreateDeviceAndSwapChain(HWND hWindow)
{
	D3D_FEATURE_LEVEL featureLevels[] = { D3D_FEATURE_LEVEL_11_0 };

	DXGI_SWAP_CHAIN_DESC swapchaindesc = {};
	swapchaindesc.BufferDesc.Width = 0;
	swapchaindesc.BufferDesc.Height = 0;
	swapchaindesc.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	swapchaindesc.SampleDesc.Count = 1;
	swapchaindesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
	swapchaindesc.BufferCount = 2;
	swapchaindesc.OutputWindow = hWindow;
	swapchaindesc.Windowed = true;
	swapchaindesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;

	D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_DEBUG, featureLevels, ARRAYSIZE(featureLevels), D3D11_SDK_VERSION, &swapchaindesc, &m_swapChain, &m_device, nullptr, &m_deviceContext);

	m_swapChain->GetDesc(&swapchaindesc);

	m_frameBufferWidth = static_cast<float>(swapchaindesc.BufferDesc.Width);
	m_frameBufferHeight = static_cast<float>(swapchaindesc.BufferDesc.Height);
}

void GraphicsContext::Create2DDevice()
{
	IDXGIDevice* dxgiDevice = nullptr;
	m_device->QueryInterface(IID_PPV_ARGS(&dxgiDevice));

	D2D1_FACTORY_OPTIONS factoryOptions = {};

	ID2D1Factory1* d2dFactory = nullptr;
	D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factoryOptions, &d2dFactory);

	d2dFactory->CreateDevice(dxgiDevice, &m_d2dDevice);
	m_d2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &m_d2dDeviceContext);

	d2dFactory->Release();
	dxgiDevice->Release();
}

void GraphicsContext::CreateFrameBuffer()
{
	// (void**)&m_frameBuffer
	m_swapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&m_frameBuffer));

	D3D11_RENDER_TARGET_VIEW_DESC frameBufferRTVDesc = {};
	frameBufferRTVDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
	frameBufferRTVDesc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;

	m_device->CreateRenderTargetView(m_frameBuffer, &frameBufferRTVDesc, &m_frameBufferRTV);
}

void GraphicsContext::Create2DFrameBuffer()
{
	IDXGISurface* frameBufferSurface = nullptr;
	m_swapChain->GetBuffer(0, IID_PPV_ARGS(&frameBufferSurface));

	D2D1_BITMAP_PROPERTIES1 properties = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
	m_d2dDeviceContext->CreateBitmapFromDxgiSurface(frameBufferSurface, &properties, &m_d2dTargetBitmap);

	frameBufferSurface->Release();

	m_d2dDeviceContext->SetTarget(m_d2dTargetBitmap);
}

void GraphicsContext::ReleaseDeviceAndSwapChain()
{
	if (m_deviceContext)
	{
		m_deviceContext->Flush();
	}

	if (m_swapChain)
	{
		m_swapChain->Release();
		m_swapChain = nullptr;
	}

	if (m_device)
	{
		m_device->Release();
		m_device = nullptr;
	}

	if (m_deviceContext)
	{
		m_deviceContext->Release();
		m_deviceContext = nullptr;
	}
}

void GraphicsContext::Release()
{
	m_deviceContext->OMSetRenderTargets(0, nullptr, nullptr);

	Release2DFrameBuffer();
	Release2DDevice();
	ReleaseFrameBuffer();
	ReleaseDeviceAndSwapChain();
}

void GraphicsContext::ReleaseFrameBuffer()
{
	if (m_frameBuffer)
	{
		m_frameBuffer->Release();
		m_frameBuffer = nullptr;
	}

	if (m_frameBufferRTV)
	{
		m_frameBufferRTV->Release();
		m_frameBufferRTV = nullptr;
	}
}

void GraphicsContext::Release2DDevice()
{
	if (m_d2dDeviceContext)
	{
		m_d2dDeviceContext->Release();
		m_d2dDeviceContext = nullptr;
	}

	if (m_d2dDevice)
	{
		m_d2dDevice->Release();
		m_d2dDevice = nullptr;
	}
}

void  GraphicsContext::Release2DFrameBuffer()
{
	if (m_d2dDeviceContext)
	{
		m_d2dDeviceContext->SetTarget(nullptr);
	}

	if (m_d2dTargetBitmap)
	{
		m_d2dTargetBitmap->Release();
		m_d2dTargetBitmap = nullptr;
	}
}

void GraphicsContext::SwapBuffer()
{
	m_swapChain->Present(1, 0);
}

void GraphicsContext::ReleaseVertexBuffer(ID3D11Buffer* vertexBuffer)
{
	vertexBuffer->Release();
}

ID3D11Buffer* GraphicsContext::CreateIndexBuffer(UINT* indices, size_t count)
{
	D3D11_BUFFER_DESC indexBufferDesc = {};
	indexBufferDesc.ByteWidth = static_cast<UINT>(sizeof(UINT) * count);
	indexBufferDesc.Usage = D3D11_USAGE_DEFAULT;
	indexBufferDesc.BindFlags = D3D11_BIND_INDEX_BUFFER;

	D3D11_SUBRESOURCE_DATA indexBufferSRD = {};
	indexBufferSRD.pSysMem = indices;

	ID3D11Buffer* indexBuffer;
	m_device->CreateBuffer(&indexBufferDesc, &indexBufferSRD, &indexBuffer);

	return indexBuffer;
}

void GraphicsContext::ReleaseIndexBuffer(ID3D11Buffer* indexBuffer)
{
	indexBuffer->Release();
}

ID3D11Buffer* GraphicsContext::CreateConstantBuffer(size_t size)
{
	D3D11_BUFFER_DESC constantBufferDesc = {};
	constantBufferDesc.ByteWidth = size + 0xf & 0xfffffff0;
	constantBufferDesc.Usage = D3D11_USAGE_DYNAMIC;
	constantBufferDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
	constantBufferDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;

	ID3D11Buffer* constantBuffer;
	m_device->CreateBuffer(&constantBufferDesc, nullptr, &constantBuffer);

	return constantBuffer;
}

void GraphicsContext::ReleaseConstantBuffer(ID3D11Buffer* constantBuffer)
{
	constantBuffer->Release();
}

GraphicsShader GraphicsContext::CreateShader(const std::string& shaderPath, const std::vector<D3D11_INPUT_ELEMENT_DESC>& inputLayoutDesc)
{
	GraphicsShader shader;

	ID3DBlob* vertexShaderCSO;
	ID3DBlob* pixelShaderCSO;
	D3DCompileFromFile(std::wstring(shaderPath.begin(), shaderPath.end()).c_str(), nullptr, nullptr, "VSMain", "vs_5_0", 0, 0, &vertexShaderCSO, nullptr);
	D3DCompileFromFile(std::wstring(shaderPath.begin(), shaderPath.end()).c_str(), nullptr, nullptr, "PSMain", "ps_5_0", 0, 0, &pixelShaderCSO, nullptr);

	m_device->CreateVertexShader(vertexShaderCSO->GetBufferPointer(), vertexShaderCSO->GetBufferSize(), nullptr, &shader.vertex);
	m_device->CreatePixelShader(pixelShaderCSO->GetBufferPointer(), pixelShaderCSO->GetBufferSize(), nullptr, &shader.pixel);
	m_device->CreateInputLayout(inputLayoutDesc.data(), static_cast<UINT>(inputLayoutDesc.size()), vertexShaderCSO->GetBufferPointer(), vertexShaderCSO->GetBufferSize(), &shader.inputLayout);

	vertexShaderCSO->Release();
	pixelShaderCSO->Release();

	return shader;
}

void GraphicsContext::ReleaseShader(GraphicsShader& shader)
{
	if (shader.vertex) shader.vertex->Release();
	if (shader.pixel) shader.pixel->Release();
	if (shader.inputLayout) shader.inputLayout->Release();
	shader = {};
}

Texture2D GraphicsContext::CreateTexture2D(const void* data, UINT width, UINT height, DXGI_FORMAT format)
{
	D3D11_TEXTURE2D_DESC textureDesc = {};
	textureDesc.Width = width;
	textureDesc.Height = height;
	textureDesc.MipLevels = 1;
	textureDesc.ArraySize = 1;
	textureDesc.Format = format;
	textureDesc.SampleDesc.Count = 1;
	textureDesc.Usage = D3D11_USAGE_IMMUTABLE;
	textureDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

	UINT formatByteSize = GetByteSizeFromFormat(format);

	D3D11_SUBRESOURCE_DATA initialData{};
	initialData.pSysMem = data;
	initialData.SysMemPitch = formatByteSize * width;
	initialData.SysMemSlicePitch = formatByteSize * width * height;

	Texture2D texture{};

	m_device->CreateTexture2D(&textureDesc, &initialData, &texture.texture);
	
	D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc{};
	srvDesc.Format = textureDesc.Format;
	srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
	srvDesc.Texture2D.MostDetailedMip = 0;
	srvDesc.Texture2D.MipLevels = 1;

	m_device->CreateShaderResourceView(texture.texture, &srvDesc, &texture.srv);

	return texture;
}

void GraphicsContext::ReleaseTexture2D(Texture2D& texture)
{
	if (texture.texture) texture.texture->Release();
	if (texture.srv) texture.srv->Release();
	texture = {};
}
