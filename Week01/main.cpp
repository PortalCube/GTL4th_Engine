	
// 크래프톤 정글 테크랩 입학시험 코드 (참고용)

#pragma comment(lib, "user32")
#pragma comment(lib, "dwrite")
#pragma comment(lib, "d3d11")
#pragma comment(lib, "d3dcompiler")

#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include "InputManager.h"

#include "ImGui/imgui.h"
#include "ImGui/imgui_impl_win32.h"
#include "ImGui/imgui_impl_dx11.h"

#include "ResourceManager.h"
#include "AudioContext.h"
#include "AudioPlayer.h"
#include "GraphicsContext.h"
#include "Renderer.h"
#include "Scene.h"
#include "Game/TitleScene.h"
#include "Game/DevScene.h"
#include "Game/LevelScene.h"
#include "Game/LevelLoader.h"
#include "Game/LevelEditor.h"

#pragma region
#pragma endregion

#pragma region User Defined Types

#pragma endregion

void CreateDebugConsole()
{
	if (!AllocConsole())
		return;

	FILE* stream = nullptr;

	freopen_s(&stream, "CONOUT$", "w", stdout);
	freopen_s(&stream, "CONOUT$", "w", stderr);
	freopen_s(&stream, "CONIN$", "r", stdin);

	SetConsoleOutputCP(CP_UTF8);
	SetConsoleCP(CP_UTF8);

	std::ios::sync_with_stdio(true);

	SetConsoleTitleW(L"Debug Console");
}

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

LRESULT CALLBACK WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
	if (ImGui_ImplWin32_WndProcHandler(hWnd, message, wParam, lParam))
	{
		return true;
	}

	InputManager::GetInstance().ProcessMessage(message, wParam, lParam);

	switch (message)
	{
	case WM_DESTROY:
		PostQuitMessage(0);
		break;
	default:
		return DefWindowProc(hWnd, message, wParam, lParam);
	}

	return 0;
}

int WINAPI WinMain
(
	_In_ HINSTANCE hInstance,
	_In_opt_ HINSTANCE hPrevInstance,
	_In_ LPSTR lpCmdLine,
	_In_ int nShowCmd
)
{

#if _DEBUG
	CreateDebugConsole();
#endif

	WCHAR WindowClass[] = L"JungleTechLabWindowClass";
	WCHAR Title[] = L"JungleTechLabExam";

	WNDCLASSW wndclass = { 0, WndProc, 0, 0, 0, 0, 0, 0, 0, WindowClass };
	RegisterClassW(&wndclass);

	RECT rc = { 0, 0, ScreenWidth, ScreenHeight };
	AdjustWindowRectEx(&rc, WS_OVERLAPPEDWINDOW, false, 0);
	int windowWidth = rc.right - rc.left;
	int windowHeight = rc.bottom - rc.top;

	HWND hWnd = CreateWindowExW(0, WindowClass, Title, WS_POPUP | WS_VISIBLE | WS_OVERLAPPEDWINDOW,
		CW_USEDEFAULT, CW_USEDEFAULT, windowWidth, windowHeight,
		nullptr, nullptr, hInstance, nullptr);

	GraphicsContext graphicsContext;
	graphicsContext.Create(hWnd);

	Renderer renderer;
	renderer.Create(graphicsContext);

	AudioContext audioContext;
	audioContext.Initialize();

	ResourceManager resourceManager{ graphicsContext, audioContext };
	resourceManager.Initialize();

	// 이미지/텍스쳐 -> Texture_(이름)
	// 폰트 -> Font_(이름)
	// 오디오 클립 -> AudioClip_(이름)
	resourceManager.LoadTexture2D("Texture_Test", "Assets/Image/test.png");
    resourceManager.LoadTexture2D("Texture_Goal", "Assets/Image/diamond.png");
	resourceManager.LoadFont("Font_Test", "Assets/Font/NanumGothic.ttf", "NanumGothic");

	resourceManager.LoadFont("Font_Main", "Assets/Font/NanumGothic.ttf", "NanumGothic");
	resourceManager.LoadTexture2D("Texture_Test2", "Assets/Image/texture_16px78.png");
	resourceManager.LoadTexture2D("Texture_Title", "Assets/Image/title_background.png");
	resourceManager.LoadTexture2D("Texture_Platform0", "Assets/Image/platform_fixed.png");
	resourceManager.LoadTexture2D("Texture_Platform1", "Assets/Image/platform_moving.png");
	resourceManager.LoadTexture2D("Texture_Platform2", "Assets/Image/platform_fading.png");
	resourceManager.LoadTexture2D("Texture_Platform3", "Assets/Image/platform_switch.png");
	resourceManager.LoadTexture2D("Texture_BackgrounFront", "Assets/Image/background_front.png");
	resourceManager.LoadTexture2D("Texture_BackgrounBack", "Assets/Image/background_back.png");
	resourceManager.LoadTexture2D("Texture_StartButton", "Assets/Image/button_start.png");
	resourceManager.LoadTexture2D("Texture_CreditButton", "Assets/Image/button_credit.png");
	resourceManager.LoadTexture2D("Texture_StageClearBackground", "Assets/Image/clear_background.png");
	resourceManager.LoadTexture2D("Texture_Credit", "Assets/Image/credit.png");
	resourceManager.LoadTexture2D("Texture_Button", "Assets/Image/button_normal.png");
	resourceManager.LoadTexture2D("Texture_SandClock1", "Assets/Image/SandClock/1.png");
	resourceManager.LoadTexture2D("Texture_SandClock2", "Assets/Image/SandClock/2.png");
	resourceManager.LoadTexture2D("Texture_SandClock3", "Assets/Image/SandClock/3.png");
	resourceManager.LoadTexture2D("Texture_SandClock4", "Assets/Image/SandClock/4.png");
	resourceManager.LoadTexture2D("Texture_SandClock5", "Assets/Image/SandClock/5.png");
	resourceManager.LoadTexture2D("Texture_SandClock6", "Assets/Image/SandClock/6.png");
	resourceManager.LoadTexture2D("Texture_SandClock7", "Assets/Image/SandClock/7.png");
	resourceManager.LoadTexture2D("Texture_SandClock8", "Assets/Image/SandClock/8.png");

	resourceManager.LoadTexture2D("Texture_Test2", "Assets/Image/texture_16px78.png");
	resourceManager.LoadAudioClip("AudioClip_BGM", "Assets/Audio/bgm.mp3");
	resourceManager.LoadAudioClip("AudioClip_Click", "Assets/Audio/click.mp3");
	resourceManager.LoadAudioClip("AudioClip_JumpBegin", "Assets/Audio/jump_begin.mp3");
	resourceManager.LoadAudioClip("AudioClip_JumpEnd", "Assets/Audio/jump_end.mp3");
	resourceManager.LoadAudioClip("AudioClip_Landing", "Assets/Audio/landing.mp3");
	resourceManager.LoadAudioClip("AudioClip_Respawn", "Assets/Audio/respawn.mp3");
	resourceManager.LoadAudioClip("AudioClip_Clear", "Assets/Audio/clear.mp3");
	resourceManager.LoadAudioClip("AudioClip_MainTitleBGM", "Assets/Audio/main_title.mp3");

	AudioPlayer* musicPlayer = new AudioPlayer();

	resourceManager.LoadTexture2D("Texture_PlayerIdle0", "Assets/Image/Player/idle_00.png");
	resourceManager.LoadTexture2D("Texture_PlayerIdle1", "Assets/Image/Player/idle_01.png");
	resourceManager.LoadTexture2D("Texture_PlayerIdle2", "Assets/Image/Player/idle_02.png");
	resourceManager.LoadTexture2D("Texture_PlayerIdle3", "Assets/Image/Player/idle_03.png");
	resourceManager.LoadTexture2D("Texture_PlayerIdle4", "Assets/Image/Player/idle_04.png");
	resourceManager.LoadTexture2D("Texture_PlayerIdle5", "Assets/Image/Player/idle_05.png");
	resourceManager.LoadTexture2D("Texture_PlayerIdle6", "Assets/Image/Player/idle_06.png");

	Texture2DAsset* testTexture = resourceManager.GetTexture2D("Texture_Test");
	Font* testFont = resourceManager.GetFont("Font_Test");
	SceneManager sceneManager(renderer, resourceManager, graphicsContext, *musicPlayer);
	sceneManager.AddScene<TitleScene>("TitleScene", false);
	sceneManager.AddScene<TitleScene>("TitleSceneWithCredit", true);
	sceneManager.AddScene<DevScene>("DevScene");
	sceneManager.AddScene<LevelScene>("Level1", "Level1.json");
	sceneManager.AddScene<LevelScene>("Level2", "Level2.json");
	sceneManager.AddScene<LevelScene>("Level3", "Level3.json");

#if 1
	sceneManager.ScheduleSceneLoadById("TitleScene");
#else
	sceneManager.ScheduleSceneLoadById("DevScene");
#endif

	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);

	LARGE_INTEGER previousTime;
	QueryPerformanceCounter(&previousTime);

	// Setup Dear ImGui contextt
	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGuiIO& io = ImGui::GetIO();

	// Setup Platform/Renderer backends
	ImGui_ImplWin32_Init(reinterpret_cast<void*>(hWnd));
	ImGui_ImplDX11_Init(graphicsContext.GetDevice(), graphicsContext.GetDeviceContext());

	const float frameTime = 1.f / 60;
	
	double elapsedTime = 0.0;
	double timeSinceStart = 0.0f;

	bool bUseGraviry = true;
	bool bIsExit = false;

	while (!bIsExit)
	{
		LARGE_INTEGER currentTime;
		QueryPerformanceCounter(&currentTime);

		MSG msg;

		while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE))
		{
			TranslateMessage(&msg);
			DispatchMessage(&msg);

			if (msg.message == WM_QUIT)
			{
				bIsExit = true;
				break;
			}
		}

		double deltaTime = static_cast<double>(currentTime.QuadPart - previousTime.QuadPart) / static_cast<double>(frequency.QuadPart);
		previousTime = currentTime;

		deltaTime = min(deltaTime, 0.1);

		sceneManager.LoadScheduledScene();
		sceneManager.UpdateCurrentScene(static_cast<float>(deltaTime));

		renderer.BeginFrame();

		sceneManager.RenderCurrentScene();

		renderer.EndFrame();

		ImGui_ImplDX11_NewFrame();
		ImGui_ImplWin32_NewFrame();
		ImGui::NewFrame();
		
		// TODO: Update
		sceneManager.GetCurrentScene().RenderImGui();

		ImGui::Render();
		ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

		graphicsContext.SwapBuffer();
		
		timeSinceStart += deltaTime;

		InputManager::GetInstance().Update();
		do
		{
			Sleep(0);
			QueryPerformanceCounter(&currentTime);
			elapsedTime = (currentTime.QuadPart - previousTime.QuadPart) * 1000.0 / frequency.QuadPart;
		} while (elapsedTime < frameTime);
	}
	
	sceneManager.DisposeCurrentScene();

	ImGui_ImplDX11_Shutdown();
	ImGui_ImplWin32_Shutdown();
	ImGui::DestroyContext();

	delete musicPlayer;
	resourceManager.Release();
	audioContext.Release();
	renderer.Release();
	graphicsContext.Release();

	return 0;
}