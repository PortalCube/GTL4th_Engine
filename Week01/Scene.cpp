#include <stdexcept>

#include "Scene.h"
#include "Renderer.h"
#include "ResourceManager.h"
#include "GraphicsContext.h"
#include "AudioPlayer.h"

IScene::IScene(const std::string& sceneId)
	: m_sceneId{ sceneId }
{
}

SceneManager::SceneManager(
	Renderer& renderer, ResourceManager& resourceManager, GraphicsContext& graphicsContext, AudioPlayer& musicPlayer)
	: m_currentSceneId{ "" }
	, m_renderer{ renderer }
	, m_resourceManager{ resourceManager }
	, m_graphicsContext{ graphicsContext }
	, m_musicPlayer{ musicPlayer }
{
}

void SceneManager::SetCurrentSceneById(const std::string& sceneId)
{
	if (m_currentScene)
	{
		m_currentScene->Dispose();
	}

	auto it = m_scenes.find(sceneId);
	if (it != m_scenes.end())
	{
		m_currentSceneId = sceneId;
		m_currentScene = it->second();
		return;
	}
	throw std::runtime_error("Scene with the given ID not found");
}

void SceneManager::LoadSceneById(const std::string& sceneId)
{
	SetCurrentSceneById(sceneId);
	m_currentScene->Load(m_resourceManager, m_graphicsContext, *this, m_musicPlayer);
}

void SceneManager::ScheduleSceneLoadById(const std::string& sceneId)
{
	if (m_scenes.find(sceneId) == m_scenes.end())
	{
		throw std::runtime_error("Scene with the given ID not found");
	}
	m_scheduledSceneId = sceneId;
}

void SceneManager::LoadScheduledScene()
{
	if (!m_scheduledSceneId.has_value())
	{
		return;
	}
	LoadSceneById(m_scheduledSceneId.value());
	m_scheduledSceneId.reset();
}

IScene& SceneManager::GetCurrentScene() const
{
	if (!m_currentScene)
	{
		throw std::runtime_error("Current scene not set");
	}
	return *m_currentScene;
}

void SceneManager::UpdateCurrentScene(float deltaTime)
{
	if (!m_currentScene)
	{
		throw std::runtime_error("Current scene not set");
	}

	m_currentScene->Update(deltaTime);
}

void SceneManager::RenderCurrentScene()
{
	if (!m_currentScene)
	{
		throw std::runtime_error("Current scene not set");
	}
	m_currentScene->Render(m_renderer);
}

void SceneManager::DisposeCurrentScene()
{
	if (m_currentScene)
	{
		m_currentScene->Dispose();
		m_currentScene.reset();
		m_currentSceneId = "";
	}
}
