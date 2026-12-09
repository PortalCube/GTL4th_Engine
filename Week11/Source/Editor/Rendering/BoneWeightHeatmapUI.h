#pragma once

// Settings의 Bone Visualization 그룹에 가중치 체크박스와 선택 본 이름, 범례를 표시함.
// 체크박스에서 표시 설정이 변경되면 true를 반환함.
bool DrawBoneWeightHeatmapSettings(bool& bEnabled, const char* SelectedBoneName, bool bHasMesh);

// Heatmap 셰이더와 같은 색상 구간 및 가중치 눈금을 표시함.
void DrawBoneWeightHeatmapLegend();
