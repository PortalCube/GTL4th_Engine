#pragma once

#include <Scene.h>
#include <Renderer.h>
#include <ResourceManager.h>
#include <GraphicsContext.h>
#include <InputManager.h>
#include <format>

#include "OrthoCamera.h"
#include "GameWorld.h"
#include "Goal.h"
#include "LevelLoader.h"
#include "LevelEditor.h"
#include "Slider.h"
#include "ParallaxBackground.h"
#include "Deadzone.h"
#include <StageResultUI.h>

#include <iostream>

struct DevSceneImGuiState
{
	PlatformType selectedPlatformType = PT_Fixed;

	// Platform properties
	Vec3f location = Vec3f(0.0f, 0.0f, 0.0f);
	Vec3f scale = Vec3f(0.5f, 0.1f, 1.0f);
	Color4f color = Color4f(1.0f, 1.0f, 1.0f, 1.0f);
	char textureKey[256] = "Texture_Platform0";

	Vec3f locationA = Vec3f(-0.5f, 0.0f, 0.0f);
	Vec3f locationB = Vec3f(0.5f, 0.0f, 0.0f);
	Color4f targetColor = Color4f(1.0f, 1.0f, 1.0f, 0.0f);

	float speed = 1.0f;
	float waitDelay = 1.0f;
	float fadeDuration = 1.0f;
	float fadeDelay = 1.0f;

	bool isTurnedOn = true;

	Vec3f goalLocation = Vec3f(0.0f, 0.35f, 0.0f);
	float goalScale = 0.15f;

	Vec3f playerInitialLocation = Vec3f(0.0f, 0.0f, 0.0f);
	Vec3f playerDestinationLocation = Vec3f(0.0f, 0.0f, 0.0f);

	char exportFileName[256] = "DevScene.json";
	char destinationSceneId[256] = "DevScene";
};

class DevScene : public IScene
{
public:
	DevScene(const std::string& sceneId) : IScene(sceneId) {}

	void Update(float deltaTime) override
	{
		if (m_isFinished)
		{
			// Update camera position to follow the player
			Vec3f prevCamPosition = m_camera.GetPosition();
			Vec3f newCamPosition = m_gameWorld.player.GetLocation();
			newCamPosition.x = prevCamPosition.x;

			m_camera.SetPosition(newCamPosition);
			m_jumpPowerSlider.Update(deltaTime);
			m_stageResultUI->Update(deltaTime);
			restartButton.Update();
			return;
		}

		m_gameWorld.player.Update(deltaTime);
		m_jumpPowerSlider.SetValue(m_gameWorld.player.GetJumpPower() / m_gameWorld.player.GetMaxJumpPower());
		
		QueryPerformanceCounter(&currentTime);
		time = static_cast<double>(currentTime.QuadPart - startTime.QuadPart) / frequency.QuadPart;

		for (auto& platform : m_gameWorld.platforms)
		{
			platform->Update(deltaTime);
		}

		m_goal->Update(deltaTime);
		InputManager& inputManager = InputManager::GetInstance();

		if (inputManager.GetKeyDown('R'))
		{
			m_sceneManager->ScheduleSceneLoadById("DevScene");
		}

		if (inputManager.GetMouseButtonDown(MouseButton::RIGHT))
		{
			const Point point = inputManager.GetMousePosition();
			const Vec2f p = { static_cast<float>(point.x), static_cast<float>(point.y) };
			const Vec2f normalized = NormalizedScreenCoordinate(p, { 0, 0 }, { 800, 800 });
			const Vec3f mousePosition = {
				normalized.x,
				normalized.y + m_gameWorld.player.GetLocation().y,
				0.0f
			};
			m_imGuiState.playerDestinationLocation = mousePosition;
		}

		// Deadzone collision check
		AABB playerCollider = m_gameWorld.player.GetCollider();
		for (const auto& deadzone : m_gameWorld.deadzones)
		{
			AABB deadzoneCollider = deadzone->GetCollider();
			if (IsColliding(playerCollider, deadzoneCollider))
			{
				// TODO: replace this with a proper game over scene or logic
				m_sceneManager->ScheduleSceneLoadById("DevScene");
			}
		}

		// Update camera position to follow the player
		Vec3f prevCamPosition = m_camera.GetPosition();
		Vec3f newCamPosition = m_gameWorld.player.GetLocation();
		newCamPosition.x = prevCamPosition.x;

		m_camera.SetPosition(newCamPosition);
		
		float cameraDeltaY = m_lastCameraPosition.y - m_camera.GetPosition().y;
		Vec2f backgroundMovement = Vec2f(0.f, cameraDeltaY / deltaTime);
		m_parallaxBackground.SetPivot(m_camera.GetPosition());
		m_parallaxBackground.Update(deltaTime, backgroundMovement);

		restartButton.Update();
		easyButton.Update();
		m_jumpPowerSlider.Update(deltaTime);
		m_stageResultUI->Update(deltaTime);

		m_lastCameraPosition = m_camera.GetPosition();
	}

	void Render(Renderer& renderer) override
	{
		renderer.SetEnvironment(m_camera);
		m_parallaxBackground.Render(renderer);

		m_gameWorld.player.Render(renderer);

		for (auto& platform : m_gameWorld.platforms)
		{
			platform->Render(renderer);
		}

		m_goal->Render(renderer);

		// 이 위에서는 게임 오브젝트 렌더링
		m_camera.SetPosition({ 0.0f });
		// 이 아래부터는 UI 오브젝트 (화면 고정 오브젝트) 렌더링

		renderer.DrawText(std::format(L"{:.2f}", time),
			D2D1::RectF(0, 0, 790, 50), { 1.0f, 1.0f, 1.0f, 1.0f }, *font, 18,
			HorizontalAlignment::Right, VerticalAlignment::Center);

		restartButton.Render(renderer);
		easyButton.Render(renderer);
		m_jumpPowerSlider.Render(renderer);
		m_stageResultUI->Render(renderer);
	}

	void Load(
		ResourceManager& resourceManager,
		GraphicsContext& graphicsContext,
		SceneManager& sceneManager,
		AudioPlayer& musicPlayer
	) override
	{
		m_sceneManager = &sceneManager;
		m_resourceManager = &resourceManager;
		m_musicPlayer = &musicPlayer;

		m_gameWorld.Initialize(resourceManager);

		// Add Basic Platform
		//m_gameWorld.platforms.emplace_back(
		//	std::make_shared<FixedPlatform>(
		//		Vec3f(0.0f, -0.25f, 0.0f), // position
		//		Vec3f(0.8f, 0.1f, 1.0f),   // size
		//		Color4f(1.0f, 0.0f, 0.0f, 1.0f)  // color
		//	)
		//);
		QueryPerformanceFrequency(&frequency);
		QueryPerformanceCounter(&startTime);

		// 배경음악 재생
		AudioClip* currentClip = musicPlayer.GetClip();
		AudioClip* nextClip = m_resourceManager->GetAudioClip("AudioClip_BGM");

		if (currentClip != nextClip)
		{
			musicPlayer.SetClip(nextClip);
			musicPlayer.SetVolume(0.2f);
			musicPlayer.PlayLoop();
		}

		m_stageResultUI = std::make_unique<StageResultUI>(m_resourceManager, m_sceneManager, m_musicPlayer);

		Texture2DAsset* goalTexture = resourceManager.GetTexture2D("Texture_Goal");
		m_goal = new Goal(m_gameWorld, sceneManager, goalTexture->GetData());

		float size = 0.15f;
		m_goal->SetLocation(Vec3f(0.0f, 0.35f, 0.0f));
		m_goal->SetScale(Vec3f(1.29f * size, 2.10f * size, 1.0f));
		m_goal->SetCallback([this]() { m_isFinished = true; m_stageResultUI->Show(static_cast<float>(time), m_sceneManager->GetCurrentSceneId()); });

		font = resourceManager.GetFont("Font_Test");
		restartButton.SetTitle(L"재시작", font, { 1.0f, 1.0f, 1.0f, 1.0f });
		restartButton.SetTapEvent([this]() {
			if (m_sceneManager)
			{
				m_sceneManager->ScheduleSceneLoadById(m_sceneId);
			}
			});
		restartButton.SetTexture(resourceManager.GetTexture2D("Texture_Button")->GetData());

		easyButton.SetTitle(L"궤적", font, { 1.0f, 1.0f, 1.0f, 1.0f });
		easyButton.SetTapEvent([this]() {
			bool newValue = !m_gameWorld.player.GetShowTrajectory();
			m_gameWorld.player.SetShowTrajectory(newValue);
			});
		easyButton.SetTexture(resourceManager.GetTexture2D("Texture_Button")->GetData());

		m_jumpPowerSlider.SetLocation({ 0.0f, -0.9f, 0.0f });
		m_jumpPowerSlider.SetScale({ 0.6f, 0.05f, 1.0f });
		m_jumpPowerSlider.SetValue(0.0f);
		m_jumpPowerSlider.SetBackgroundColor({ 0.5f, 0.5f, 0.5f, 1.0f });
		m_jumpPowerSlider.SetBarColor({ 0.0f, 0.5f, 0.0f, 1.0f });

		//// Add fading platform
		//m_gameWorld.platforms.emplace_back(
		//	std::make_shared<FadingPlatform>(
		//		Vec3f(0.5f, -0.4f, 0.0f), // position
		//		Vec3f(0.4f, 0.1f, 1.0f), // size
		//		Color4f(0.0f, 0.0f, 1.0f, 1.0f), // color
		//		Color4f(1.0f, 1.0f, 1.0f, 0.2f), // target color
		//		2.0f, // fade duration
		//		1.0f // fade delay
		//	)
		//);
		// Load Level
		m_levelLoader = std::make_unique<LevelLoader>(resourceManager);
		m_levelEditor = std::make_unique<LevelEditor>(resourceManager);
		m_gameWorld.platforms = m_levelLoader->GetPlatformsFromJsonFile("Assets/Level/DevScene.json");
		m_gameWorld.deadzones = m_levelLoader->GetDeadzonesFromJsonFile("Assets/Level/DevScene.json");

		const Vec2f backgroundSize = Vec2f(2.0f, 6.0f);
		const float backgroundAreaFactor = 1.0f / 3.0f;

		BackgroundLayer backLayer;
		backLayer.texture = resourceManager.GetTexture2D("Texture_BackgrounBack")->GetData();
		backLayer.parallaxFactor = 0.1f;
		backLayer.size = Vec3f(backgroundSize.x, backgroundSize.y, 1.0f);
		backLayer.initialOffset = Vec3f(0.0f, backgroundSize.y * backgroundAreaFactor, 0.0f);
		m_parallaxBackground.AddLayer(backLayer);

		BackgroundLayer frontLayer;
		frontLayer.texture = resourceManager.GetTexture2D("Texture_BackgrounFront")->GetData();
		frontLayer.parallaxFactor = 0.3f;
		frontLayer.size = Vec3f(backgroundSize.x, backgroundSize.y, 1.0f);
		frontLayer.initialOffset = Vec3f(0.0f, backgroundSize.y * backgroundAreaFactor, 0.0f);
		m_parallaxBackground.AddLayer(frontLayer);

		m_lastCameraPosition = m_camera.GetPosition();
	}

	void Dispose() override
	{
		delete m_goal;
	}

	virtual void RenderImGui() override
	{
		const char* platformTypeLabels[] = { "Fixed", "Moving", "Fading", "Switch" };

		//ImGui::ShowDemoWindow(); // Show demo window! :)
		ImGui::Begin("Level Editor");

		ImGui::SeparatorText("Teleport Player");
		ImGui::InputFloat3("Player Destination", &m_imGuiState.playerDestinationLocation.x);
		if (ImGui::Button("Teleport Player"))
		{
			m_gameWorld.player.SetLocation(m_imGuiState.playerDestinationLocation);
			m_gameWorld.player.SetVelocity(Vec3f(0.0f, 0.0f, 0.0f));
		}

		ImGui::SeparatorText("Create Platforms");

		int currentIndex = static_cast<int>(m_imGuiState.selectedPlatformType);
		if (ImGui::Combo("Platform Type", &currentIndex, platformTypeLabels, IM_ARRAYSIZE(platformTypeLabels)))
		{
			m_imGuiState.selectedPlatformType = static_cast<PlatformType>(currentIndex);
		}

		switch (PlatformType(m_imGuiState.selectedPlatformType))
		{
		case PT_Fixed:
			ImGui::Text("Fixed Platform Properties");
			ImGui::InputFloat3("Location", &m_imGuiState.location.x);
			ImGui::InputFloat3("Scale", &m_imGuiState.scale.x);
			ImGui::ColorEdit4("Color", &m_imGuiState.color.r, ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_Float);
			ImGui::InputText("Texture Key", m_imGuiState.textureKey, IM_ARRAYSIZE(m_imGuiState.textureKey));

			if (ImGui::Button("Add Fixed Platform"))
			{
				m_levelEditor->AddFixedPlatform(m_gameWorld.platforms,
					m_imGuiState.location, m_imGuiState.scale, m_imGuiState.color,
					m_imGuiState.textureKey);
			}
			break;
		case PT_Moving:
			ImGui::Text("Moving Platform Properties");
			ImGui::InputFloat3("Location", &m_imGuiState.location.x);
			ImGui::InputFloat3("Scale", &m_imGuiState.scale.x);
			ImGui::ColorEdit4("Color", &m_imGuiState.color.r, ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_Float);
			ImGui::InputText("Texture Key", m_imGuiState.textureKey, IM_ARRAYSIZE(m_imGuiState.textureKey));

			ImGui::InputFloat3("Location A", &m_imGuiState.locationA.x);
			ImGui::InputFloat3("Location B", &m_imGuiState.locationB.x);
			ImGui::InputFloat("Speed", &m_imGuiState.speed);
			ImGui::InputFloat("Wait Time", &m_imGuiState.waitDelay);

			if (ImGui::Button("Add Moving Platform"))
			{
				m_levelEditor->AddMovingPlatform(m_gameWorld.platforms,
					m_imGuiState.location, m_imGuiState.scale, m_imGuiState.color,
					m_imGuiState.locationA, m_imGuiState.locationB, m_imGuiState.speed, m_imGuiState.waitDelay,
					m_imGuiState.textureKey
				);
			}
			break;
		case PT_Fading:
			ImGui::Text("Fading Platform Properties");
			ImGui::InputFloat3("Location", &m_imGuiState.location.x);
			ImGui::InputFloat3("Scale", &m_imGuiState.scale.x);
			ImGui::ColorEdit4("Color", &m_imGuiState.color.r, ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_Float);
			ImGui::InputText("Texture Key", m_imGuiState.textureKey, IM_ARRAYSIZE(m_imGuiState.textureKey));

			ImGui::ColorEdit4("Target Color", &m_imGuiState.targetColor.r, ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_Float);
			ImGui::InputFloat("Fade Duration", &m_imGuiState.fadeDuration);
			ImGui::InputFloat("Fade Delay", &m_imGuiState.fadeDelay);

			if (ImGui::Button("Add Fading Platform"))
			{
				m_levelEditor->AddFadingPlatform(m_gameWorld.platforms,
					m_imGuiState.location, m_imGuiState.scale, m_imGuiState.color,
					m_imGuiState.targetColor, m_imGuiState.fadeDuration, m_imGuiState.fadeDelay,
					m_imGuiState.textureKey
				);
			}
			break;
		case PT_Switch:
			ImGui::Text("Switch Platform Properties");
			ImGui::InputFloat3("Location", &m_imGuiState.location.x);
			ImGui::InputFloat3("Scale", &m_imGuiState.scale.x);
			ImGui::ColorEdit4("Color", &m_imGuiState.color.r, ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_Float);
			ImGui::InputText("Texture Key", m_imGuiState.textureKey, IM_ARRAYSIZE(m_imGuiState.textureKey));

			ImGui::ColorEdit4("Target Color", &m_imGuiState.targetColor.r, ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_Float);
			ImGui::Checkbox("Turned On", &m_imGuiState.isTurnedOn);

			if (ImGui::Button("Add Switch Platform"))
			{
				m_levelEditor->AddSwitchPlatform(m_gameWorld.platforms,
					m_imGuiState.location, m_imGuiState.scale, m_imGuiState.color,
					m_imGuiState.targetColor, m_imGuiState.isTurnedOn,
					m_imGuiState.textureKey
				);
			}

			break;
		default:
			break;
		}

		ImGui::SeparatorText("Goal Properties");
		ImGui::InputFloat3("Goal Location", &m_imGuiState.goalLocation.x);
		ImGui::InputFloat("Goal Scale", &m_imGuiState.goalScale);;
		if (ImGui::Button("Update Goal"))
		{
			m_goal->SetLocation(m_imGuiState.goalLocation);
			m_goal->SetScale(Vec3f(m_imGuiState.goalScale, m_imGuiState.goalScale, 1.0f));
		}

		ImGui::SeparatorText("Clear Platforms");
		if (ImGui::Button("Clear All Platforms"))
		{
			m_gameWorld.platforms.clear();
		}

		ImGui::SeparatorText("Import / Export Level");
		ImGui::InputText("Export File Name", m_imGuiState.exportFileName, IM_ARRAYSIZE(m_imGuiState.exportFileName));
		ImGui::InputFloat3("Player Initial Location", &m_imGuiState.playerInitialLocation.x);

		std::string filePath = "Assets/Level/" + std::string(m_imGuiState.exportFileName);
		if (ImGui::Button("Import Level from JSON"))
		{
			m_levelLoader->ClearCache(); // Clear the cache before importing to ensure fresh data is loaded

			m_gameWorld.platforms = m_levelLoader->GetPlatformsFromJsonFile(filePath.c_str());
			m_gameWorld.deadzones = m_levelLoader->GetDeadzonesFromJsonFile(filePath.c_str());

			// Reset player position
			m_gameWorld.player.SetLocation(m_levelLoader->GetPlayerLocationFromJsonFile(filePath.c_str()));
			m_gameWorld.player.SetVelocity(Vec3f(0.0f, 0.0f, 0.0f));

			// Reset goal position and scale
			m_goal->SetLocation(m_levelLoader->GetGoalLocationFromJsonFile(filePath.c_str()));
			m_goal->SetScale(m_levelLoader->GetGoalScaleFromJsonFile(filePath.c_str()));
		}
		ImGui::SameLine();
		if (ImGui::Button("Export Level to JSON"))
		{
			m_levelEditor->StagePlatforms(m_gameWorld.platforms);
			m_levelEditor->StagePlayer(m_imGuiState.playerInitialLocation);
			m_levelEditor->StageGoal(m_goal->GetLocation(), m_goal->GetScale());
			m_levelEditor->StageDeadzones(m_gameWorld.deadzones);
			m_levelEditor->ExportJsonFile(filePath.c_str());

			m_levelLoader->ClearCache(); // Clear the cache after exporting to ensure fresh data on next import
		}

		ImGui::SeparatorText("Scene Management");
		ImGui::InputText("Destination Scene ID", m_imGuiState.destinationSceneId, IM_ARRAYSIZE(m_imGuiState.destinationSceneId));
		if (ImGui::Button("Load Scene by ID"))
		{
			m_sceneManager->ScheduleSceneLoadById(m_imGuiState.destinationSceneId);
		}

		ImGui::SeparatorText("Deadzones");
		ImGui::InputFloat3("Deadzone Location", &m_imGuiState.location.x);
		ImGui::InputFloat3("Deadzone Scale", &m_imGuiState.scale.x);
		if (ImGui::Button("Add Deadzone"))
		{
			m_levelEditor->AddDeadzone(m_gameWorld.deadzones, m_imGuiState.location, m_imGuiState.scale);
		}

		ImGui::End();
	}
	
private:
	OrthoCamera m_camera;
	Vec3f m_lastCameraPosition;
	GameWorld m_gameWorld;
	Goal* m_goal;
	SceneManager* m_sceneManager = nullptr;
	ResourceManager* m_resourceManager = nullptr;
	AudioPlayer* m_musicPlayer = nullptr;
	std::unique_ptr<LevelLoader> m_levelLoader;
	std::unique_ptr<LevelEditor> m_levelEditor;
	std::unique_ptr<StageResultUI> m_stageResultUI;

	ParallaxBackground m_parallaxBackground;

	const Font* font = nullptr;
	LARGE_INTEGER frequency;
	LARGE_INTEGER startTime;
	LARGE_INTEGER currentTime;
	double time = 0.0f;
	bool m_isFinished = false;

	Button restartButton{
		{ -0.88f, 0.92f, 1.0f },
		{ 0.2, 0.1, 1.0f },
		{ 1.0f, 1.0f, 1.0f, 1.0f }
	};

	Button easyButton{
		{ -0.88f, 0.75f, 1.0f },
		{ 0.2, 0.1, 1.0f },
		{ 1.0f, 1.0f, 1.0f, 1.0f }
	};

	HorizontalSlider m_jumpPowerSlider;

	// ImGui state variables
	DevSceneImGuiState m_imGuiState;
};
