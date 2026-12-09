#pragma once

#include <Scene.h>
#include <Renderer.h>
#include <ResourceManager.h>
#include <GraphicsContext.h>
#include <InputManager.h>
#include <format>

#include "Button.h"
#include "OrthoCamera.h"
#include "GameWorld.h"
#include "LevelLoader.h"
#include "Goal.h"
#include "ParallaxBackground.h"
#include "JumpSlider.h"
#include <StageResultUI.h>
#include "TimerDiplayer.h"
#include <AudioPlayer.h>

const static char LEVEL_FILE_PATH_PREFIX[] = "Assets/Level/";

class LevelScene : public IScene
{
public:
	LevelScene(const std::string& sceneId, const std::string& levelFileName)
		: IScene(sceneId), m_levelFileName(levelFileName) 
	{
	}

	void Update(float deltaTime) override;
	void Render(Renderer& renderer) override;
	void Load(
		ResourceManager& resourceManager,
		GraphicsContext& graphicsContext,
		SceneManager& sceneManager,
		AudioPlayer& musicPlayer) override;
	void Dispose() override;

private:
	// Acquired resources
	const std::string m_levelFileName;

	OrthoCamera m_camera;
	Vec3f m_lastCameraPosition;
	GameWorld m_gameWorld;
	ParallaxBackground m_parallaxBackground;
	AudioPlayer m_respawnAudioPlayer;

	std::unique_ptr<Goal> m_goal;
	std::unique_ptr<LevelLoader> m_levelLoader;
	std::unique_ptr<StageResultUI> m_stageResultUI;

	// Referenced resources
	SceneManager* m_sceneManager = nullptr;
	ResourceManager* m_resourceManager = nullptr;
	AudioPlayer* m_musicPlayer = nullptr;

	const Font* m_font = nullptr;
	LARGE_INTEGER m_frequency;
	LARGE_INTEGER m_startTime;
	LARGE_INTEGER m_currentTime;
	double m_time = 0.0f;
	bool m_isFinished = false;

	Texture2DAsset* m_buttonTexture = nullptr;

	Button m_restartButton{
		{ -0.88f, 0.92f, 1.0f },
		{ 0.2, 0.1, 1.0f },
		{ 1.0f, 1.0f, 1.0f, 1.0f }
	};

	Button m_easyButton{
		{ -0.88f, 0.75f, 1.0f },
		{ 0.2, 0.1, 1.0f },
		{ 1.0f, 1.0f, 1.0f, 1.0f }
	};

	std::shared_ptr<JumpSlider> m_jumpPowerSlider;

	std::shared_ptr<TimerDisplayer> m_timerDisplayer;

	void UpdateTimer();
	void UpdateGameWorld(float deltaTime);
	void UpdateCameraPosition();
	void UpdateBackground(float deltaTime);
	void UpdateUI(float deltaTime);

	void RenderGameWorld(Renderer& renderer);
	void RenderBackground(Renderer& renderer);
	void RenderUI(Renderer& renderer);

	void StartTimer();
	void LoadResources(ResourceManager& resourceManager);
	void LoadGameWorld();
	void LoadBackground();
	void LoadMusic();
	void LoadUI();
};
