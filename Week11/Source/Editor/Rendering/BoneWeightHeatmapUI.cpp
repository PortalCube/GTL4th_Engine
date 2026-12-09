#include "EnginePCH.h"
#include "BoneWeightHeatmapUI.h"

#include "imgui.h"

#include <algorithm>

// Bone Visualization 그룹 안에서 Viewer가 전달한 현재 표시 설정을 조작함.
bool DrawBoneWeightHeatmapSettings(bool& bEnabled, const char* SelectedBoneName, bool bHasMesh)
{
	ImGui::PushID("BoneWeightHeatmapSettings");

	// 메시가 없어도 이미 켜진 설정은 사용자가 끌 수 있게 함.
	ImGui::BeginDisabled(!bHasMesh && !bEnabled);
	const bool bChanged = ImGui::Checkbox("Selected Bone Weight", &bEnabled);
	ImGui::EndDisabled();

	if (bEnabled)
	{
		if (!bHasMesh)
		{
			ImGui::TextDisabled("Select a preview mesh.");
		}
		else if (!SelectedBoneName || SelectedBoneName[0] == '\0')
		{
			ImGui::TextDisabled("Select a bone in the bone tree.");
		}
		else
		{
			// 긴 본 이름은 설정 패널 너비에 맞춰 줄바꿈함.
			ImGui::TextWrapped("Bone: %s", SelectedBoneName);
		}

		// 선택 전에도 색상과 가중치의 대응 관계를 확인할 수 있게 함.
		DrawBoneWeightHeatmapLegend();
	}

	ImGui::PopID();
	return bChanged;
}

// 셰이더와 같은 기준색을 사용하여 연속적인 가중치 범례를 그림.
void DrawBoneWeightHeatmapLegend()
{
	const float BarWidth = ImGui::GetContentRegionAvail().x;
	if (BarWidth <= 0.0f)
	{
		return;
	}

	const float BarHeight = std::max(12.0f, ImGui::GetFrameHeight() * 0.6f);
	const ImVec2 BarMin = ImGui::GetCursorScreenPos();
	const ImVec2 BarMax(BarMin.x + BarWidth, BarMin.y + BarHeight);

	ImDrawList* DrawList = ImGui::GetWindowDrawList();

	// BoneWeightHeatmap.hlsl의 기준색과 동일하게 구성함.
	// 가중치 0, 0.25, 0.5, 0.75, 1에 각각 대응함.
	const ImU32 Colors[] =
	{
		ImGui::GetColorU32(ImVec4(0.0f, 0.0f, 1.0f, 1.0f)),
		ImGui::GetColorU32(ImVec4(0.0f, 1.0f, 1.0f, 1.0f)),
		ImGui::GetColorU32(ImVec4(0.0f, 1.0f, 0.0f, 1.0f)),
		ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 0.0f, 1.0f)),
		ImGui::GetColorU32(ImVec4(1.0f, 0.0f, 0.0f, 1.0f)),
	};

	const float SegmentWidth = BarWidth * 0.25f;

	for (int32 SegmentIndex = 0; SegmentIndex < 4; ++SegmentIndex)
	{
		const float LeftX = BarMin.x + SegmentWidth * float(SegmentIndex);
		const float RightX = BarMin.x + SegmentWidth * float(SegmentIndex + 1);

		// 위·아래의 같은 쪽 모서리에 같은 색을 지정하여 가로로만 보간함.
		DrawList->AddRectFilledMultiColor(ImVec2(LeftX, BarMin.y), ImVec2(RightX, BarMax.y), Colors[SegmentIndex], Colors[SegmentIndex + 1], Colors[SegmentIndex + 1], Colors[SegmentIndex]);
	}

	DrawList->AddRect(BarMin, BarMax, ImGui::GetColorU32(ImGuiCol_Border));

	// 직접 그린 막대가 UI 레이아웃에서도 공간을 차지하도록 등록함.
	ImGui::Dummy(ImVec2(BarWidth, BarHeight));

	const char* Labels[] = { "0", "0.25", "0.5", "0.75", "1" };
	const float LabelWidth = ImGui::CalcTextSize("0.75").x;
	const float ItemSpacing = ImGui::GetStyle().ItemSpacing.x;

	// 좁은 패널에서는 눈금 개수를 줄여 숫자가 겹치지 않게 함.
	// 색상 구간은 유지하고 숫자 표시만 5개 → 3개 → 2개로 조절함.
	int32 LabelStep = 1;

	if (BarWidth < LabelWidth * 5.0f + ItemSpacing * 4.0f)
	{
		LabelStep = 2;
	}

	if (BarWidth < LabelWidth * 3.0f + ItemSpacing * 2.0f)
	{
		LabelStep = 4;
	}

	const ImVec2 LabelOrigin = ImGui::GetCursorScreenPos();
	const float LabelHeight = ImGui::GetTextLineHeight();

	for (int32 LabelIndex = 0; LabelIndex < 5; LabelIndex += LabelStep)
	{
		const ImVec2 TextSize = ImGui::CalcTextSize(Labels[LabelIndex]);

		// 해당 가중치의 위치를 구한 뒤 숫자가 중앙에 오도록 배치함.
		const float Weight = float(LabelIndex) * 0.25f;
		const float DesiredX = BarMin.x + BarWidth * Weight - TextSize.x * 0.5f;

		// 양 끝 숫자가 패널 바깥으로 나가지 않도록 위치를 제한함.
		const float MaximumX = std::max(BarMin.x, BarMax.x - TextSize.x);
		const float LabelX = std::clamp(DesiredX, BarMin.x, MaximumX);

		DrawList->AddText(ImVec2(LabelX, LabelOrigin.y), ImGui::GetColorU32(ImGuiCol_Text), Labels[LabelIndex]);
	}

	// 눈금 문자 영역도 다음 UI 항목과 겹치지 않게 확보함.
	ImGui::Dummy(ImVec2(BarWidth, LabelHeight));
}
