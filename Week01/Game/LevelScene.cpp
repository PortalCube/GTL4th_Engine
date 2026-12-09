#include <Windows.h>

#include "LevelScene.h"
#include "InputManager.h"

void LevelScene::Update(float deltaTime)
{
	if (InputManager::GetInstance().GetKeyDown('D'))
	{
		m_sceneManager->ScheduleSceneLoadById("DevScene");
	}
	if (InputManager::GetInstance().GetKeyDown('R'))
	{
		m_sceneManager->ScheduleSceneLoadById(m_sceneId);
	}
	if (!m_isFinished)
	{
		UpdateTimer();
		UpdateGameWorld(deltaTime);
	}
	UpdateCameraPosition();
	if (!m_isFinished)
	{
		UpdateBackground(deltaTime);
	}

	UpdateUI(deltaTime);

	m_lastCameraPosition = m_camera.GetPosition();
}

void LevelScene::UpdateTimer()
{
	QueryPerformanceCounter(&m_currentTime);
	m_time = static_cast<double>(m_currentTime.QuadPart - m_startTime.QuadPart) / m_frequency.QuadPart;
}

void LevelScene::UpdateGameWorld(float deltaTime)
{
	for (auto& Platform : m_gameWorld.platforms)
	{
		Platform->Update(deltaTime);
	}

	m_gameWorld.player.Update(deltaTime);

	AABB playerCollider = m_gameWorld.player.GetCollider();
	for (const auto& deadzone : m_gameWorld.deadzones)
	{
		AABB deadzoneCollider = deadzone->GetCollider();
		if (IsColliding(playerCollider, deadzoneCollider))
		{
			if (m_sceneManager)
			{
				// TODO: replace this with a proper game over scene or logic
				m_respawnAudioPlayer.PlayOneShot();
				m_sceneManager->ScheduleSceneLoadById(m_sceneId);
			}
		}
	}

	m_goal->Update(deltaTime);
}

void LevelScene::UpdateCameraPosition()
{
	Vec3f prevCamPosition = m_camera.GetPosition();
	Vec3f newCamPosition = m_gameWorld.player.GetLocation();
	newCamPosition.x = prevCamPosition.x;

	m_camera.SetPosition(newCamPosition);
}

void LevelScene::UpdateBackground(float deltaTime)
{
	float delta = m_lastCameraPosition.y - m_camera.GetPosition().y;

	Vec2f backgroundMovement = Vec2f(0.f, delta / deltaTime);
	m_parallaxBackground.SetPivot(m_camera.GetPosition());
	m_parallaxBackground.Update(deltaTime, backgroundMovement);
}

void LevelScene::UpdateUI(float deltaTime)
{
	m_timerDisplayer->SetTime(static_cast<float>(m_time));
	m_timerDisplayer->Update(deltaTime);

	m_restartButton.Update();
	m_easyButton.Update();

	m_jumpPowerSlider->Update(deltaTime);
	m_stageResultUI->Update(deltaTime);
}

void LevelScene::Render(Renderer& renderer)
{
	renderer.SetEnvironment(m_camera);

	RenderBackground(renderer);
	RenderGameWorld(renderer);
	RenderUI(renderer);
}

void LevelScene::RenderGameWorld(Renderer& renderer)
{
	m_gameWorld.player.Render(renderer);

	for (auto& Platform : m_gameWorld.platforms)
	{
		Platform->Render(renderer);
	}

	m_goal->Render(renderer);
}

void LevelScene::RenderBackground(Renderer& renderer)
{
	m_parallaxBackground.Render(renderer);
}

void LevelScene::RenderUI(Renderer& renderer)
{
	// Reset camera position to origin for UI rendering
	m_camera.SetPosition({ 0.0f });

	m_timerDisplayer->Render(renderer);

	m_restartButton.Render(renderer);
	m_easyButton.Render(renderer);
	m_jumpPowerSlider->Render(renderer);
	m_stageResultUI->Render(renderer);
}

void LevelScene::Load(
	ResourceManager& resourceManager,
	GraphicsContext& graphicsContext,
	SceneManager& sceneManager,
	AudioPlayer& musicPlayer)
{
	m_sceneManager = &sceneManager;
	m_resourceManager = &resourceManager;
	m_musicPlayer = &musicPlayer;

	m_lastCameraPosition = m_camera.GetPosition();
	StartTimer();
	LoadResources(*m_resourceManager);
	LoadGameWorld();
	LoadBackground();
	LoadMusic();
	LoadUI();
}

void LevelScene::StartTimer()
{
	QueryPerformanceFrequency(&m_frequency);
	QueryPerformanceCounter(&m_startTime);
}

void LevelScene::LoadResources(ResourceManager& resourceManager)
{
	m_font = resourceManager.GetFont("Font_Test");
    m_buttonTexture = resourceManager.GetTexture2D("Texture_Button");
    
	AudioClip* respawnClip = resourceManager.GetAudioClip("AudioClip_Respawn");
	m_respawnAudioPlayer.SetClip(respawnClip);
	m_respawnAudioPlayer.SetVolume(0.5f);
	
}

void LevelScene::LoadGameWorld()
{
	m_levelLoader = std::make_unique<LevelLoader>(*m_resourceManager);

	m_gameWorld.Initialize(*m_resourceManager);

	std::string filePath = LEVEL_FILE_PATH_PREFIX + m_levelFileName;
	m_gameWorld.platforms = m_levelLoader->GetPlatformsFromJsonFile(filePath.c_str());
	m_gameWorld.deadzones = m_levelLoader->GetDeadzonesFromJsonFile(filePath.c_str());

	Texture2DAsset* goalTexture = m_resourceManager->GetTexture2D("Texture_Goal");
	m_goal = std::make_unique<Goal>(m_gameWorld, *m_sceneManager, goalTexture->GetData());

	// Initialize player and goal positions from the level file
	m_gameWorld.player.SetLocation(m_levelLoader->GetPlayerLocationFromJsonFile(filePath.c_str()));

	m_goal->SetLocation(m_levelLoader->GetGoalLocationFromJsonFile(filePath.c_str()));
	m_goal->SetScale(m_levelLoader->GetGoalScaleFromJsonFile(filePath.c_str()));
	m_goal->SetCallback([this]() { m_isFinished = true; m_stageResultUI->Show(static_cast<float>(m_time), m_sceneManager->GetCurrentSceneId()); });
}

void LevelScene::LoadBackground()
{
	const Vec2f backgroundSize = Vec2f(2.0f, 6.0f);
	const float backgroundAreaFactor = 1.0f / 3.0f;

	BackgroundLayer backLayer;
	backLayer.texture = m_resourceManager->GetTexture2D("Texture_BackgrounBack")->GetData();
	backLayer.parallaxFactor = 0.1f;
	backLayer.size = Vec3f(backgroundSize.x, backgroundSize.y, 1.0f);
	backLayer.initialOffset = Vec3f(0.0f, backgroundSize.y * backgroundAreaFactor, 0.0f);
	m_parallaxBackground.AddLayer(backLayer);

	BackgroundLayer frontLayer;
	frontLayer.texture = m_resourceManager->GetTexture2D("Texture_BackgrounFront")->GetData();
	frontLayer.parallaxFactor = 0.3f;
	frontLayer.size = Vec3f(backgroundSize.x, backgroundSize.y, 1.0f);
	frontLayer.initialOffset = Vec3f(0.0f, backgroundSize.y * backgroundAreaFactor, 0.0f);
	m_parallaxBackground.AddLayer(frontLayer);
}

void LevelScene::LoadMusic()
{
	AudioClip* currentClip = m_musicPlayer->GetClip();
	AudioClip* nextClip = m_resourceManager->GetAudioClip("AudioClip_BGM");

	if (currentClip != nextClip)
	{
		m_musicPlayer->SetClip(nextClip);
		m_musicPlayer->SetVolume(0.2f);
		m_musicPlayer->PlayLoop();
	}
}

void LevelScene::LoadUI()
{

	AudioClip* buttonSound = m_resourceManager->GetAudioClip("AudioClip_Click");
	float buttonSoundVolume = 0.25f;

	m_restartButton.SetTitle(L"Àç½ÃÀÛ", m_font, { 1.0f, 1.0f, 1.0f, 1.0f });
	m_restartButton.SetClickSound(buttonSound, buttonSoundVolume);
	m_restartButton.SetTapEvent([this]() {
		if (m_sceneManager)
		{
			m_sceneManager->ScheduleSceneLoadById(m_sceneId);
		}
		});
	m_restartButton.SetTexture(m_buttonTexture->GetData());

	m_easyButton.SetTitle(L"±ËÀû", m_font, { 1.0f, 1.0f, 1.0f, 1.0f });
	m_easyButton.SetClickSound(buttonSound, buttonSoundVolume);
	m_easyButton.SetTapEvent([this]() {
		bool newValue = !m_gameWorld.player.GetShowTrajectory();
		m_gameWorld.player.SetShowTrajectory(newValue);
	});
	m_easyButton.SetTexture(m_buttonTexture->GetData());

	m_jumpPowerSlider = std::make_shared<JumpSlider>(m_gameWorld.player);
	m_jumpPowerSlider->SetLocation({ -0.9f, 0.0f, 0.0f });
	m_jumpPowerSlider->SetScale({ 0.05f, 0.6f, 1.0f });

	m_stageResultUI = std::make_unique<StageResultUI>(m_resourceManager, m_sceneManager, m_musicPlayer);
	m_timerDisplayer = std::make_shared<TimerDisplayer>(*m_resourceManager);
	m_timerDisplayer->SetLocation({ 0.0f, -0.8f, 0.0f });
	m_timerDisplayer->SetScale({ 0.4f, 0.07f, 1.0f });
	m_timerDisplayer->SetTime(0.0f);

}

void LevelScene::Dispose()
{

}