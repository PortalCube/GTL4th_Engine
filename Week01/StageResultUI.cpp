#include "StageResultUI.h"
#include "Texture2DWrapper.h"
#include "ResourceManager.h"
#include "Scene.h"
#include "Game/Goal.h"

#include <string>
#include <format>

Color4f whiteColor = Color4f(1.0f, 1.0f, 1.0f, 1.0f);
Color4f blackColor = Color4f(0.0f, 0.0f, 0.0f, 1.0f);

StageResultUI::StageResultUI(ResourceManager* resourceManager, SceneManager* sceneManager, AudioPlayer* mainMusicPlayer)
	: m_resourceManager{ resourceManager }
	, m_sceneManager{ sceneManager }
	, m_mainMusicPlayer{ mainMusicPlayer }
{	
	m_font = resourceManager->GetFont("Font_Main");
	m_backgroundTexture = resourceManager->GetTexture2D("Texture_StageClearBackground");

	AudioClip* buttonSound = resourceManager->GetAudioClip("AudioClip_Click");
	float buttonSoundVolume = 0.25f;
	m_nextButton.SetClickSound(buttonSound, buttonSoundVolume);

	AudioClip* clearMusic = resourceManager->GetAudioClip("AudioClip_Clear");
	m_clearMusicPlayer.SetClip(clearMusic);
	m_clearMusicPlayer.SetVolume(0.25f);
}

void StageResultUI::Render(Renderer& renderer)
{
	if (!m_isVisible) { return; }

	int min = m_stageTime / 60;
	float sec = m_stageTime - min * 60;

	std::wstring titleMessage = std::format(L"스테이지 {} 클리어", m_stageNumber);
	std::wstring stageTimeMessage = std::format(L"걸린 시간: {:02}:{:05.2f}", min, sec);

	renderer.DrawTexturedQuad(Vec3f(0.0f, 0.0f, 0.0f), Vec3f(1.0f), Color4f(1.0f, 1.0f, 1.0f, 1.0f), m_backgroundTexture->GetData());

	D2D1_RECT_F area = D2D1::RectF(200.0f, 220.0f, 600.0f, 600.0f);
	renderer.DrawText(titleMessage, area, blackColor, *m_font, 24, HorizontalAlignment::Center, VerticalAlignment::Top);

	D2D1_RECT_F area2 = D2D1::RectF(200.0f, 260.0f, 600.0f, 600.0f);
	renderer.DrawText(stageTimeMessage, area2, blackColor, *m_font, 16, HorizontalAlignment::Center, VerticalAlignment::Top);

	m_nextButton.Render(renderer);
}

D2D1_RECT_F StageResultUI::GetArea() const
{
	Vec3f m_position = Vec3f(0.0f, 0.0f, 0.0f);
	Vec3f m_scale = Vec3f(1.0f, 1.0f, 1.0f);

	const Vec3f min = { m_position.x - m_scale.x / 2, m_position.y + m_scale.y / 2, 1.0f };
	const Vec3f max = { m_position.x + m_scale.x / 2, m_position.y - m_scale.y / 2, 1.0f };

	return D2D1::RectF(min.x, min.y, max.x, max.y);
}

void StageResultUI::Update(float deltaTime)
{
	if (!m_isVisible) { return; }

	m_nextButton.Update();
}

void StageResultUI::Show(float stageTime, std::string_view levelName)
{
	m_levelName = levelName;
	m_stageTime = stageTime;
	m_isVisible = true;

	if (m_levelName == "Level1")
	{
		m_stageNumber = 1;
		m_nextButton.SetTitle(L"다음 스테이지", m_font, whiteColor);
		m_nextButton.SetTapEvent([this]() { this->m_sceneManager->ScheduleSceneLoadById("Level2"); });
	}
	else if (m_levelName == "Level2")
	{
		m_stageNumber = 2;
		m_nextButton.SetTitle(L"다음 스테이지", m_font, whiteColor);
		m_nextButton.SetTapEvent([this]() { this->m_sceneManager->ScheduleSceneLoadById("Level3"); });
	}
	else if (m_levelName == "Level3")
	{
		m_stageNumber = 3;
		m_nextButton.SetTitle(L"타이틀로 돌아가기", m_font, whiteColor);
		m_nextButton.SetTapEvent([this]() { this->m_sceneManager->ScheduleSceneLoadById("TitleSceneWithCredit"); });
		m_clearMusicPlayer.Play();
		m_mainMusicPlayer->Stop();
	}
	else
	{
		m_stageNumber = 0;
		m_nextButton.SetTitle(L"타이틀로 돌아가기", m_font, whiteColor);
		m_nextButton.SetTapEvent([this]() { this->m_sceneManager->ScheduleSceneLoadById("TitleScene"); });
	}
}

void StageResultUI::Hide()
{
	m_isVisible = false;
}
