#pragma once

#include <vector>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <functional>

class Renderer;
class ResourceManager;
class GraphicsContext;
class SceneManager;
class AudioPlayer;

class IScene
{
public:
	IScene(const std::string& sceneId);
	virtual void Update(float deltaTime) = 0;
	virtual void Render(Renderer& renderer) = 0;
	virtual void RenderImGui() {}

	// Load method is called when the scene is first loaded or switched to. 
	// It can be used to initialize resources or set up the scene.
	virtual void Load(
		ResourceManager& resourceManager, 
		GraphicsContext& graphicsContext, 
		SceneManager& sceneManager,
		AudioPlayer& musicPlayer
	) = 0;
	// Dispose method is called when the scene is unloaded or switched away from. 
	// It can be used to clean up resources.
	virtual void Dispose() = 0;
	std::string GetSceneId() const { return m_sceneId; }
protected:
	std::string m_sceneId; // Unique name for the scene
};

class SceneManager
{
public:
	SceneManager(
		Renderer& renderer,
		ResourceManager& resourceManager,
		GraphicsContext& graphicsContext,
		AudioPlayer& musicPlayer
	);

	/// <summary>
	/// Creates a new scene of type T and adds it to the scene manager.
	/// </summary>
	/// <typeparam name="T">The type of the scene to create. Must be derived from IScene.</typeparam>
	/// <typeparam name="...Args">The types of the arguments to pass to the scene's constructor.</typeparam>
	/// <param name="sceneId">The unique string ID for the scene.</param>
	/// <param name="...args">The arguments to pass to the scene's constructor.</param>
	/// <returns>True if the scene was added successfully, false otherwise.</returns>
	template<typename T, typename... Args>
	bool AddScene(std::string sceneId, Args... args)
	{
		static_assert(std::is_base_of<IScene, T>::value, "T must be derived from IScene");
		if (sceneId == "")
		{
			return false; // Scene ID cannot be empty
		}

		m_scenes[sceneId] = [sceneId, args...]() {
			return std::make_unique<T>(sceneId, args...);
			};

		return true;
	}


	void ScheduleSceneLoadById(const std::string& sceneId);
	void LoadScheduledScene();

	IScene& GetCurrentScene() const;
	const std::string& GetCurrentSceneId() const { return m_currentSceneId; }

	void UpdateCurrentScene(float deltaTime);
	void RenderCurrentScene();

	void DisposeCurrentScene();
private:
	std::unordered_map<std::string, std::function<std::shared_ptr<IScene>()>> m_scenes;

	std::shared_ptr<IScene> m_currentScene;

	std::string m_currentSceneId;

	std::optional<std::string> m_scheduledSceneId;

	void LoadSceneById(const std::string& sceneId);
	void SetCurrentSceneById(const std::string& sceneId);

	Renderer& m_renderer;
	ResourceManager& m_resourceManager;
	GraphicsContext& m_graphicsContext;
	AudioPlayer& m_musicPlayer;
};
