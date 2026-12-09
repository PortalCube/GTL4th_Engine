#pragma once

#include "Math/Rect.h"

// OS 커서 제어 (Win32). 게임 뷰포트의 마우스 캡처가 쓴다. 좌표는 모두 화면(스크린) 좌표다.
class FPlatformCursor
{
public:
	// ShowCursor는 표시 카운터라, 여러 번 숨겨도 한 번만 내리고 한 번만 올린다
	static void SetVisible(bool bVisible);

	// 커서가 영역 밖으로 나가지 못하게 묶는다. nullptr이면 해제
	static void ClipTo(const FRect* ScreenRect);

	// 커서를 영역 가운데로 옮기고, 그 위치를 FInputSystem의 기준점으로 맞춘다.
	// 그래야 되돌린 이동이 다음 프레임의 마우스 델타로 잡히지 않는다.
	static void CenterIn(const FRect& ScreenRect);

private:
	FPlatformCursor() = delete;
	static inline bool bHidden = false;
};
