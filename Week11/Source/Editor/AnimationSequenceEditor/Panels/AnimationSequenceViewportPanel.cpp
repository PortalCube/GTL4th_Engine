#include "EnginePCH.h"
#include "AnimationSequenceViewportPanel.h"
#include "Editor/AnimationSequenceEditor/AnimationSequenceEditor.h"
#include "Editor/Viewports/EditorViewportClient.h"

FAnimationSequenceViewportPanel::FAnimationSequenceViewportPanel(FAnimationSequenceEditor& InEditor)
	: FAnimationSequenceEditorPanel(InEditor, "Viewport")
{
}

void FAnimationSequenceViewportPanel::DrawContent()
{
	FEditorViewportClient* Client = Editor.GetViewportClient();
	const ImVec2 Size = ImGui::GetContentRegionAvail();
	if (!Client || Size.x < 1.0f || Size.y < 1.0f)
	{
		Editor.SetViewportState(0, 0, {});
		return;
	}

	// 이미지 영역을 입력 대상으로 등록하고 준비된 렌더 타깃을 표시함.
	const ImVec2 Origin = ImGui::GetCursorScreenPos();
	ImGui::InvisibleButton("##AnimationSequenceViewport", Size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
	if (FTexture2D* Target = Client->GetColorTarget(); Target && Target->GetSRV())
	{
		ImGui::GetWindowDrawList()->AddImage(Target->GetSRV(), Origin, ImVec2(Origin.x + Size.x, Origin.y + Size.y));
	}

	const bool bHovered = ImGui::IsItemHovered();
	const bool bFocused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
	const ImGuiIO& IO = ImGui::GetIO();
	if (bHovered && bFocused && !IO.AppFocusLost && ImGui::IsKeyPressed(ImGuiKey_F, false))
	{
		Editor.RequestFocusPreviewMesh();
	}

	// ImGui 입력을 사용하여 분리된 플랫폼 창에서도 카메라를 조작함.
	FViewportCameraInput Input = {};
	Input.bCaptured = bFocused && !IO.AppFocusLost && ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Right);
	Input.bAllowWheel = bHovered && !IO.AppFocusLost;
	Input.bForward = ImGui::IsKeyDown(ImGuiKey_W);
	Input.bBackward = ImGui::IsKeyDown(ImGuiKey_S);
	Input.bRight = ImGui::IsKeyDown(ImGuiKey_D);
	Input.bLeft = ImGui::IsKeyDown(ImGuiKey_A);
	Input.bUp = ImGui::IsKeyDown(ImGuiKey_E);
	Input.bDown = ImGui::IsKeyDown(ImGuiKey_Q);
	Input.MouseX = IO.MouseDelta.x;
	Input.MouseY = IO.MouseDelta.y;
	Input.Wheel = IO.MouseWheel * 120.0f;
	Editor.SetViewportState(static_cast<uint32>(Size.x), static_cast<uint32>(Size.y), Input);
}
