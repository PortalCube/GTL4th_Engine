#pragma once

#include <string>

#include "Core.h"
#include "Renderer.h"
#include "Button.h"
#include "Core.h"


class Texture2DAsset;
class ResourceManager;
class SceneManager;
class Goal;

class StageResultUI
{
private:
	std::string m_levelName = "";
	int m_stageNumber = 1;
	bool m_isFinalStage = false;

	float m_stageTime = 0.0f;

	ResourceManager* m_resourceManager = nullptr;
	SceneManager* m_sceneManager = nullptr;
	Texture2DAsset* m_backgroundTexture = nullptr;
	Font* m_font = nullptr;

	AudioPlayer m_clearMusicPlayer;
	AudioPlayer* m_mainMusicPlayer;

	Button m_nextButton{Vec3f(0.0f, -0.35f, 0.0f), Vec3f(0.6f, 0.15f, 1.0f), Color4f(0.25f, 0.25f, 0.25f, 1.0f)};

	bool m_isVisible = false;

public:
	StageResultUI(ResourceManager* resourceManager, SceneManager* sceneManager, AudioPlayer* mainMusicPlayer);
	
	D2D1_RECT_F GetArea() const;

	void Render(Renderer& renderer);
	void Update(float deltaTime);

	void Show(float stageTime, std::string_view levelName);
	void Hide();
};