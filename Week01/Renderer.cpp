#include "Renderer.h"
#include "GraphicsContext.h"
#include "Font.h"
#include "OrthoCamera.h"

void Renderer::Create(GraphicsContext& context)
{
	m_context = &context;

	CreateDefaultResources();
	CreateMeshResources();
	CreateQuadResources();
	CreateTextResources();

	m_viewportInfo = { 0.0f, 0.0f, static_cast<float>(m_context->GetFrameBufferWidth()), static_cast<float>(m_context->GetFrameBufferHeight()), 0.0f, 1.0f };
}

void Renderer::CreateDefaultResources()
{
	ID3D11Device* device = m_context->GetDevice();

	D3D11_RASTERIZER_DESC rasterizerDesc = {};
	rasterizerDesc.FillMode = D3D11_FILL_SOLID;
	rasterizerDesc.CullMode = D3D11_CULL_NONE;

	device->CreateRasterizerState(&rasterizerDesc, &m_rasterizerState);

	D3D11_BLEND_DESC alphaBlendState = {};
	alphaBlendState.RenderTarget[0].BlendEnable = TRUE;
	alphaBlendState.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
	alphaBlendState.RenderTarget[0].DestBlend =D3D11_BLEND_INV_SRC_ALPHA;
	alphaBlendState.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
	alphaBlendState.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
	alphaBlendState.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
	alphaBlendState.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
	alphaBlendState.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
	
	device->CreateBlendState(&alphaBlendState, &m_alphaBlendState);
}

void Renderer::CreateMeshResources() 
{
	std::vector<D3D11_INPUT_ELEMENT_DESC> inputLayoutDesc = {
		{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, position), D3D11_INPUT_PER_VERTEX_DATA, 0},
		{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Vertex, uv), D3D11_INPUT_PER_VERTEX_DATA, 0 }
	};

	m_meshShader = m_context->CreateShader("Assets/Shader/Mesh.hlsl", inputLayoutDesc);

	m_meshConstantBuffer = m_context->CreateConstantBuffer(sizeof(MeshConstantBuffer)); // For example, a constant buffer for mesh data
}

void Renderer::CreateQuadResources()
{
	Vertex vertices[4] = {
		{ Vec3f(-0.5f, -0.5f, 0.0f), Vec2f(0.0f, 1.0f) },
		{ Vec3f(-0.5f,  0.5f, 0.0f), Vec2f(0.0f, 0.0f) },
		{ Vec3f(0.5f,  0.5f, 0.0f), Vec2f(1.0f, 0.0f) },
		{ Vec3f(0.5f, -0.5f, 0.0f), Vec2f(1.0f, 1.0f) }
	};

	UINT indices[6] = { 0, 1, 2, 0, 2, 3 };

	m_quadVertexBuffer = m_context->CreateVertexBuffer(vertices, 4);
	m_quadIndexBuffer = m_context->CreateIndexBuffer(indices, 6);
}

void Renderer::CreateTextResources() 
{
	m_context->Get2DDeviceContext()->CreateSolidColorBrush(D2D1::ColorF(D2D1::ColorF::White), &m_brush);
}

void  Renderer::Release()
{
	for (auto& pair : m_samplerStates)
	{
		pair.second->Release();
	}

	m_alphaBlendState->Release();

	m_context->ReleaseConstantBuffer(m_meshConstantBuffer);
	m_context->ReleaseShader(m_meshShader);
	m_context->ReleaseIndexBuffer(m_quadIndexBuffer);
	m_context->ReleaseVertexBuffer(m_quadVertexBuffer);

	if (m_rasterizerState)
	{
		m_rasterizerState->Release();
		m_rasterizerState = nullptr;
	}

	if (m_brush)
	{
		m_brush->Release();
		m_brush = nullptr;
	}
}

void Renderer::BeginFrame()
{
	ID3D11DeviceContext* deviceContext = m_context->GetDeviceContext();
	ID3D11RenderTargetView* frameBufferRTV = m_context->GetFrameBufferRTV();

	deviceContext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

	deviceContext->ClearRenderTargetView(frameBufferRTV, m_clearColor);
	deviceContext->RSSetViewports(1, &m_viewportInfo);
	deviceContext->RSSetState(m_rasterizerState);

	deviceContext->OMSetRenderTargets(1, &frameBufferRTV, nullptr);
	deviceContext->OMSetBlendState(nullptr, nullptr, 0xffffffff);
}

void Renderer::EndFrame()
{
	if (m_lastDeviceContextType == DeviceContextType::D2D)
	{
		m_context->Get2DDeviceContext()->EndDraw();
	}

	ID3D11DeviceContext* deviceContext = m_context->GetDeviceContext();
	ID3D11RenderTargetView* frameBufferRTV = m_context->GetFrameBufferRTV();

	deviceContext->OMSetRenderTargets(1, &frameBufferRTV, nullptr);

	m_lastDeviceContextType = DeviceContextType::None;
}

void Renderer::SetEnvironment(const OrthoCamera& camera)
{
	m_orthoCamera = &camera;
}

void Renderer::DrawQuad(const Vec3f& position, const Vec3f& size, const Color4f& color)
{
	ExpectDeviceContextType(DeviceContextType::D3D);

	MeshConstantBuffer constant;
	constant.modelMatrix = DirectX::XMMatrixScaling(size.x, size.y, 1.0f) * DirectX::XMMatrixTranslation(position.x, position.y, position.z);
	constant.viewProjectionMatrix = m_orthoCamera->GetViewProjectionMatrix();
	constant.color = color;
	constant.hasTexture = 0;
	m_context->UpdateConstantBuffer(m_meshConstantBuffer, constant);

	ID3D11DeviceContext* deviceContext = m_context->GetDeviceContext();

	deviceContext->IASetInputLayout(m_meshShader.inputLayout);
	deviceContext->OMSetBlendState(m_alphaBlendState, nullptr, 0xffffffff);
	
	deviceContext->VSSetShader(m_meshShader.vertex, nullptr, 0);
	deviceContext->PSSetShader(m_meshShader.pixel, nullptr, 0);
	
	deviceContext->VSSetConstantBuffers(0, 1, &m_meshConstantBuffer);
	deviceContext->PSSetConstantBuffers(0, 1, &m_meshConstantBuffer);

	// NOTE: Set the default sampler state for the pixel shader, this is necessary even if we are not using a texture, as the shader expects a sampler to be bound.
	ID3D11SamplerState* sampleState = GetOrCreateSamplerState(D3D11_TEXTURE_ADDRESS_WRAP, D3D11_TEXTURE_ADDRESS_WRAP);
	deviceContext->PSSetSamplers(0, 1, &sampleState);

	UINT stride = sizeof(Vertex);
	UINT offset = 0;
	deviceContext->IASetVertexBuffers(0, 1, &m_quadVertexBuffer, &stride, &offset);
	deviceContext->IASetIndexBuffer(m_quadIndexBuffer, DXGI_FORMAT_R32_UINT, 0);

	deviceContext->DrawIndexed(6, 0, 0);
}

void Renderer::DrawTexturedQuad(const Vec3f& position, const Vec3f& size, const Color4f& color, const Texture2D& texture)
{
	DrawTexturedQuad(position, size, color, texture, Vec4f(0.0f, 0.0f, 1.0f, 1.0f));
}

void Renderer::DrawTexturedQuad(const Vec3f& position, const Vec3f& size, const Color4f& color, const Texture2D& texture, const Vec4f& uvOffsetScale, D3D11_TEXTURE_ADDRESS_MODE addressU, D3D11_TEXTURE_ADDRESS_MODE addressV)
{
	ExpectDeviceContextType(DeviceContextType::D3D);

	MeshConstantBuffer constant;
	constant.modelMatrix = DirectX::XMMatrixScaling(size.x, size.y, 1.0f) * DirectX::XMMatrixTranslation(position.x, position.y, position.z);
	constant.viewProjectionMatrix = m_orthoCamera->GetViewProjectionMatrix();
	constant.color = color;
	constant.uvOffsetScale = uvOffsetScale;
	constant.hasTexture = 1;
	m_context->UpdateConstantBuffer(m_meshConstantBuffer, constant);

	ID3D11DeviceContext* deviceContext = m_context->GetDeviceContext();

	deviceContext->IASetInputLayout(m_meshShader.inputLayout);
	deviceContext->OMSetBlendState(m_alphaBlendState, nullptr, 0xffffffff);

	deviceContext->VSSetShader(m_meshShader.vertex, nullptr, 0);
	deviceContext->PSSetShader(m_meshShader.pixel, nullptr, 0);

	deviceContext->VSSetConstantBuffers(0, 1, &m_meshConstantBuffer);
	deviceContext->PSSetConstantBuffers(0, 1, &m_meshConstantBuffer);

	ID3D11SamplerState* sampleState = GetOrCreateSamplerState(addressU, addressV);
	deviceContext->PSSetSamplers(0, 1, &sampleState);
	deviceContext->PSSetShaderResources(0, 1, &texture.srv);

	UINT stride = sizeof(Vertex);
	UINT offset = 0;
	deviceContext->IASetVertexBuffers(0, 1, &m_quadVertexBuffer, &stride, &offset);
	deviceContext->IASetIndexBuffer(m_quadIndexBuffer, DXGI_FORMAT_R32_UINT, 0);

	deviceContext->DrawIndexed(6, 0, 0);
}

void Renderer::DrawText(const std::string& text, const D2D1_RECT_F& area, const Color4f& color, const Font& font, float fontSize, HorizontalAlignment horizontalAlignment, VerticalAlignment verticalAlignment)
{
	ExpectDeviceContextType(Renderer::DeviceContextType::D2D);

	m_brush->SetColor(D2D1::ColorF(color.r, color.g, color.b, color.a));

	ID2D1DeviceContext* deviceContext = m_context->Get2DDeviceContext();

	IDWriteTextLayout* textLayout = font.CreateTextLayout(text, area);
	textLayout->SetTextAlignment(ConvertToDWriteTextAlignment(horizontalAlignment));
	textLayout->SetParagraphAlignment(ConvertToDWriteParagraphAlignment(verticalAlignment));
	textLayout->SetFontSize(fontSize, DWRITE_TEXT_RANGE{ 0, static_cast<UINT32>(text.length()) });

	deviceContext->DrawTextLayout(
		D2D1::Point2F(area.left, area.top),
		textLayout,
		m_brush
	);

	textLayout->Release();
}

void Renderer::DrawText(const std::wstring& text, const D2D1_RECT_F& area, const Color4f& color, const Font& font, float fontSize, HorizontalAlignment horizontalAlignment, VerticalAlignment verticalAlignment)
{
	ExpectDeviceContextType(Renderer::DeviceContextType::D2D);

	m_brush->SetColor(D2D1::ColorF(color.r, color.g, color.b, color.a));

	ID2D1DeviceContext* deviceContext = m_context->Get2DDeviceContext();

	IDWriteTextLayout* textLayout = font.CreateTextLayout(text, area);
	textLayout->SetTextAlignment(ConvertToDWriteTextAlignment(horizontalAlignment));
	textLayout->SetParagraphAlignment(ConvertToDWriteParagraphAlignment(verticalAlignment));
	textLayout->SetFontSize(fontSize, DWRITE_TEXT_RANGE{ 0, static_cast<UINT32>(text.length()) });

	deviceContext->DrawTextLayout(
		D2D1::Point2F(area.left, area.top),
		textLayout,
		m_brush
	);

	textLayout->Release();
}

void Renderer::ExpectDeviceContextType(DeviceContextType type)
{
	if (m_lastDeviceContextType != type)
	{
		ID3D11DeviceContext* deviceContext = m_context->GetDeviceContext();
		ID2D1DeviceContext* d2dDeviceContext = m_context->Get2DDeviceContext();
		ID3D11RenderTargetView* frameBufferRTV = m_context->GetFrameBufferRTV();
		switch (type)
		{
		case DeviceContextType::D2D:
			deviceContext->OMSetRenderTargets(0, nullptr, nullptr);
			d2dDeviceContext->BeginDraw();
			break;
		case DeviceContextType::D3D:
			d2dDeviceContext->EndDraw();
			deviceContext->OMSetRenderTargets(1, &frameBufferRTV, nullptr);
			break;
		default:
			break;
		}

		m_lastDeviceContextType = type;
	}
}

ID3D11SamplerState* Renderer::GetOrCreateSamplerState(D3D11_TEXTURE_ADDRESS_MODE addressU, D3D11_TEXTURE_ADDRESS_MODE addressV)
{
	SamplerKey key{ addressU, addressV };
	
	auto it = m_samplerStates.find(key);
	if (it != m_samplerStates.end())
	{
		return it->second;
	}

	D3D11_SAMPLER_DESC samplerDesc = {};
	samplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
	samplerDesc.AddressU = addressU;
	samplerDesc.AddressV = addressV;
	samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
	samplerDesc.ComparisonFunc = D3D11_COMPARISON_NEVER;
	samplerDesc.MinLOD = 0;

	ID3D11SamplerState* samplerState = nullptr;
	m_context->GetDevice()->CreateSamplerState(&samplerDesc, &samplerState);
	m_samplerStates[key] = samplerState;

	return samplerState;
}
