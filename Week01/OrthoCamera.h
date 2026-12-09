#pragma once

#include "Core.h"

class OrthoCamera {
public:
	OrthoCamera();

	void SetPosition(const Vec3f& position);

	inline const DirectX::XMMATRIX& GetViewMatrix() const { return m_viewMatrix; }
	inline const DirectX::XMMATRIX& GetProjectionMatrix() const { return m_projectionMatrix; }
	inline const DirectX::XMMATRIX& GetViewProjectionMatrix() const { return m_viewProjectionMatrix; }
	inline const Vec3f& GetPosition() const { return m_position; }

private:
	DirectX::XMMATRIX m_viewMatrix;
	DirectX::XMMATRIX m_projectionMatrix;
	DirectX::XMMATRIX m_viewProjectionMatrix;

	Vec3f m_position;
};
