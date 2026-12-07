///////////////////////////////////////////////////////////////////////////////
// Name:        wx/msw/private/darkmode.h
// Purpose:     Dark mode support in wxMSW
// Author:      Vadim Zeitlin
// Created:     2022-06-25
// Copyright:   (c) 2022 Vadim Zeitlin <vadim@wxwidgets.org>
// Licence:     wxWindows licence
///////////////////////////////////////////////////////////////////////////////

#ifndef _WX_MSW_PRIVATE_DARKMODE_H_
#define _WX_MSW_PRIVATE_DARKMODE_H_

#include "wx/settings.h"

namespace wxMSWDarkMode
{

// Return true if the application is using dark mode: note that this will only
// be the case if wxApp::MSWEnableDarkMode() was called.
WXDLLIMPEXP_CORE
bool IsActive();

// Return true if the system has switched between dark and light modes.
// A control might need to take different actions to switch modes compared
// with just creating the control in dark mode.
WXDLLIMPEXP_CORE
bool HasChanged();
#if defined(__WXWINUI__) && wxUSE_WINUI3

// The appearance of the WinUI port is driven by the WinUI element theme and not
// by wxApp::MSWEnableDarkMode(). Applications still use wxSystemSettings to
// paint the surfaces they draw themselves, and the wxMSW code reused by the
// port uses it too, so the classic dark mode support has to follow the theme
// which is actually on screen: otherwise a dark window ends up filled with
// light system colours.
//
// This is called by the port whenever it resolves its shell theme policy and
// does nothing if the requested mode is already in effect.
WXDLLIMPEXP_CORE
bool SyncWithWinUITheme(bool dark);

#endif // __WXWINUI__ && wxUSE_WINUI3

// Enable or disable dark mode for the given TLW if appropriate.
void ConfigureTLW(HWND hwnd);

// Must be called when using auto-completion in a text control to ensure that
// its drop-down window uses dark mode when appropriate.
void EnableForAutoComplete();

// Helper function: call SetWindowTheme() and log a debug error if it fails.
void SetTheme(HWND hwnd,
              const wchar_t* themeName,
              const wchar_t* themeId = nullptr);

// Set dark theme for the given (child) window if appropriate.
//
// Optional theme name and ID can be specified if something other than the
// default "Explorer" should be used. If both theme name and theme ID are null,
// no theme is set.
void AllowForWindow(HWND hwnd,
                    const wchar_t* themeName = L"Explorer",
                    const wchar_t* themeId = nullptr);

// Return the colour value appropriate for dark mode if it's used or an invalid
// colour if it isn't.
wxColour GetColour(wxSystemColour index);

// Get the pen to use for drawing the border, see wxDarkModeSettings.
wxPen GetBorderPen();

// Return the background brush to be used by default in dark mode.
HBRUSH GetBackgroundBrush();

// Invert the colours of the given bitmap trying to keep it readable.
wxBitmap InvertBitmap(const wxBitmap& bmp);

// If dark mode is active, paint the given window using inverted colours by
// drawing it normally and then applying InvertBitmap() to it.
//
// Otherwise just return false without doing anything.
//
// This can only be called from WM_PAINT handler for a native control and
// assumes that this control handles WPARAM argument of WM_PAINT as HDC to
// paint on.
bool PaintIfNecessary(HWND hwnd, WXWNDPROC defWndProc);

// If dark mode is active and if the message is one of those used for menu
// drawing, process it and return true, otherwise just return false without
// doing anything.
bool
HandleMenuMessage(WXLRESULT* result,
                  wxWindow* w,
                  WXUINT nMsg,
                  WXWPARAM wParam,
                  WXLPARAM lParam);

void NotifySysColorChange();

// Hook procedure to enable dark mode for a common dialog.
UINT_PTR CALLBACK CommonDialogHookProc(HWND hwnd, UINT uiMsg, WPARAM wParam,
    LPARAM lParam);
// Return true if the DarkMode_DarkTheme theme is available. This theme was
// added in Windows 11 25H2 (build 26200).
bool HasDarkTheme();

// Draw"progress bar in dark mode: this is used when HasDarkTheme() returns
// false as there is no native support for doing this in this case.
void DrawGauge(wxDC& dc, const wxRect& rect, int value, int max, int flags);

// Draw a check box.
void DrawCheckBox(HDC hdc, const RECT& rect, int flags);

// Draw a radio button.
void DrawRadioButton(HDC hdc, const RECT& rect, int flags);

// Draw a spin button.
void DrawSpinButton(HWND hwnd, WXWNDPROC wndProc);

#if wxUSE_CALENDARCTRL
// Set calendar colours with MCM_SETCOLOR.
void CalendarSetColour(HWND hwnd);

// Update mouse position due to WM_MOUSEMOVE or WM_MOUSELEAVE message.
void CalendarMouseEvent(HWND hwnd, WXUINT msg, LPARAM lParam,
                        wxDateTime& mousePos);

// Draw a calendar control.
void CalendarPaint(HWND hwnd, WXWNDPROC wndProc,
                   wxDateTime mousePos, unsigned dayState);
#endif // wxUSE_CALENDARCTRL

// Draw a collapse button with the Windows 10 dark mode look and feel.
void DrawCollapseButton(HWND hwnd, HDC hdc, const RECT& rect, int flags);

} // namespace wxMSWDarkMode

namespace wxMSWImpl
{

// This function is not dark mode specific but reuses the code in darkmode.cpp,
// so it's implemented there as well.
void EnableRoundCorners(HWND hwnd);

// This function draws over the section where the scroll bars meet
// to maintain a consistent theme
void PaintScrollBarCorner(wxWindow* w);

} // namespace wxMSWImpl

#endif // _WX_MSW_PRIVATE_DARKMODE_H_
