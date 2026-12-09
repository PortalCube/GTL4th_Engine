#include "OrthoCamera.h"

OrthoCamera::OrthoCamera() 
{
	Vec3f position = { 0.0f, 0.0f, -1.0f };

	float left = -1.0f;
	float right = 1.0f;
	float bottom = -1.0f;
	float top = 1.0f;
	float nearPlane = 0.0f;
	float farPlane = 1.0f;

	m_viewMatrix = DirectX::XMMatrixTranslation(-position.x, -position.y, -position.z);
	m_projectionMatrix = DirectX::XMMatrixOrthographicOffCenterLH(left, right, bottom, top, nearPlane, farPlane);
	m_viewProjectionMatrix = m_viewMatrix * m_projectionMatrix;
}

void OrthoCamera::SetPosition(const Vec3f& position)
{
	m_viewMatrix = DirectX::XMMatrixTranslation(-position.x, -position.y, -position.z);
	m_viewProjectionMatrix = m_viewMatrix * m_projectionMatrix;
	m_position = position;
}