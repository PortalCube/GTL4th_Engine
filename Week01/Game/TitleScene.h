#pragma once

#include <Scene.h>
#include <GraphicsContext.h>
#include "Button.h"
#include <OrthoCamera.h>
#include <iostream>
#include "SpriteAnimator.h"

class TitleScene : public IScene
{
public:
	TitleScene(const std::string& sceneId, const bool& showCredit)
		: IScene(sceneId), showCredit(showCredit) {
	}

	void Update(float deltaTime) override
	{
		if (showCredit)
		{
			creditOffButton.Update();
		}
		else {
			startButton.Update();
			creditOnButton.Update();
		}

		if (InputManager::GetInstance().GetKeyDown('D'))
		{
			m_sceneManager->ScheduleSceneLoadById("DevScene");
		}

		m_characterAnimator.Update(deltaTime);
	}

	void Render(Renderer& renderer) override
	{
		const Font* font = m_resourceManager->GetFont("Font_Test");
		renderer.SetEnvironment(m_camera);

		if (showCredit)
		{
			RenderBackground(renderer, { 0.5f, 0.5f, 0.5f, 0.5f });
			//renderer.DrawQuad({ 0, 0, 0 }, { 1.5f, 1.5f, 1.5f }, { 0.0f, 0.25f, 0.5f, 1.0f });
			renderer.DrawTexturedQuad(
				{ 0.0f, 0.0f, 0.0f }, // position : origin
				{ 1.5f, 1.5f, 1.5f }, // scale
				{ 1.0f, 1.0f, 1.0f, 1.0f },
				m_creditBackgroundTexture->GetData()
			);
			//renderer.DrawText(L"�̵���", D2D1::RectF(0, 340, 800, 370), Color4f(1.0f, 1.0f, 1.0f, 1.0f), *font, 24, HorizontalAlignment::Center, VerticalAlignment::Center);
			//renderer.DrawText(L"�����", D2D1::RectF(0, 370, 800, 400), Color4f(1.0f, 1.0f, 1.0f, 1.0f), *font, 24, HorizontalAlignment::Center, VerticalAlignment::Center);
			//renderer.DrawText(L"�����", D2D1::RectF(0, 400, 800, 430), Color4f(1.0f, 1.0f, 1.0f, 1.0f), *font, 24, HorizontalAlignment::Center, VerticalAlignment::Center);
			//renderer.DrawText(L"������", D2D1::RectF(0, 430, 800, 460), Color4f(1.0f, 1.0f, 1.0f, 1.0f), *font, 24, HorizontalAlignment::Center, VerticalAlignment::Center);
			creditOffButton.Render(renderer);
		}
		else {
			RenderBackground(renderer, { 1.0f, 1.0f, 1.0f, 1.0f });
			// Title name is merged with background image, so no need to render it separately.
			//renderer.DrawText("Jump Jungle King", D2D1::RectF(0, 0, 800, 200), Color4f(1.0f, 1.0f, 1.0f, 1.0f), *font, 36, HorizontalAlignment::Center, VerticalAlignment::Center);
			//startButton.Render(renderer);
			//creditOnButton.Render(renderer);

			startButton.Render(renderer);
			creditOnButton.Render(renderer);

			SpriteFrame currentFrame = m_characterAnimator.GetCurrentFrame();
			Vec3f pos = Vec3f { -0.33f, -0.019f, 0.0f };
			Vec3f scale = Vec3f { 0.1f, 0.1f, 0.1f };
			renderer.DrawTexturedQuad(pos, scale, Color4f{ 1.0f, 1.0f, 1.0f, 1.0f }, currentFrame.texture, currentFrame.uvOffsetScale);
		}
	}

	void RenderBackground(Renderer& renderer, const Color4f& color)
	{
		renderer.DrawTexturedQuad(
			{ 0.0f, 0.0f, 0.0f }, // position : origin
			{ 2.0f, 2.0f, 2.0f }, // scale : full screen
			color,
			m_backgroundTexture->GetData()
		);
	}

	virtual void RenderImGui() override
	{
		// TitleScene doesn't need ImGui rendering.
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

		const Font* font = m_resourceManager->GetFont("Font_Test");

		AudioClip* buttonSound = resourceManager.GetAudioClip("AudioClip_Click");
		float buttonSoundVolume = 0.25f;

		startButton.SetTitle(L"����", font, { 1.0f, 1.0f, 1.0f, 0.0f });
		startButton.SetTapEvent([this]() {
			this->StartGame();
			});
		startButton.SetClickSound(buttonSound, buttonSoundVolume);

		creditOnButton.SetTitle(L"ũ����", font, { 0.0f, 0.0f, 0.0f, 0.0f });
		creditOnButton.SetTapEvent([this]() {
			this->showCredit = true;
			});
		creditOnButton.SetClickSound(buttonSound, buttonSoundVolume);

		creditOffButton.SetTitle(L"X", font, { 0.0f, 0.0f, 0.0f, 1.0f });
		creditOffButton.SetTapEvent([this]() {
			this->showCredit = false;
			});
		creditOffButton.SetClickSound(buttonSound, buttonSoundVolume);

		// Load textures
		m_backgroundTexture = resourceManager.GetTexture2D("Texture_Title");
		m_startButtonTexture = resourceManager.GetTexture2D("Texture_StartButton");
		m_creditButtonTexture = resourceManager.GetTexture2D("Texture_CreditButton");
		m_creditBackgroundTexture = resourceManager.GetTexture2D("Texture_Credit");

		startButton.SetTexture(m_startButtonTexture->GetData());
		creditOnButton.SetTexture(m_creditButtonTexture->GetData());

		// ��� ���� ��ü
		AudioClip* currentClip = musicPlayer.GetClip();
		AudioClip* nextClip = m_resourceManager->GetAudioClip("AudioClip_MainTitleBGM");

		if (currentClip != nextClip)
		{
			musicPlayer.SetClip(nextClip);
			musicPlayer.SetVolume(0.5f);
			musicPlayer.PlayLoop();
		}
        
		LoadAnimation(resourceManager);
		m_characterAnimator.SetAnimation(m_characterAnimation);
	}

	void Dispose() override
	{
		m_sceneManager = nullptr;
		m_resourceManager = nullptr;
		m_backgroundTexture = nullptr;
		m_startButtonTexture = nullptr;
		m_creditButtonTexture = nullptr;
	}

private:
	Button startButton{
		Vec3f { 0, -0.45, 0 },
		Vec3f { 0.6, 0.2f, 1.0f },
		Color4f { 0.25f, 0.25f, 0.25f, 1.0f }
	};

	Button creditOnButton{
		Vec3f { 0, -0.7f, 0 },
		Vec3f { 0.6, 0.2f, 1.0f },
		Color4f { 1.0f, 1.0f, 1.0f, 1.0f }
	};

	Button creditOffButton{
		Vec3f { -0.65, 0.65f, 0 },
		Vec3f { 0.15f, 0.15f, 1.0f },
		Color4f { 1.0f, 1.0f, 1.0f, 1.0f }
	};

	SceneManager* m_sceneManager = nullptr;
	ResourceManager* m_resourceManager = nullptr;
	bool showCredit = false;
	OrthoCamera m_camera;

	Texture2DAsset* m_backgroundTexture = nullptr;
	Texture2DAsset* m_startButtonTexture = nullptr;
	Texture2DAsset* m_creditButtonTexture = nullptr;
	Texture2DAsset* m_creditBackgroundTexture = nullptr;

	SpriteAnimator m_characterAnimator;
	SpriteAnimation m_characterAnimation;

	void StartGame() {
		if (m_sceneManager)
		{
			m_sceneManager->ScheduleSceneLoadById("Level1");
		}
	}

	void LoadAnimation(ResourceManager& resourceManager)
	{
		const float uvScaleX = 24.0f / 80.0f;
		const float uvScaleY = 24.0f / 72.0f;

		m_characterAnimation.frames = {
			{
				resourceManager.GetTexture2D("Texture_PlayerIdle0")->GetData(),
				{ (24.0f - 3.0f) / 80.0f,  24.0f / 72.0f, uvScaleX, uvScaleY }
			},
			{
				resourceManager.GetTexture2D("Texture_PlayerIdle1")->GetData(),
				{ (25.0f - 3.0f) / 80.0f,  24.0f / 72.0f, uvScaleX, uvScaleY }
			},
			{
				resourceManager.GetTexture2D("Texture_PlayerIdle2")->GetData(),
				{ (25.0f - 3.0f) / 80.0f,  24.0f / 72.0f, uvScaleX, uvScaleY }
			},
			{
				resourceManager.GetTexture2D("Texture_PlayerIdle3")->GetData(),
				{ (25.0f - 3.0f) / 80.0f,  24.0f / 72.0f, uvScaleX, uvScaleY }
			},
			{
				resourceManager.GetTexture2D("Texture_PlayerIdle4")->GetData(),
				{ (24.0f - 3.0f) / 80.0f,  24.0f / 72.0f, uvScaleX, uvScaleY }
			},
			{
				resourceManager.GetTexture2D("Texture_PlayerIdle5")->GetData(),
				{ (24.0f - 3.0f) / 80.0f,  24.0f / 72.0f, uvScaleX, uvScaleY }
			},
			{
				resourceManager.GetTexture2D("Texture_PlayerIdle6")->GetData(),
				{ (23.0f - 3.0f) / 80.0f,  24.0f / 72.0f, uvScaleX, uvScaleY }
			}
		};

		m_characterAnimation.duration = 1.0f;
		m_characterAnimation.loop = true;
	}
};