#include "EnginePCH.h"
#include "AnimationSequenceEditorPanel.h"
#include "Editor/AnimationSequenceEditor/AnimationSequenceEditor.h"

FAnimationSequenceEditorPanel::FAnimationSequenceEditorPanel(FAnimationSequenceEditor& InEditor, const char* InName)
	: Editor(InEditor)
	, PanelName(InName)
	, WindowName(PanelName + "###AnimationSequencePanel:" + InName + ":" + InEditor.GetViewerId())
{
}

bool FAnimationSequenceEditorPanel::Init()
{
	// 기본 패널은 별도로 준비할 자원이 없으며 파생 패널에서 재정의할 수 있음.
	return true;
}

void FAnimationSequenceEditorPanel::Tick(float DeltaTime)
{
	// 애니메이션과 프리뷰 월드의 갱신은 Viewer에서 담당함.
}

void FAnimationSequenceEditorPanel::OnRender()
{
	if (!IsOpen())
	{
		return;
	}

	ImGuiWindowClass WindowClass;
	WindowClass.ClassId = DockClassId;
	WindowClass.DockingAllowUnclassed = false;
	ImGui::SetNextWindowClass(&WindowClass);
	ImGui::SetNextWindowSize(ImVec2(480.0f, 320.0f), ImGuiCond_FirstUseEver);

	bool bOpen = IsOpen();
	if (ImGui::Begin(GetWindowName(), &bOpen))
	{
		DrawContent();
	}
	// Begin의 반환값과 관계없이 End를 호출함.
	ImGui::End();
	SetOpen(bOpen);
}

bool FAnimationSequenceEditorPanel::IsDetached(ImGuiID DockSpaceId) const
{
	// 플랫폼 창이 아닌 실제 도킹 트리의 소속으로 분리 여부를 판단함.
	const ImGuiWindow* Window = ImGui::FindWindowByName(GetWindowName());
	return Window && (!Window->DockNode || ImGui::DockNodeGetRootNode(Window->DockNode)->ID != DockSpaceId);
}
