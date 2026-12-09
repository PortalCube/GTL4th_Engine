#include "EnginePCH.h"
#include "Input/PlatformCursor.h"
#include "Input/InputSystem.h"

namespace
{
	RECT ToWin32(const FRect& Rect)
	{
		return {
			static_cast<LONG>(Rect.X), static_cast<LONG>(Rect.Y),
			static_cast<LONG>(Rect.X + Rect.Width), static_cast<LONG>(Rect.Y + Rect.Height) };
	}
}

void FPlatformCursor::SetVisible(bool bVisible)
{
	if (bHidden == !bVisible)
		return;
	bHidden = !bVisible;
	::ShowCursor(bVisible ? TRUE : FALSE);
}

void FPlatformCursor::ClipTo(const FRect* ScreenRect)
{
	if (!ScreenRect)
	{
		::ClipCursor(nullptr);
		return;
	}
	const RECT Clip = ToWin32(*ScreenRect);
	::ClipCursor(&Clip);
}

void FPlatformCursor::CenterIn(const FRect& ScreenRect)
{
	const POINT Center{
		static_cast<LONG>(ScreenRect.X + ScreenRect.Width * 0.5f),
		static_cast<LONG>(ScreenRect.Y + ScreenRect.Height * 0.5f) };
	::SetCursorPos(Center.x, Center.y);

	// FInputSystem은 커서 아래 창의 클라이언트 좌표로 마우스 위치를 받는다
	POINT Client = Center;
	if (const HWND Target = ::WindowFromPoint(Center))
		::ScreenToClient(Target, &Client);
	FInputSystem::SyncMousePosition(Client.x, Client.y);
}
