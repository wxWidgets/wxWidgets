///////////////////////////////////////////////////////////////////////////////
// Name:        src/msw/darkmode.cpp
// Purpose:     Support for dark mode in wxMSW
// Author:      Vadim Zeitlin
// Created:     2022-06-24
// Copyright:   (c) 2022 Vadim Zeitlin <vadim@wxwidgets.org>
// Licence:     wxWindows licence
///////////////////////////////////////////////////////////////////////////////

/*
    The code in this file is based on the following sources:

    - win32-darkmode by Richard Yu (https://github.com/ysc3839/win32-darkmode)
    - UAH menu by adzm (https://github.com/adzm/win32-custom-menubar-aero-theme)
 */

// ============================================================================
// declarations
// ============================================================================

// ----------------------------------------------------------------------------
// headers
// ----------------------------------------------------------------------------

// for compilers that support precompilation, includes "wx.h".
#include "wx/wxprec.h"

// Allow predefining this as 0 to disable dark mode support completely.
#ifndef wxUSE_DARK_MODE
    // Otherwise enable it by default.
    #define wxUSE_DARK_MODE 1
#endif

#ifndef WX_PRECOMP
    #include "wx/app.h"
    #include "wx/dc.h"
    #include "wx/settings.h"
#endif

#include "wx/dynlib.h"
#include "wx/module.h"
#include "wx/renderer.h"

#include "wx/msw/darkmode.h"
#include "wx/msw/uxtheme.h"

#include "wx/msw/private/darkmode.h"
#include <windowsx.h>

#if defined(__WXWINUI__) && wxUSE_WINUI3
    #include "wx/winui/winui.h"
#endif

// In the WinUI port, the appearance is driven by the WinUI element theme, which
// can be changed at any time (unlike the classic dark mode support which can
// only be set up before the windows are created).
#if defined(__WXWINUI__) && wxUSE_WINUI3
static wxApp::AppearanceResult wxWinUIForwardAppearance(wxApp::Appearance a)
{
    wxWinUIAppTheme theme;
    switch ( a )
    {
        case wxApp::Appearance::Light: theme = wxWinUIAppTheme::Light; break;
        case wxApp::Appearance::Dark:  theme = wxWinUIAppTheme::Dark;  break;
        default:                       theme = wxWinUIAppTheme::System; break;
    }

    wxWinUISetAppTheme(theme);
    return wxApp::AppearanceResult::Ok;
}
#endif

// ----------------------------------------------------------------------------
// Module keeping dark mode-related data and wrapping DwmSetWindowAttribute()
// ----------------------------------------------------------------------------

namespace
{

// This function is documented, but we still load it dynamically to avoid
// having to link with dwmapi.lib.
typedef HRESULT
(WINAPI *DwmSetWindowAttribute_t)(HWND, DWORD, const void*, DWORD);

} // anonymous namespace

class wxDarkModeModule : public wxModule
{
public:
    virtual bool OnInit() override { return true; }
    virtual void OnExit() override
    {
        if ( ms_autoCompleteHook )
        {
            ::UnhookWinEvent(ms_autoCompleteHook);
            ms_autoCompleteHook = nullptr;
        }

        ms_settings.reset();

        ms_pfnDwmSetWindowAttribute = (DwmSetWindowAttribute_t)-1;
        ms_dllDWM.Unload();
    }

    // Takes ownership of the provided pointer.
    static void SetSettings(wxDarkModeSettings* settings)
    {
        ms_settings.reset(settings);
    }

    // Returns the currently used settings: may only be called when the dark
    // mode is on.
    static wxDarkModeSettings& GetSettings()
    {
        return *ms_settings;
    }

    static bool HasSettings()
    {
        return ms_settings != nullptr;
    }

    static DwmSetWindowAttribute_t GetDwmSetWindowAttribute()
    {
        if ( ms_pfnDwmSetWindowAttribute == (DwmSetWindowAttribute_t)-1 )
        {
            ms_dllDWM.Load(wxS("dwmapi.dll"), wxDL_VERBATIM | wxDL_QUIET);
            wxDL_INIT_FUNC(ms_pfn, DwmSetWindowAttribute, ms_dllDWM);
        }

        return ms_pfnDwmSetWindowAttribute;
    }

    // The hook used for auto-completion windows, if it was installed.
    static bool HasAutoCompleteHook() { return ms_autoCompleteHook != nullptr; }
    static void SetAutoCompleteHook(HWINEVENTHOOK hook)
    {
        ms_autoCompleteHook = hook;
    }

private:
    static wxDynamicLibrary ms_dllDWM;
    static DwmSetWindowAttribute_t ms_pfnDwmSetWindowAttribute;

    static std::unique_ptr<wxDarkModeSettings> ms_settings;

    static HWINEVENTHOOK ms_autoCompleteHook;

    wxDECLARE_DYNAMIC_CLASS(wxDarkModeModule);
};

wxIMPLEMENT_DYNAMIC_CLASS(wxDarkModeModule, wxModule);

wxDynamicLibrary wxDarkModeModule::ms_dllDWM;
std::unique_ptr<wxDarkModeSettings> wxDarkModeModule::ms_settings;
HWINEVENTHOOK wxDarkModeModule::ms_autoCompleteHook = nullptr;

DwmSetWindowAttribute_t
wxDarkModeModule::ms_pfnDwmSetWindowAttribute = (DwmSetWindowAttribute_t)-1;

// Implemented here to ensure that it's generated inside the DLL.
wxDarkModeSettings::~wxDarkModeSettings() = default;

#if wxUSE_DARK_MODE

#ifndef WX_PRECOMP
    #include "wx/bitmap.h"
    #include "wx/dcmemory.h"
    #include "wx/image.h"
    #include "wx/log.h"
#endif // WX_PRECOMP

#include "wx/msw/dc.h"

#include "wx/msw/private/custompaint.h"
#include "wx/msw/private/dc.h"
#include "wx/msw/private/menu.h"
#include "wx/msw/private/metrics.h"

#include <memory>

#if wxUSE_LOG_TRACE
static const char* TRACE_DARKMODE = "msw-darkmode";
#endif // wxUSE_LOG_TRACE

namespace
{

// Constants for use with SetPreferredAppMode().
enum PreferredAppMode
{
    AppMode_Default,
    AppMode_AllowDark,
    AppMode_ForceDark,
    AppMode_ForceLight
};

PreferredAppMode gs_appMode = AppMode_Default;

// The initial dark mode state.
bool gs_wasActiveOnStartup  = false;
bool gs_wasActiveOnStartupIsSet = false;

// The return value for HasChanged().
bool gs_hasChanged = false;

// Set to true when EnableForAutoComplete() is called for the first time.
bool gs_autoCompleteUsed = false;

// Install the hook used for auto-completion windows if necessary.
void InstallAutoCompleteHookIfNeeded();

template <typename T>
bool TryLoadByOrd(T& func, const wxDynamicLibrary& lib, int ordinal)
{
    func = (T)lib.GetByOrdinal(ordinal);
    if ( !func )
    {
        wxLogTrace(TRACE_DARKMODE,
                   "Required function with ordinal %d not found", ordinal);
        return false;
    }

    return true;
}

} // anonymous namespace

// ============================================================================
// implementation
// ============================================================================

namespace wxMSWImpl
{

// Global pointers of the functions we use: they're not only undocumented, but
// don't appear in the SDK headers at all.
//
// Note that, not being public, they use C++ bool type and not Win32 BOOL.
void (WINAPI *gs_RefreshImmersiveColorPolicyState)() = nullptr;
bool (WINAPI *gs_ShouldAppsUseDarkMode)() = nullptr;
bool (WINAPI *gs_AllowDarkModeForWindow)(HWND hwnd, bool allow) = nullptr;
PreferredAppMode (WINAPI *gs_SetPreferredAppMode)(PreferredAppMode appMode) = nullptr;
void (WINAPI *gs_FlushMenuThemes)() = nullptr;

// Wrappers for the undocumented functions, to make sure we never dereference
// a null function pointer.

void RefreshImmersiveColorPolicyState()
{
    if ( gs_RefreshImmersiveColorPolicyState == nullptr )
        return;
    gs_RefreshImmersiveColorPolicyState();
}

bool ShouldAppsUseDarkMode()
{
    if (gs_ShouldAppsUseDarkMode == nullptr)
        return false;
    return gs_ShouldAppsUseDarkMode();
}

bool AllowDarkModeForWindow(HWND hwnd, bool allow)
{
    if (gs_AllowDarkModeForWindow == nullptr)
        return false;
    return gs_AllowDarkModeForWindow(hwnd, allow);
}

PreferredAppMode SetPreferredAppMode(PreferredAppMode appMode)
{
    if (gs_SetPreferredAppMode == nullptr)
        return AppMode_Default;
    return gs_SetPreferredAppMode(appMode);
}

void FlushMenuThemes()
{
    if ( gs_FlushMenuThemes == nullptr )
        return;
    gs_FlushMenuThemes();
}

bool InitDarkMode()
{
    // Enable dark mode for Windows 10 1903 (build 18362) and later.
    // In theory, dark mode support was added in v1809 (build 17763). However,
    // the undocumented functions changed in v1903. So enable
    // it for all later versions, even though in practice this code has been
    // mostly tested under v2004 ("20H1", build number 19041) and later ones.
    if ( !wxCheckOsVersion(10, 0, 18362) )
    {
        wxLogTrace(TRACE_DARKMODE, "Unsupported due to OS version");
        return false;
    }

    wxLoadedDLL dllUxTheme(wxS("uxtheme.dll"));

    // These functions are not only undocumented but are not even exported by
    // name, and have to be resolved using their ordinals.
    return TryLoadByOrd(gs_RefreshImmersiveColorPolicyState, dllUxTheme, 104) &&
           TryLoadByOrd(gs_ShouldAppsUseDarkMode, dllUxTheme, 132) &&
           TryLoadByOrd(gs_AllowDarkModeForWindow, dllUxTheme, 133) &&
           TryLoadByOrd(gs_SetPreferredAppMode, dllUxTheme, 135) &&
           TryLoadByOrd(gs_FlushMenuThemes, dllUxTheme, 136);
}

// This function is only used in this file as it's more clear than using
// IsActive() without the namespace name -- but in the rest of our code, it's
// IsActive() which is more clear.
bool ShouldUseDarkMode()
{
    switch ( gs_appMode )
    {
        case AppMode_Default:
            // Dark mode support not enabled, don't try using dark mode.
            return false;

        case AppMode_AllowDark:
            // Follow the global setting.
            return wxMSWImpl::ShouldAppsUseDarkMode();

        case AppMode_ForceDark:
            return true;

        case AppMode_ForceLight:
            return false;
    }

    wxFAIL_MSG( "unreachable" );

    return false;
}

} // namespace wxMSWImpl

// ----------------------------------------------------------------------------
// Public API
// ----------------------------------------------------------------------------

bool wxApp::MSWEnableDarkMode(DarkMode flags, wxDarkModeSettings* settings)
{
    if ( !wxMSWImpl::InitDarkMode() )
        return false;

    PreferredAppMode mode = PreferredAppMode::AppMode_Default;
    switch ( flags )
    {
        case DarkMode_Auto:
            mode = PreferredAppMode::AppMode_AllowDark;
            break;

        case DarkMode_Always:
            mode = PreferredAppMode::AppMode_ForceDark;
            break;

        case DarkMode_Never:
            mode = PreferredAppMode::AppMode_ForceLight;
            break;
    }

    wxCHECK_MSG( mode != PreferredAppMode::AppMode_Default, false,
                 "invalid dark mode flags specified" );

    const DWORD rc = wxMSWImpl::SetPreferredAppMode(mode);

    // It's supposed to return the old mode normally.
    if ( rc != static_cast<DWORD>(gs_appMode) )
    {
        wxLogTrace(TRACE_DARKMODE,
                   "SetPreferredAppMode(%d) unexpectedly returned %d",
                   mode, rc);
    }

    // Update the active state so that ShouldAppsUseDarkMode() called by
    // wxMSWDarkMode::IsActive() returns the correct value even if no windows
    // had been created yet.
    wxMSWImpl::RefreshImmersiveColorPolicyState();

    gs_appMode = mode;

    // Auto-completion could have been used before dark mode was enabled.
    InstallAutoCompleteHookIfNeeded();

    // Initialize gs_wasActiveOnStartup only one time and only before a window
    // is created. If we first reach here after a window was created, then
    // dark mode was not active upon startup.
    if ( !gs_wasActiveOnStartupIsSet && wxTopLevelWindows.IsEmpty() )
    {
        gs_wasActiveOnStartup = wxMSWDarkMode::IsActive();
        gs_wasActiveOnStartupIsSet = true;
    }

    // Set up the settings to use, allocating a default one if none specified.
    if ( !settings )
        settings = new wxDarkModeSettings();

    wxDarkModeModule::SetSettings(settings);

    // If we were called after the main window was created, propagate the
    // change.
    wxWindow* topWindow = GetTopWindow();
    if ( topWindow != nullptr )
        ::SendMessage(topWindow->GetHWND(), WM_SYSCOLORCHANGE, 0, 0);
    else // Otherwise just update dark mode status.
        wxMSWDarkMode::NotifySysColorChange();

    return true;
}

wxApp::AppearanceResult wxApp::SetAppearance(Appearance appearance)
{
#if defined(__WXWINUI__) && wxUSE_WINUI3
    return wxWinUIForwardAppearance(appearance);
#else

    DarkMode flags = DarkMode_Auto;
    switch ( appearance )
    {
        case Appearance::System:
            // Already set to this value.
            break;

        case Appearance::Light:
            flags = DarkMode_Never;
            break;

        case Appearance::Dark:
            flags = DarkMode_Always;
            break;
    }

    // Do (try to) change it.
    return MSWEnableDarkMode(flags) ? AppearanceResult::Ok
                                    : AppearanceResult::Failure;
#endif
}

// ----------------------------------------------------------------------------
// Default wxDarkModeSettings implementation
// ----------------------------------------------------------------------------

wxColour wxDarkModeSettings::GetColour(wxSystemColour index)
{
    // This code is currently only used under Windows 10 and 11, so if this is
    // false, we must be using Windows 11.
    static const bool isWindows10 = wxGetWinVersion() == wxWinVersion_10;

    // This is not great at all, but better than using light mode colours that
    // are not appropriate for the dark mode.
    //
    // There is also an undocumented GetImmersiveColorFromColorSetEx(), but it
    // doesn't seem to return any colours with the values that are actually
    // used in e.g. Explorer in the dark mode, such as 0x202020 background.
    switch ( index )
    {
        case wxSYS_COLOUR_BTNSHADOW:
            return *wxBLACK;

        case wxSYS_COLOUR_ACTIVECAPTION:
        case wxSYS_COLOUR_APPWORKSPACE:
        case wxSYS_COLOUR_LISTBOX:
        case wxSYS_COLOUR_WINDOW:
            return wxColour(isWindows10 ? 0x202020 : 0x191919);

        case wxSYS_COLOUR_INFOBK:
            return wxColour(isWindows10 ? 0x2b2b2b : 0x2e2e2e);

        case wxSYS_COLOUR_BTNTEXT:
        case wxSYS_COLOUR_CAPTIONTEXT:
        case wxSYS_COLOUR_HIGHLIGHTTEXT:
        case wxSYS_COLOUR_INFOTEXT:
        case wxSYS_COLOUR_LISTBOXHIGHLIGHTTEXT:
        case wxSYS_COLOUR_LISTBOXTEXT:
        case wxSYS_COLOUR_MENUTEXT:
        case wxSYS_COLOUR_WINDOWTEXT:
            return *wxWHITE;

        case wxSYS_COLOUR_HOTLIGHT:
            return wxColour(0xe48435);

        case wxSYS_COLOUR_SCROLLBAR:
            return wxColour(0x4d4d4d);

        case wxSYS_COLOUR_INACTIVECAPTION:
        case wxSYS_COLOUR_MENU:
            return wxColour(0x2b2b2b);

        case wxSYS_COLOUR_GRIDLINES:
        case wxSYS_COLOUR_BTNFACE:
            return wxColour(0x333333);

        case wxSYS_COLOUR_MENUBAR:
        case wxSYS_COLOUR_LISTBOXHIGHLIGHT:
            return wxColour(0x626262);

        case wxSYS_COLOUR_HIGHLIGHT:
            // Selected text background in File Open dialog
            return wxColour(isWindows10 ? 0xd77800 : 0xd47800);

        case wxSYS_COLOUR_3DLIGHT:
        case wxSYS_COLOUR_BTNHIGHLIGHT:
            return wxColour(0x303030);

        case wxSYS_COLOUR_INACTIVECAPTIONTEXT:
            return wxColour(0xaaaaaa);

        case wxSYS_COLOUR_3DDKSHADOW:
        case wxSYS_COLOUR_ACTIVEBORDER:
        case wxSYS_COLOUR_DESKTOP:
        case wxSYS_COLOUR_GRADIENTACTIVECAPTION:
        case wxSYS_COLOUR_GRADIENTINACTIVECAPTION:
        case wxSYS_COLOUR_GRAYTEXT:
        case wxSYS_COLOUR_INACTIVEBORDER:
        case wxSYS_COLOUR_MENUHILIGHT:
        case wxSYS_COLOUR_WINDOWFRAME:
            return wxColour();

        case wxSYS_COLOUR_MAX:
            break;
    }

    wxFAIL_MSG( "unreachable" );
    return wxColour();
}

wxColour wxDarkModeSettings::GetMenuColour(wxMenuColour which)
{
    switch ( which )
    {
        case wxMenuColour::StandardFg:
            return wxColour(0xffffff);

        case wxMenuColour::StandardBg:
            return GetColour(wxSYS_COLOUR_MENU);

        case wxMenuColour::DisabledFg:
            return wxColour(0x6d6d6d);

        case wxMenuColour::HotBg:
            return wxColour(0x414141);
    }

    wxFAIL_MSG( "unreachable" );
    return wxColour();
}

wxPen wxDarkModeSettings::GetBorderPen()
{
    // Use a darker pen than the default white one by default. There doesn't
    // seem to be any standard colour to use for it, Windows itself uses both
    // 0x666666 and 0x797979 for the borders in the "Colours" control panel
    // window, so it doesn't seem like anybody cares about consistency here.
    return *wxGREY_PEN;
}

// ----------------------------------------------------------------------------
// Supporting functions for the rest of wxMSW code
// ----------------------------------------------------------------------------

namespace wxMSWDarkMode
{

bool IsActive()
{
    return wxMSWImpl::ShouldUseDarkMode();
}

bool HasChanged()
{
    return gs_hasChanged;
}

#if defined(__WXWINUI__) && wxUSE_WINUI3

bool SyncWithWinUITheme(bool dark)
{
    // The mode is forced in both directions: the WinUI theme, and not the
    // system-wide setting, is what the windows on screen actually use, and an
    // application using an explicitly light theme under a dark system must not
    // be given dark colours (nor vice versa).
    const PreferredAppMode mode = dark ? AppMode_ForceDark : AppMode_ForceLight;
    if ( mode == gs_appMode && wxDarkModeModule::HasSettings() )
        return true;

    if ( !wxMSWImpl::InitDarkMode() )
        return false;

    wxMSWImpl::SetPreferredAppMode(mode);
    gs_appMode = mode;

    // The settings are used by GetColour() and friends as soon as the mode is
    // active, so they must exist before returning. Any settings previously
    // installed by the application are preserved.
    if ( !wxDarkModeModule::HasSettings() )
        wxDarkModeModule::SetSettings(new wxDarkModeSettings());

    return true;
}

#endif // __WXWINUI__ && wxUSE_WINUI3

void ConfigureTLW(HWND hwnd)
{
    BOOL useDarkMode = wxMSWImpl::ShouldUseDarkMode();

    // The value of DWMWA_USE_IMMERSIVE_DARK_MODE is 20 since Windows 10 v2004
    // ("20H1", build 19041). Before that it was 19.
    auto DWMWA_USE_IMMERSIVE_DARK_MODE = wxCheckOsVersion(10, 0, 19041) ? 20 : 19;

    HRESULT hr = wxDarkModeModule::GetDwmSetWindowAttribute()
                 (
                    hwnd,
                    DWMWA_USE_IMMERSIVE_DARK_MODE,
                    &useDarkMode,
                    sizeof(useDarkMode)
                 );
    if ( FAILED(hr) )
        wxLogApiError("DwmSetWindowAttribute(USE_IMMERSIVE_DARK_MODE)", hr);

    wxMSWImpl::AllowDarkModeForWindow(hwnd, true);

    // Purge cached theme data for existing menus so that menu colours are
    // updated. This is needed when explicitly switching from dark to light.
    wxMSWImpl::FlushMenuThemes();

    // When explicitly switching modes, Windows 10 fails to repaint the title
    // bar. Force it to repaint.
    if ( wxGetWinVersion() < wxWinVersion_11 )
    {
        bool isActive = ::GetActiveWindow() == hwnd;
        ::SendMessage(hwnd, WM_NCACTIVATE, !isActive, 0);
        ::SendMessage(hwnd, WM_NCACTIVATE, isActive, 0);
    }
}

void SetTheme(HWND hwnd, const wchar_t* themeName, const wchar_t* themeId)
{
    HRESULT hr = ::SetWindowTheme(hwnd, themeName, themeId);
    if ( FAILED(hr) )
    {
        wxLogApiError(wxString::Format("SetWindowTheme(%p, %s, %s)",
                                       hwnd, themeName, themeId), hr);
    }
}

void AllowForWindow(HWND hwnd, const wchar_t* themeName, const wchar_t* themeId)
{
    if ( wxMSWImpl::AllowDarkModeForWindow(hwnd, true) )
        wxLogTrace(TRACE_DARKMODE, "Allow dark mode for %p failed", hwnd);

    SetTheme(hwnd, themeName, themeId);

    // Some native controls need this message to switch themes, such as
    // buttons, tooltips and controls with scroll bars
    ::SendMessage(hwnd, WM_THEMECHANGED, 0, 0);
}

wxColour GetColour(wxSystemColour index)
{
    return wxDarkModeModule::GetSettings().GetColour(index);
}

wxPen GetBorderPen()
{
    return wxDarkModeModule::GetSettings().GetBorderPen();
}

HBRUSH GetBackgroundBrush()
{
    wxBrush* const brush =
        wxTheBrushList->FindOrCreateBrush(GetColour(wxSYS_COLOUR_WINDOW));

    return brush ? GetHbrushOf(*brush) : 0;
}

#if wxUSE_IMAGE

static void
InvertBitmapPixel(unsigned char& r, unsigned char& g, unsigned char& b,
                  unsigned char& WXUNUSED(a))
{
    wxImage::RGBValue rgb(r, g, b);
    wxImage::HSVValue hsv = wxImage::RGBtoHSV(rgb);

    // There is no really good way to convert normal colours to dark mode,
    // but try to do a bit better than just inverting the value because
    // this results in colours which are much too dark.
    hsv.value = sqrt(1.0 - hsv.value*hsv.value);

    rgb = wxImage::HSVtoRGB(hsv);

    r = rgb.red;
    g = rgb.green;
    b = rgb.blue;
}

#endif // wxUSE_IMAGE

wxBitmap InvertBitmap(const wxBitmap& bmp)
{
#if wxUSE_IMAGE
    return wxMSWImpl::PostPaintEachPixel(bmp, InvertBitmapPixel);
#else // !wxUSE_IMAGE
    return bmp;
#endif // wxUSE_IMAGE/!wxUSE_IMAGE
}

bool PaintIfNecessary(HWND hwnd, WXWNDPROC defWndProc)
{
#if wxUSE_IMAGE
    if ( !wxMSWImpl::ShouldUseDarkMode() )
        return false;

    wxMSWImpl::CustomPaint
    (
        hwnd,
        [defWndProc](HWND hwnd, WPARAM wParam)
        {
            if ( defWndProc )
                ::CallWindowProc(defWndProc, hwnd, WM_PAINT, wParam, 0);
            else
                ::DefWindowProc(hwnd, WM_PAINT, wParam, 0);
        },
        InvertBitmap
    );

    return true;
#else // !wxUSE_IMAGE
    wxUnusedVar(hwnd);
    wxUnusedVar(defWndProc);

    return false;
#endif
}

// ----------------------------------------------------------------------------
// Menu bar custom drawing
// ----------------------------------------------------------------------------

namespace wxMSWMenuImpl
{

using namespace ::wxMSWMenuImpl;

wxColour GetMenuColour(wxMenuColour which)
{
    return wxDarkModeModule::GetSettings().GetMenuColour(which);
}

HBRUSH GetMenuBrush(wxMenuColour which = wxMenuColour::StandardBg)
{
    wxBrush* const brush =
        wxTheBrushList->FindOrCreateBrush(GetMenuColour(which));

    return brush ? GetHbrushOf(*brush) : 0;
}

} // namespace wxMSWMenuImpl

bool
HandleMenuMessage(WXLRESULT* result,
                  wxWindow* w,
                  WXUINT nMsg,
                  WXWPARAM wParam,
                  WXLPARAM lParam)
{
    if ( !wxMSWImpl::ShouldUseDarkMode() )
        return false;

    using namespace wxMSWMenuImpl;

    switch ( nMsg )
    {
        case WM_MENUBAR_INITMENU:
            // Round corners are only supported in Windows 11.
            if ( wxGetWinVersion() < wxWinVersion_11 )
                break;

            // Menu theme is turned off in high contrast mode.
            if ( wxMSWImpl::IsHighContrast() )
                break;

            // Enable rounded corners for UAH menus
            if ( auto* const pUahMenu = (MenuBarDrawMenu*)lParam )
            {
                // This field is not documented but seems to contain flags and
                // these bits are set for the menu initialization.
                if ( pUahMenu->dwReserved & 0x4000001 )
                {
                    if ( HWND hWndMenu = ::WindowFromDC(pUahMenu->hdc) )
                        wxMSWImpl::EnableRoundCorners(hWndMenu);
                }
            }
            break;

        case WM_MENUBAR_DRAWMENU:
            // Erase the menu bar background using custom brush.
            if ( auto* const drawMenu = (MenuBarDrawMenu*)lParam )
            {
                HWND hwnd = GetHwndOf(w);

                WinStruct<MENUBARINFO> mbi;
                if ( !::GetMenuBarInfo(hwnd, OBJID_MENU, 0, &mbi) )
                {
                    wxLogLastError("GetMenuBarInfo");
                    break;
                }

                const RECT rcWindow = wxGetWindowRect(hwnd);

                // rcBar is expressed in screen coordinates.
                ::OffsetRect(&mbi.rcBar, -rcWindow.left, -rcWindow.top);

                ::FillRect(drawMenu->hdc, &mbi.rcBar, GetMenuBrush());
            }

            *result = 0;
            return true;

        case WM_NCPAINT:
        case WM_NCACTIVATE:
            // Drawing the menu bar background in WM_MENUBAR_DRAWMENU somehow
            // leaves a single pixel line unpainted (and increasing the size of
            // the rectangle doesn't help, i.e. drawing is clipped to an area
            // which is one pixel too small), so we have to draw over it here
            // to get rid of it.
            {
                *result = w->wxWindow::MSWWindowProc(nMsg, wParam, lParam);

                HWND hwnd = GetHwndOf(w);
                WindowHDC hdc(hwnd);

                // Create a RECT one pixel above the client area: note that we
                // have to use window (and not client) coordinates for this as
                // this is outside of the client area of the window.
                const RECT rcWindow = wxGetWindowRect(hwnd);
                RECT rc = wxGetClientRect(hwnd);

                // Convert client coordinates to window ones.
                wxMapWindowPoints(hwnd, HWND_DESKTOP, &rc);
                ::OffsetRect(&rc, -rcWindow.left, -rcWindow.top);

                rc.bottom = rc.top;
                rc.top--;

                ::FillRect(hdc, &rc, GetMenuBrush());
            }
            return true;

        case WM_MENUBAR_DRAWMENUITEM:
            if ( auto* const drawMenuItem = (MenuBarDrawMenuItem*)lParam )
            {
                const DRAWITEMSTRUCT& dis = drawMenuItem->dis;

                // Just a sanity check.
                if ( dis.CtlType != ODT_MENU )
                    break;

                wchar_t buf[256];
                WinStruct<MENUITEMINFO> mii;
                mii.fMask = MIIM_STRING;
                mii.dwTypeData = buf;
                mii.cch = WXSIZEOF(buf);

                // Note that we need to use the iPosition field of the
                // undocumented struct here because DRAWITEMSTRUCT::itemID is
                // not initialized in the struct passed to us here, so this is
                // the only way to identify the item we're dealing with.
                if ( !::GetMenuItemInfo((HMENU)dis.hwndItem,
                                        drawMenuItem->mbmi.iPosition,
                                        TRUE,
                                        &mii) )
                    break;

                const UINT itemState = dis.itemState;

                HBRUSH hbr = 0;
                int partState = 0;
                wxMenuColour colText = wxMenuColour::StandardFg;
                if ( itemState & ODS_INACTIVE )
                {
                    partState = MBI_DISABLED;
                    colText = wxMenuColour::DisabledFg;
                }
                else if ( (itemState & ODS_GRAYED) && (itemState & ODS_HOTLIGHT) )
                {
                    partState = MBI_DISABLEDHOT;
                }
                else if ( itemState & ODS_GRAYED )
                {
                    partState = MBI_DISABLED;
                    colText = wxMenuColour::DisabledFg;
                }
                else if ( itemState & (ODS_HOTLIGHT | ODS_SELECTED) )
                {
                    partState = MBI_HOT;

                    hbr = GetMenuBrush(wxMenuColour::HotBg);
                }
                else
                {
                    partState = MBI_NORMAL;
                }

                RECT* const rcItem = const_cast<RECT*>(&dis.rcItem);

                // Don't use DrawThemeBackground() here, as it doesn't use the
                // correct colours in the dark mode, at least not when using
                // the "Menu" theme.
                ::FillRect(dis.hDC, &dis.rcItem, hbr ? hbr : GetMenuBrush());

                // We have to specify the text colour explicitly as by default
                // black would be used, making the menu label unreadable on the
                // (almost) black background.
                WinStructWordSize<DTTOPTS> textOpts;
                textOpts.dwFlags = DTT_TEXTCOLOR;
                textOpts.crText = wxColourToRGB(GetMenuColour(colText));

                DWORD drawTextFlags = DT_CENTER | DT_SINGLELINE | DT_VCENTER;
                if ( itemState & ODS_NOACCEL)
                    drawTextFlags |= DT_HIDEPREFIX;

                wxUxThemeHandle menuTheme(w, L"Menu");
                ::DrawThemeTextEx(menuTheme, dis.hDC, MENU_BARITEM, partState,
                                  buf, mii.cch, drawTextFlags, rcItem,
                                  &textOpts);
            }
            return true;
    }

    return false;
}

void NotifySysColorChange()
{
    if ( IsActive() != gs_wasActiveOnStartup )
        gs_hasChanged = true;
}

// This subclass procedure draws check box controls.
static LRESULT CALLBACK CommonDialogCheckBoxProc(HWND hwnd, UINT uMsg,
    WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass,
    DWORD_PTR WXUNUSED(dwRefData))
{
    switch (uMsg)
    {
        case WM_PAINT:
        {
            PAINTSTRUCT ps;
            HDC hdc = ::BeginPaint(hwnd, &ps);
            RECT rcClient;
            ::GetClientRect(hwnd, &rcClient);

            // Clear background.
            AutoHBRUSH hBgBrush(wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOW).GetPixel());
            ::FillRect(hdc, &rcClient, hBgBrush);

            // Get foreground colour
            bool isEnabled = ::IsWindowEnabled(hwnd);
            auto fgIdx = isEnabled ? wxSYS_COLOUR_BTNTEXT : wxSYS_COLOUR_GRAYTEXT;
            auto fgCol = wxSystemSettings::GetColour(fgIdx).GetPixel();

            // Get the box size
            SIZE boxSize = { 13, 13 };
            HTHEME hTheme = ::OpenThemeData(hwnd, L"BUTTON");
            if ( hTheme )
            {
                ::GetThemePartSize(hTheme, hdc, BP_CHECKBOX, CBS_UNCHECKEDNORMAL,
                    nullptr, TS_TRUE, &boxSize);
                ::CloseThemeData(hTheme);
            }

            // Draw the check box.
            RECT rcBox = { };
            rcBox.top = (rcClient.bottom - boxSize.cy) / 2;
            rcBox.right = boxSize.cx;
            rcBox.bottom = rcBox.top + boxSize.cy;
            int flags = 0;
            if ( !isEnabled )
                flags = wxCONTROL_DISABLED;
            if ( ::SendMessage(hwnd, BM_GETCHECK, 0, 0) == BST_CHECKED )
                flags |= wxCONTROL_CHECKED;
            DrawCheckBox(hdc, rcBox, flags);

            // Set the font.
            HFONT hFont = (HFONT)::SendMessage(hwnd, WM_GETFONT, 0, 0);
            HFONT hOldFont = (HFONT)::SelectObject(hdc, hFont);

            // Draw the text.
            ::SetBkMode(hdc, TRANSPARENT);
            ::SetTextColor(hdc, fgCol);
            const auto text = L" " + wxGetWindowText(hwnd);
            RECT textRect = rcClient;
            textRect.left = boxSize.cx;
            ::DrawTextW(hdc, text.wc_str(), -1, &textRect, DT_SINGLELINE | DT_VCENTER);

            // Draw focus rectangle
            if ( ::GetFocus() == hwnd )
            {
                ::SetBkColor(hdc, 0);
                ::SetTextColor(hdc, 0xffffff);
                textRect.left++;
                ::DrawFocusRect(hdc, &textRect);
            }

            ::SelectObject(hdc, hOldFont);
            ::EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_NCDESTROY:
            ::RemoveWindowSubclass(hwnd, CommonDialogCheckBoxProc, uIdSubclass);
            break;
    }

    return ::DefSubclassProc(hwnd, uMsg, wParam, lParam);
}

// This subclass procedure draws ComboBox controls. It handles WM_DRAWITEM in
// both the dialog and the ComboBox. The WM_DRAWITEM for a ComboBox goes to
// the dialog, whereas the WM_DRAWITEM for the ComboLBox goes to the ComboBox.
static LRESULT CALLBACK CommonDialogComboBoxProc(HWND hwnd, UINT uMsg,
    WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass,
    DWORD_PTR WXUNUSED(dwRefData))
{
    switch ( uMsg )
    {
        // For a ComboBox (ODT_COMBOBOX), draw the selected item shown at the
        // top. For a ComboLBox (ODT_LISTBOX), draw an item in the list.
        case WM_DRAWITEM:
        {
            auto dis = (DRAWITEMSTRUCT*)lParam;
            // If this is an empty ComboLBox, do nothing.
            if ( dis->CtlType == ODT_LISTBOX && dis->itemID == (UINT)-1 )
                return true;

            // Determine background and text colours.
            wxSystemColour bg = wxSYS_COLOUR_WINDOW;
            wxSystemColour fg = wxSYS_COLOUR_WINDOWTEXT;
            bool isSelected = (dis->itemState & ODS_SELECTED) != 0;
            bool hasFocus = (dis->itemState & ODS_FOCUS) != 0;
            if ( dis->CtlType == ODT_COMBOBOX )
            {
                if ( isSelected && hasFocus )
                {
                    bg = wxSYS_COLOUR_HIGHLIGHT;
                    fg = wxSYS_COLOUR_HIGHLIGHTTEXT;
                }
            }
            else
            {
                if ( isSelected )
                    bg = wxSYS_COLOUR_LISTBOXHIGHLIGHT;
                else
                    bg = wxSYS_COLOUR_LISTBOX;
                fg = wxSYS_COLOUR_LISTBOXTEXT;
            }

            // Paint background
            AutoHBRUSH hBrush(wxSystemSettings::GetColour(bg).GetPixel());
            HDC hdc = dis->hDC;
            ::FillRect(hdc, &dis->rcItem, hBrush);

            // Draw text, if any.
            if ( dis->itemID != (UINT)-1 )
            {
                wchar_t itemText[256] = { 0 };
                HWND tHwnd = dis->CtlType == ODT_COMBOBOX ? dis->hwndItem : hwnd;
                ::SendMessageW(tHwnd, CB_GETLBTEXT, dis->itemID, (LPARAM)itemText);
                ::SetBkMode(hdc, TRANSPARENT);
                ::SetTextColor(hdc, wxSystemSettings::GetColour(fg).GetPixel());
                ::DrawTextW(hdc, itemText, -1, &dis->rcItem,
                    DT_NOPREFIX | DT_SINGLELINE | DT_VCENTER);
            }
            return true;
        }

    case WM_NCDESTROY:
        ::RemoveWindowSubclass(hwnd, CommonDialogComboBoxProc, uIdSubclass);
        break;
    }

    return ::DefSubclassProc(hwnd, uMsg, wParam, lParam);
}

// Enable dark mode for a common dialog child control.
static BOOL CALLBACK CommonDialogChild(HWND hwnd, LPARAM lParam)
{
    // Get control info.
    const auto className = wxGetWindowClass(hwnd);
    auto style = ::GetWindowLongPtrW(hwnd, GWL_STYLE);

    if ( className == "ComboBox" )
    {
        // If the control is owner-draw, subclass it to draw the ComboLBox.
        if ( style & CBS_OWNERDRAWFIXED )
            ::SetWindowSubclass(hwnd, CommonDialogComboBoxProc, 1, 0);

        // Handle the inner ComboLBox.
        WinStruct<COMBOBOXINFO> info;
        ::GetComboBoxInfo(hwnd, &info);
        CommonDialogChild(info.hwndList, lParam);
    }

    // If available, apply DarkMode_DarkTheme. It makes most controls look good.
    if ( HasDarkTheme() )
    {
        AllowForWindow(hwnd, L"DarkMode_DarkTheme");
        return true;
    }

    // Special handling for controls needed for older Windows versions.

    if ( className == "ComboBox" )
        AllowForWindow(hwnd, L"CFD");
    else
        AllowForWindow(hwnd);

    if ( className == "Button" )
    {
        // For the button types below, the text should be white but is black.
        // Disable theme rendering and instead rely on the colors set by
        // handling WM_CTLCOLORSTATIC.
        auto bs = style & BS_TYPEMASK;
        if ( bs == BS_AUTORADIOBUTTON || bs == BS_GROUPBOX || bs == BS_RADIOBUTTON )
        {
            ::SetWindowTheme(hwnd, L"", L"");
        }

        // Custom draw check boxes.
        if ( bs == BS_AUTOCHECKBOX )
            ::SetWindowSubclass(hwnd, CommonDialogCheckBoxProc, 1, 0);
    }
    else if ( className == "Edit" )
    {
        // The border looks bad. Change it to a simple border.
        auto exStyle = ::GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
        exStyle &= ~WS_EX_CLIENTEDGE;
        ::SetWindowLongPtrW(hwnd, GWL_EXSTYLE, exStyle);
        style |= WS_BORDER;
        ::SetWindowLongPtrW(hwnd, GWL_STYLE, style);
        ::SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    }
    return true;
}

UINT_PTR CALLBACK CommonDialogHookProc(HWND hwnd, UINT uiMsg, WPARAM wParam,
    LPARAM WXUNUSED(lParam))
{
    if ( !IsActive() )
        return 0;

    switch ( uiMsg )
    {
        case WM_INITDIALOG:
            // Enable dark for dialog window.
            wxMSWDarkMode::ConfigureTLW(hwnd);
            // Enable dark mode for children.
            ::EnumChildWindows(hwnd, CommonDialogChild, 0);
            // Subclass the dialog.
            ::SetWindowSubclass(hwnd, CommonDialogComboBoxProc, 1, 0);
            break;

        case WM_CTLCOLORBTN:
        case WM_CTLCOLORDLG:
            return (INT_PTR)GetBackgroundBrush();

        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORLISTBOX:
        case WM_CTLCOLORSTATIC:
            ::SetBkColor((HDC)wParam,
                wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOW).GetPixel());
            ::SetTextColor((HDC)wParam,
                wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOWTEXT).GetPixel());
            return (INT_PTR)GetBackgroundBrush();
    }

    return 0;
}

bool HasDarkTheme()
{
    return wxCheckOsVersion(10, 0, 26200);
}

void DrawGauge(wxDC& dc, const wxRect& rect, int value, int max, int flags)
{
    // We hardcode the colours in this function currently, just as in the rest
    // of the file which is not ideal.
    const wxColour bkColour(0x131313);
    const wxPen borderPen = wxMSWDarkMode::GetBorderPen();
    const wxDCPenChanger penChanger(dc, borderPen);
    const wxDCBrushChanger
        brushChanger(dc, *wxTheBrushList->FindOrCreateBrush(bkColour));
    wxRect paintRect(rect);

    dc.DrawRectangle(paintRect);
    paintRect.Inflate(-borderPen.GetWidth());

    max = wxMax(0, max);
    value = wxMax(0, wxMin(value, max));

    if ( value > 0 )
    {
        const bool isVertical = (flags & wxCONTROL_SPECIAL) == wxCONTROL_SPECIAL;
        const int barFilled = wxMulDivInt32
            (
             isVertical ? paintRect.GetHeight()
                        : paintRect.GetWidth(),
             value,
             max
            );

        const wxColour barColour(0x5fcb6c);
        dc.SetPen(*wxThePenList->FindOrCreatePen(barColour));
        dc.SetBrush(*wxTheBrushList->FindOrCreateBrush(barColour));

        if ( isVertical )
        {
           dc.DrawRectangle(paintRect.x, paintRect.GetBottom() - barFilled + 1,
                            paintRect.GetWidth(), barFilled);
        }
        else
        {
           dc.DrawRectangle(paintRect.x, paintRect.y,
                            barFilled, paintRect.GetHeight());
        }
    }
}

namespace
{

// Figure colours for check boxes and radio buttons from control flags. The
// RGB colour values match the appearance of the first version of Windows to
// support these controls in dark mode, Windows 11 22H2.
void CheckboxRadioColour(int flags, COLORREF& fill, COLORREF& edge)
{
    fill = 0x242424;
    edge = 0x4a4a4a;
    if ( flags & (wxCONTROL_CHECKED | wxCONTROL_UNDETERMINED) )
    {
        if ( flags & wxCONTROL_DISABLED )
            fill = edge;
        else if ( flags & wxCONTROL_CURRENT )
            fill = edge = 0xe9bd5b;
        else
            fill = edge = 0xffcd60;
    }
    else if ( flags & wxCONTROL_DISABLED )
    {
        fill = 0x282828;
    }
    else
    {
        edge = 0xaaaaaa;
        if ( flags & wxCONTROL_CURRENT )
            fill = 0x313131;
    }
}

} // anonymous namespace

void DrawCheckBox(HDC hdc, const RECT& rect, int flags)
{
    LOGFONT lf;
    if ( !wxGetIconFont(lf) )
    {
        unsigned state = DFCS_BUTTONCHECK;
        if ( flags & wxCONTROL_CHECKED )
            state |= DFCS_CHECKED;
        if ( flags & wxCONTROL_DISABLED )
            state |= DFCS_INACTIVE;
        RECT rectCopy = rect;
        ::DrawFrameControl(hdc, &rectCopy, DFC_BUTTON, state);
        return;
    }

    COLORREF fill;
    COLORREF edge;
    CheckboxRadioColour(flags, fill, edge);

    // Draw the box, a rounded rectangle.
    AutoHBRUSH hBrush(fill);
    AutoHPEN hPen(edge);
    SelectInHDC selBrush(hdc, hBrush);
    SelectInHDC selPen(hdc, hPen);
    auto rectSize = rect.bottom - rect.top;
    // Corner radius is 4 at 100% display scale.
    auto r = ::MulDiv(rectSize, 4, 13);
    ::RoundRect(hdc, rect.left, rect.top, rect.right, rect.bottom, r, r);

    // Draw a glyph in the box, if requested.
    if ( flags & (wxCONTROL_CHECKED | wxCONTROL_UNDETERMINED) )
    {
        // Set font height to a proportion of the rectangle to match the
        // native control.
        lf.lfHeight = -::MulDiv(rectSize, 8, 10);  // 80%
        AutoHFONT hFont(lf);
        SelectInHDC selFont(hdc, hFont);

        // Figure the glyph character and colour.
        wchar_t glyph = (flags & wxCONTROL_CHECKED) ?
            L'\uE73E' :  // CheckMark
            L'\uE9AE';   // DashKey
        COLORREF colour = (flags & wxCONTROL_DISABLED) ? 0x9e9e9e : 0;

        // Draw the glyph character.
        wxMSWImpl::wxBkModeChanger bkMode(hdc, wxBRUSHSTYLE_TRANSPARENT);
        wxMSWImpl::wxTextColoursChanger textCol(hdc, colour, CLR_INVALID);
        ::DrawTextW(hdc, &glyph, 1, const_cast<RECT*>(&rect),
            DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
}

void DrawRadioButton(HDC hdc, const RECT& rect, int flags)
{
    LOGFONT lf;
    if ( !wxGetIconFont(lf) )
    {
        unsigned state = DFCS_BUTTONRADIO;
        if ( flags & wxCONTROL_CHECKED )
            state |= DFCS_CHECKED;
        if ( flags & wxCONTROL_DISABLED )
            state |= DFCS_INACTIVE;
        RECT rectCopy = rect;
        ::DrawFrameControl(hdc, &rectCopy, DFC_BUTTON, state);
        return;
    }

    COLORREF fill;
    COLORREF edge;
    CheckboxRadioColour(flags & ~wxCONTROL_UNDETERMINED, fill, edge);

    // Draw glyphs using icon font.
    // Font height is rectangle height, negated.
    lf.lfHeight = rect.top - rect.bottom;
    AutoHFONT hFont(lf);
    SelectInHDC selFont(hdc, hFont);

    // Draw a filled circle glyph, then either a bullet or ring glyph.
    wxMSWImpl::wxBkModeChanger bkMode(hdc, wxBRUSHSTYLE_TRANSPARENT);

    // This sets the text colour to the fill colour used first, but we change
    // it again below: this object only serves to restore the original colour.
    wxMSWImpl::wxTextColoursChanger textCol(hdc, fill, CLR_INVALID);

    // Draw FullCircleMask.
    const UINT center = DT_CENTER | DT_VCENTER | DT_SINGLELINE;
    ::DrawTextW(hdc, L"\uE91F", 1, const_cast<RECT*>(&rect), center);
    if ( flags & wxCONTROL_CHECKED )
    {
        // Draw RadioBullet.
        ::SetTextColor(hdc, 0);
        ::DrawTextW(hdc, L"\uE915", 1, const_cast<RECT*>(&rect), center);
    }
    else
    {
        // Draw CircleRing.
        ::SetTextColor(hdc, edge);
        ::DrawTextW(hdc, L"\uEA3A", 1, const_cast<RECT*>(&rect), center);
    }
}

// Call a default window procedure. This is similar to
// wxWindowMSW::MSWDefWindowProc().
static LRESULT MSWDefWindowProc(WXWNDPROC wndProc, HWND hwnd, UINT nMsg,
    WPARAM wParam, LPARAM lParam)
{
    if ( wndProc )
        return ::CallWindowProc(wndProc, hwnd, nMsg, wParam, lParam);
    else
        return ::DefWindowProc(hwnd, nMsg, wParam, lParam);
}

void DrawSpinButton(HWND hwnd, WXWNDPROC wndProc)
{
    // Paint into a memory DC.
    PAINTSTRUCT ps;
    HDC hdc = ::BeginPaint(hwnd, &ps);
    const RECT rc = wxGetClientRect(hwnd);
    HDC hdcMem = nullptr;
    HPAINTBUFFER hbp = ::BeginBufferedPaint(hdc, &rc, BPBF_TOPDOWNDIB,
        nullptr, &hdcMem);
    if ( hbp )
    {
        // Prior to Windows 11 22H2 (build 22621), the updown control draws
        // light mode so we invert the colours to make it dark.
        bool shouldInvert = !wxCheckOsVersion(10, 0, 22621);

        if ( shouldInvert )
        {
            // The background is black. Make it white so that after we invert,
            // the area not painted by the the control is once again black.
            AutoHBRUSH bBrush(0xffffff);
            ::FillRect(hdcMem, &rc, bBrush);
        }

        // Paint into memory DC.
        MSWDefWindowProc(wndProc, hwnd, WM_PRINTCLIENT, (WPARAM)hdcMem, PRF_CLIENT);

#if wxUSE_IMAGE
        // Invert the pixels, if needed.
        RGBQUAD* data = nullptr;
        int cxRow = 0;
        if ( shouldInvert && SUCCEEDED(::GetBufferedPaintBits(hbp, &data, &cxRow)) )
        {
            auto* end = data + cxRow * (rc.bottom - rc.top);
            while ( data < end )
            {
                // This uses a slightly different formula than the one in
                // InvertBitmapPixel() because the one there results in the
                // lines being too bright.
                auto rgb = wxImage::RGBValue(data->rgbRed, data->rgbGreen,
                    data->rgbBlue);
                auto hsv = wxImage::RGBtoHSV(rgb);
                hsv.value = 1.0 - hsv.value;
                rgb = wxImage::HSVtoRGB(hsv);
                data->rgbRed = rgb.red;
                data->rgbGreen = rgb.green;
                data->rgbBlue = rgb.blue;
                data++;
            }
        }
#endif

        // When using a buddy control, the spin button tries to mimic being a
        // part of it by adding an extra border, not used for standalone
        // controls. This doesn't work very well even in light mode in modern
        // Windows (it was apparently done for the classic 3D appearance and
        // never updated since then), but looks completely horrible in dark
        // mode, so we must get rid of this border by overdrawing it.
        if ( ::SendMessage(hwnd, UDM_GETBUDDY, 0, 0) )
        {
            auto col = wxMSWDarkMode::GetBorderPen().GetColour();
            AutoHPEN hPen(col.GetPixel());
            SelectInHDC selPen(hdcMem, hPen);
            ::MoveToEx(hdcMem, rc.left, rc.top, nullptr);
            ::LineTo(hdcMem, rc.right - 1, rc.top);
            ::LineTo(hdcMem, rc.right - 1, rc.bottom - 1);
            ::LineTo(hdcMem, rc.left - 1, rc.bottom - 1);
        }

        ::EndBufferedPaint(hbp, true);
    }
    else
        MSWDefWindowProc(wndProc, hwnd, WM_PRINTCLIENT, (WPARAM)hdc, PRF_CLIENT);

    ::EndPaint(hwnd, &ps);
}

#if wxUSE_CALENDARCTRL
void CalendarSetColour(HWND hwnd)
{
    auto bg = wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOW).GetPixel();
    ::SendMessage(hwnd, MCM_SETCOLOR, MCSC_BACKGROUND, bg);
    ::SendMessage(hwnd, MCM_SETCOLOR, MCSC_MONTHBK, bg);
    auto fg = wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOWTEXT).GetPixel();
    ::SendMessage(hwnd, MCM_SETCOLOR, MCSC_TEXT, fg);
    ::SendMessage(hwnd, MCM_SETCOLOR, MCSC_TITLETEXT, fg);
    auto grayText = wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT).GetPixel();
    ::SendMessage(hwnd, MCM_SETCOLOR, MCSC_TRAILINGTEXT, grayText);
    // MCSC_TITLEBK specifies both a background and text colour: the text for
    // the days of the week, the text for the week numbers, the background of
    // the header and the background of the selected cell. We redraw those
    // background areas ourselves.
    ::SendMessage(hwnd, MCM_SETCOLOR, MCSC_TITLEBK, fg);
}

void
CalendarMouseEvent(HWND hwnd, WXUINT msg, LPARAM lParam, wxDateTime& mousePos)
{
    bool inBody = false;
    if ( msg == WM_MOUSEMOVE )
    {
        WinStruct<MCHITTESTINFO> ht;
        ht.pt.x = GET_X_LPARAM(lParam);
        ht.pt.y = GET_Y_LPARAM(lParam);
        ::SendMessage(hwnd, MCM_HITTEST, 0, (LPARAM)&ht);
        if ( ht.uHit == MCHT_CALENDARDATE )
        {
            // The mouse is over the body. If it changed cells, repaint.
            wxDateTime date(ht.st);
            if ( mousePos != date )
                ::InvalidateRect(hwnd, nullptr, false);
            mousePos = date;
            inBody = true;
        }
    }
    if ( !inBody )
    {
        // The mouse is outside the body. If previously inside, repaint.
        if ( mousePos.IsValid() )
            ::InvalidateRect(hwnd, nullptr, false);
        mousePos = wxInvalidDateTime;
    }
}

void CalendarPaint(HWND hwnd, WXWNDPROC wndProc,
                   wxDateTime mousePos, unsigned dayState)
{
    // Paint into a memory DC.
    PAINTSTRUCT ps;
    HDC hdc = ::BeginPaint(hwnd, &ps);
    const RECT rcClient = wxGetClientRect(hwnd);
    HDC hdcMem = nullptr;
    HPAINTBUFFER hbp = ::BeginBufferedPaint(hdc, &rcClient,
        BPBF_COMPATIBLEBITMAP, nullptr, &hdcMem);
    if ( !hbp )
    {
        MSWDefWindowProc(wndProc, hwnd, WM_PRINTCLIENT, (WPARAM)hdc, PRF_CLIENT);
        ::EndPaint(hwnd, &ps);
        return;
    }

    // Draw the control into the memory DC.
    MSWDefWindowProc(wndProc, hwnd, WM_PRINTCLIENT, (WPARAM)hdcMem, PRF_CLIENT);

    // Set up normal and bold fonts.
    HFONT hFont = (HFONT)::SendMessage(hwnd, WM_GETFONT, 0, 0);
    if ( !hFont )
        hFont = (HFONT)::GetStockObject(DEFAULT_GUI_FONT);
    LOGFONT lf;
    ::GetObject(hFont, sizeof(lf), &lf);
    lf.lfWeight = FW_BOLD;
    AutoHFONT hFontBold(lf);

    // Initialize MCGRIDINFO with text buffer.
    WinStruct<MCGRIDINFO> info;
    wchar_t text[128] = { };
    info.pszName = text;
    info.cchName = WXSIZEOF(text);
    wchar_t textPrevious[WXSIZEOF(text)] = { };

    // Loop over each calendar.
    int nCal = ::SendMessage(hwnd, MCM_GETCALENDARCOUNT, 0, 0);
    for ( info.iCalendar = 0; info.iCalendar < nCal; info.iCalendar++ )
    {
        // Erase the header to dark background instead of the MCSC_TITLEBK
        // colour, which is white.
        info.dwPart = MCGIP_CALENDARHEADER;
        info.dwFlags = MCGIF_NAME | MCGIF_RECT;
        ::SendMessage(hwnd, MCM_GETCALENDARGRIDINFO, 0, (LPARAM)&info);
        COLORREF bg = ::SendMessage(hwnd, MCM_GETCOLOR, MCSC_BACKGROUND, 0);
        AutoHBRUSH hBrush(bg);
        ::FillRect(hdcMem, &info.rc, hBrush);

        // If the heading text does not change, this calendar is past the end
        // of the date range.
        if ( wcscmp(textPrevious, text) == 0 )
            continue;
        wcscpy(textPrevious, text);

        // Redraw header text.
        ::SetBkMode(hdcMem, TRANSPARENT);
        COLORREF fg = ::SendMessage(hwnd, MCM_GETCOLOR, MCSC_TITLETEXT, 0);
        ::SetTextColor(hdcMem, fg);
        {
            SelectInHDC selectFont(hdcMem, hFont);
            ::DrawText(hdcMem, text, -1, &info.rc,
                DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }

        // The rest of this loop redraws the selected cell and the hot cell.

        // Iterate over all the cells.
        info.dwPart = MCGIP_CALENDARCELL;
        info.dwFlags = MCGIF_DATE | MCGIF_NAME | MCGIF_RECT;
        auto dpi = wxGetWindowDPI(hwnd).y;
        auto theme = wxUxThemeHandle::NewAtDPI(nullptr,
            L"DarkMode_ItemsView::ListView", dpi);
        bool isMonthView = ::SendMessage(hwnd, MCM_GETCURRENTVIEW, 0, 0) == MCMV_MONTH;
        int nCol = isMonthView ? 7 : 4;
        int nRow = isMonthView ? 6 : 3;
        for ( info.iRow = 0; info.iRow < nRow; info.iRow++ )
        {
            for ( info.iCol = 0; info.iCol < nCol; info.iCol++ )
            {
                // Get cell info.
                text[0] = L'\0';
                ::SendMessage(hwnd, MCM_GETCALENDARGRIDINFO, 0, (LPARAM)&info);

                // If the cell is empty, skip it. It is outside the date range.
                if ( text[0] == L'\0' )
                    continue;

                int state = 0;
                wxDateTime date(info.stStart);
                if ( mousePos == date )
                    state = LISS_HOT;
                if ( info.bSelected )
                    state = LISS_SELECTED;

                // If the cell is either hot or selected, redraw the
                // background and text.
                if ( state )
                {
                    // Draw background and focus rectangle.
                    theme.DrawBackground(hdcMem, info.rc, LVP_LISTITEM, state);

                    // Draw cell text.
                    RECT rcText = info.rc;
                    if ( isMonthView )
                    {
                        // Set font normal or bold depending on day state.
                        bool isBold = false;
                        if ( nCal == 1 )
                        {
                            auto bit = 1 << (info.stStart.wDay - 1);
                            isBold = (dayState & bit) != 0;
                        }
                        SelectInHDC selectFont(hdcMem, isBold ? hFontBold : hFont);

                        // Position the text within the cell like the native
                        // control.
                        ::InflateRect(&rcText, -1, -1);
                        rcText.right -= ::MulDiv(6, dpi, 96);
                        ::DrawText(hdcMem, text, -1, &rcText,
                            DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
                    }
                    else
                    {
                        SelectInHDC selectFont(hdcMem, hFont);
                        ::DrawText(hdcMem, text, -1, &rcText,
                            DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                    }
                }
            }
        }
    }

    // Draw previous and next buttons using font glyphs.
    wchar_t prev = L'\u25C0';  // BLACK LEFT-POINTING TRIANGLE
    wchar_t next = L'\u25B6';  // BLACK RIGHT-POINTING TRIANGLE
    if ( ::GetWindowLongPtr(hwnd, GWL_EXSTYLE) & WS_EX_LAYOUTRTL )
        std::swap(prev, next);

    {
        SelectInHDC selectFont(hdcMem, hFont);

        // Draw the previous button.
        info.dwFlags = MCGIF_RECT;
        info.dwPart = MCGIP_PREV;
        ::SendMessage(hwnd, MCM_GETCALENDARGRIDINFO, 0, (LPARAM)&info);
        // Draw a left-pointing triangle.
        ::DrawText(hdcMem, &prev, 1, &info.rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        // Draw the next button.
        info.dwPart = MCGIP_NEXT;
        ::SendMessage(hwnd, MCM_GETCALENDARGRIDINFO, 0, (LPARAM)&info);
        // Draw a right-pointing triangle.
        ::DrawText(hdcMem, &next, 1, &info.rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    ::EndBufferedPaint(hbp, true);
    ::EndPaint(hwnd, &ps);
}
#endif // wxUSE_CALENDARCTRL

void DrawCollapseButton(HWND hwnd, HDC hdc, const RECT& rect, int flags)
{
    LOGFONT lf;
    if ( !wxGetIconFont(lf) )
    {
        const int dpi = wxGetWindowDPI(hwnd).y;
        auto theme = wxUxThemeHandle::NewAtDPI(hwnd, L"TASKDIALOG", dpi);
        // Handle only the basic state since this error is unlikely.
        int state = flags & wxCONTROL_EXPANDED ? TDLGEBS_EXPANDEDNORMAL
                                               : TDLGEBS_NORMAL;
        theme.DrawBackground(hdc, rect, TDLG_EXPANDOBUTTON, state);
        return;
    }

    // These colours are chosen to correspond to the appearance of this button
    // in Windows 10 dark mode. This button appears differently in Windows 11.
    COLORREF normal = 0xa0a0a0;
    COLORREF edge = (flags & wxCONTROL_CURRENT) ? 0xffffff : normal;
    COLORREF fill = (flags & wxCONTROL_PRESSED) ? 0x404040 : 0x101010;

    wxMSWImpl::wxBkModeChanger bkMode(hdc, wxBRUSHSTYLE_TRANSPARENT);

    // This sets the text colour to the fill colour used first, but we change
    // it again below: this object only serves to restore the original colour.
    wxMSWImpl::wxTextColoursChanger textCol(hdc, fill, CLR_INVALID);

    const UINT center = DT_CENTER | DT_VCENTER | DT_SINGLELINE;

    // Draw filled circle and perimeter ring.
    auto w = rect.right - rect.left;
    auto h = rect.bottom - rect.top;
    lf.lfHeight = -std::min(w, h);
    {
        AutoHFONT hFont(lf);
        SelectInHDC selFont(hdc, hFont);

        // Draw 'FullCircleMask' using the fill colour set above.
        ::DrawText(hdc, L"\uE91F", 1, const_cast<RECT*>(&rect), center);

        // Draw 'CircleRing'
        ::SetTextColor(hdc, edge);
        ::DrawText(hdc, L"\uEA3A", 1, const_cast<RECT*>(&rect), center);
    }

    // Draw chevron, smaller.
    lf.lfHeight /= 2;
    {
        AutoHFONT hFont(lf);
        SelectInHDC selFont(hdc, hFont);

        // Draw 'ChevronUpSmall' or 'ChevronDownSmall'
        ::SetTextColor(hdc, normal);
        wchar_t c = flags & wxCONTROL_EXPANDED ? L'\uE96D' : L'\uE96E';
        ::DrawText(hdc, &c, 1, const_cast<RECT*>(&rect), center);
    }
}

} // namespace wxMSWDarkMode

// Return true if the window should have a gripper in the scroll bar corner.
static bool HasGripper(HWND hwnd)
{
    // Check whether the top level parent has a sizing border or is maximized.
    HWND topHwnd = ::GetAncestor(hwnd, GA_ROOT);
    auto style = ::GetWindowLong(topHwnd, GWL_STYLE);
    if ( (style & WS_THICKFRAME) == 0 || ::IsZoomed(topHwnd) )
        return false;

    // If this is a top level window, there is a gripper.
    if ( hwnd == topHwnd )
        return true;

    // Check whether the scroll bar corner aligns with the top level window
    // client area.
    RECT winRect;
    ::GetWindowRect(hwnd, &winRect);
    RECT topRect;
    ::GetClientRect(topHwnd, &topRect);
    wxMapWindowPoints(topHwnd, HWND_DESKTOP, &topRect);
    if ( winRect.bottom == topRect.bottom )
    {
        if ( ::GetWindowLong(hwnd, GWL_EXSTYLE) & WS_EX_LAYOUTRTL )
            return winRect.left == topRect.left;
        else
            return winRect.right == topRect.right;
    }
    return false;
}

void wxMSWImpl::PaintScrollBarCorner(wxWindow* w)
{
    HWND hwnd = GetHwndOf(w);
    WinStruct<SCROLLBARINFO> sbiV, sbiH;

    if ( !::GetScrollBarInfo(hwnd, OBJID_VSCROLL, &sbiV) ||
         !::GetScrollBarInfo(hwnd, OBJID_HSCROLL, &sbiH) ||
            (sbiV.rgstate[0] & STATE_SYSTEM_INVISIBLE) ||
            (sbiH.rgstate[0] & STATE_SYSTEM_INVISIBLE))
    {
        return;
    }

    const RECT windowRect = wxGetWindowRect(hwnd);

    RECT rectToPaint;

    auto exStyle = ::GetWindowLong(hwnd, GWL_EXSTYLE);
    if ( exStyle & WS_EX_LAYOUTRTL )
        rectToPaint.left = windowRect.right - sbiV.rcScrollBar.right;
    else
        rectToPaint.left = sbiV.rcScrollBar.left - windowRect.left;
    rectToPaint.top = sbiH.rcScrollBar.top - windowRect.top;
    rectToPaint.right = rectToPaint.left + wxGetSystemMetrics(SM_CXVSCROLL, w);
    rectToPaint.bottom = rectToPaint.top + wxGetSystemMetrics(SM_CYHSCROLL, w);

    // Draw the background because the default colour is too light. In light
    // mode, the scroll bar corner colour matches the adjacent scroll bars.
    // Get the colour by sampling the corner of the arrow button above.
    WindowHDC hdcWin(hwnd);
    auto bg = ::GetPixel(hdcWin, rectToPaint.left, rectToPaint.top - 1);
    AutoHBRUSH hBrush(bg);
    ::FillRect(hdcWin, &rectToPaint, hBrush);

    if ( HasGripper(hwnd) )
    {
        // Redraw the gripper we erased above.
        wxUxThemeHandle theme(w, L"SCROLLBAR");
        // Choose the left or right gripper according to the RTL mode.
        // wxTextCtrl does not use WS_EX_LAYOUTRTL, so also check for another
        // style that it uses.
        auto state = (exStyle & (WS_EX_LAYOUTRTL | WS_EX_LEFTSCROLLBAR)) ?
            SZB_LEFTALIGN : SZB_RIGHTALIGN;
        theme.DrawBackground(hdcWin, rectToPaint, SBP_SIZEBOX, state);
    }
}

namespace
{

// Return the full text of the given list view item.
wxString GetListViewItemText(HWND hwnd, WPARAM item)
{
    // There is no way to query the text length in advance, so retry with a
    // bigger buffer if the text may have been truncated.
    for ( int len = 256; ; len *= 2 )
    {
        wxWCharBuffer buf(len);

        LVITEMW lvi{};
        lvi.pszText = buf.data();
        lvi.cchTextMax = len;

        const int copied = static_cast<int>(
            ::SendMessage(hwnd, LVM_GETITEMTEXTW, item, (LPARAM)&lvi)
        );
        if ( copied < len - 1 )
            return wxString(lvi.pszText, copied);
    }
}

// Subclass procedure for the auto-completion drop-down main window. This
// draws the list view control items, needed because this list view control
// is unresponsive to AllowForWindow(), LVM_SETTEXTBKCOLOR and
// LVM_SETTEXTCOLOR.
LRESULT CALLBACK AutoCompleteMainProc(HWND hwnd, UINT uMsg, WPARAM wParam,
    LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR WXUNUSED(dwRefData))
{
    if ( uMsg == WM_NOTIFY && wxMSWDarkMode::IsActive() )
    {
        LPNMHDR nmhdr = (NMHDR*)lParam;
        if ( nmhdr->code == NM_CUSTOMDRAW )
        {
            NMLVCUSTOMDRAW* lvcd = (NMLVCUSTOMDRAW*)lParam;
            if ( lvcd->nmcd.dwDrawStage == CDDS_PREPAINT )
            {
                return CDRF_NOTIFYITEMDRAW;
            }
            else if ( lvcd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT )
            {
                // Figure background and text colours.
                bool isSel = ListView_GetItemState(nmhdr->hwndFrom,
                    lvcd->nmcd.dwItemSpec, LVIS_SELECTED) != 0;
                auto bg = isSel ? wxSYS_COLOUR_HIGHLIGHT : wxSYS_COLOUR_WINDOW;
                auto fg = isSel ? wxSYS_COLOUR_HIGHLIGHTTEXT :
                    wxSYS_COLOUR_WINDOWTEXT;

                // Erase background and call DrawText() because setting the
                // NMLVCUSTOMDRAW clrText/clrTextBk members has no effect.
                AutoHBRUSH hBrush(wxSystemSettings::GetColour(bg).GetPixel());
                ::FillRect(lvcd->nmcd.hdc, &lvcd->nmcd.rc, hBrush);
                const wxString itemText =
                    GetListViewItemText(nmhdr->hwndFrom, lvcd->nmcd.dwItemSpec);
                ::SetTextColor(lvcd->nmcd.hdc,
                    wxSystemSettings::GetColour(fg).GetPixel());
                ::SetBkMode(lvcd->nmcd.hdc, TRANSPARENT);
                ::DrawTextW(lvcd->nmcd.hdc, itemText.wc_str(),
                    static_cast<int>(itemText.length()), &lvcd->nmcd.rc,
                    DT_NOPREFIX | DT_SINGLELINE | DT_VCENTER);

                return CDRF_SKIPDEFAULT;
            }
        }
    }
    else if ( uMsg == WM_NCDESTROY )
    {
        ::RemoveWindowSubclass(hwnd, AutoCompleteMainProc, uIdSubclass);
    }

    return ::DefSubclassProc(hwnd, uMsg, wParam, lParam);
}

// Subclass procedure to paint the auto-completion gripper, needed because
// this control does not respond to AllowForWindow().
LRESULT CALLBACK AutoCompleteGripProc(HWND hwnd, UINT uMsg, WPARAM wParam,
    LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR WXUNUSED(dwRefData))
{
    if ( uMsg == WM_PAINT && wxMSWDarkMode::IsActive() )
    {
        PAINTSTRUCT ps;
        HDC hdc = ::BeginPaint(hwnd, &ps);
        RECT rc;
        ::GetClientRect(hwnd, &rc);

        // Erase background.
        auto bg = wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOW).GetPixel();
        AutoHBRUSH hBrush(bg);
        ::FillRect(hdc, &rc, hBrush);

        // Draw the gripper.
        auto dpi = wxGetWindowDPI(hwnd).y;
        auto theme = wxUxThemeHandle::NewAtDPI(hwnd, L"SCROLLBAR", dpi);
        if ( theme )
        {
            auto exStyle = ::GetWindowLong(hwnd, GWL_EXSTYLE);
            auto state = (exStyle & WS_EX_LAYOUTRTL) ? SZB_LEFTALIGN :
                SZB_RIGHTALIGN;
            ::DrawThemeBackground(theme, hdc, SBP_SIZEBOX, state, &rc, nullptr);
        }

        ::EndPaint(hwnd, &ps);
        return 0;
    }
    else if ( uMsg == WM_NCDESTROY )
    {
        ::RemoveWindowSubclass(hwnd, AutoCompleteGripProc, uIdSubclass);
    }

    return ::DefSubclassProc(hwnd, uMsg, wParam, lParam);
}

// This event hook function detects auto-completion windows and enables dark
// mode support.
void CALLBACK AutoCompleteEventProc(
    HWINEVENTHOOK WXUNUSED(hWinEventHook), DWORD WXUNUSED(event), HWND hwnd,
    LONG idObject, LONG WXUNUSED(idChild), DWORD WXUNUSED(dwEventThread),
    DWORD WXUNUSED(dwmsEventTime))
{
    // This function runs in light mode if we were previously in dark mode, to
    // handle reverting from dark mode to light.
    if ( !wxMSWDarkMode::IsActive() && !wxMSWDarkMode::HasChanged() )
        return;

    // Check for the auto-completion drop-down main window.
    if ( idObject == OBJID_WINDOW && wxGetWindowClass(hwnd) ==
        "Auto-Suggest Dropdown" )
    {
        // Subclass the main window: if this had been already done before,
        // this call just updates the reference data, which is harmless.
        ::SetWindowSubclass(hwnd, AutoCompleteMainProc, 1, 0);

        // Find the list view.
        HWND hList = ::FindWindowEx(hwnd, nullptr, WC_LISTVIEWW, nullptr);
        if ( hList )
        {
            // Set the background colour at the bottom, where the gripper is.
            auto bg = wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOW);
            ::SendMessage(hList, LVM_SETBKCOLOR, 0, bg.GetPixel());
        }

        // Find the scroll bar and gripper.
        HWND hFind = nullptr;
        for ( ;; )
        {
            hFind = ::FindWindowEx(hwnd, hFind, WC_SCROLLBARW, nullptr);
            if ( hFind == nullptr )
                break;

            const LONG style = ::GetWindowLong(hFind, GWL_STYLE);
            if ( style & (SBS_SIZEGRIP | SBS_SIZEBOX) )
            {
                // Subclass the gripper (again, harmless if already done).
                ::SetWindowSubclass(hFind, AutoCompleteGripProc, 1, 0);
            }
            else
            {
                // Handle the scroll bar.
                wxMSWDarkMode::AllowForWindow(hFind);
            }
        }
    }
}

void InstallAutoCompleteHookIfNeeded()
{
    // Don't do anything if auto-completion is not used, dark mode can't be
    // used at all or if the hook is already installed.
    if ( !gs_autoCompleteUsed ||
            gs_appMode == AppMode_Default ||
                gs_appMode == AppMode_ForceLight ||
                    wxDarkModeModule::HasAutoCompleteHook() )
        return;

    // Note that we install the hook even if dark mode is not currently active
    // when using AppMode_AllowDark because it can become active later and the
    // hook is also needed to switch from dark mode back to the light one.
    //
    // If MSWEnableDarkMode() is called later to switch from AppMode_ForceLight
    // to another mode, it calls this function again to install the hook.
    const auto hook = ::SetWinEventHook
                        (
                            EVENT_OBJECT_SHOW, EVENT_OBJECT_SHOW,
                            nullptr,
                            AutoCompleteEventProc,
                            ::GetCurrentProcessId(),
                            ::GetCurrentThreadId(),
                            WINEVENT_OUTOFCONTEXT
                        );
    if ( !hook )
    {
        wxLogLastError("SetWinEventHook");
        return;
    }

    wxDarkModeModule::SetAutoCompleteHook(hook);
}

} // anonymous namespace

void wxMSWDarkMode::EnableForAutoComplete()
{
    gs_autoCompleteUsed = true;

    InstallAutoCompleteHookIfNeeded();
}

#else // !wxUSE_DARK_MODE

bool
wxApp::MSWEnableDarkMode(DarkMode WXUNUSED(flags),
                         wxDarkModeSettings* WXUNUSED(settings))
{
    return false;
}

wxApp::AppearanceResult wxApp::SetAppearance(Appearance appearance)
{
#if defined(__WXWINUI__) && wxUSE_WINUI3
    return wxWinUIForwardAppearance(appearance);
#else
    wxUnusedVar(appearance);
    return AppearanceResult::Failure;
#endif
}

wxColour wxDarkModeSettings::GetColour(wxSystemColour WXUNUSED(index))
{
    return wxColour();
}

wxColour wxDarkModeSettings::GetMenuColour(wxMenuColour WXUNUSED(which))
{
    return wxColour();
}

wxPen wxDarkModeSettings::GetBorderPen()
{
    return wxPen{};
}

namespace wxMSWDarkMode
{

bool IsActive()
{
    return false;
}

bool HasChanged()
{
    return false;
}

#if defined(__WXWINUI__) && wxUSE_WINUI3

bool SyncWithWinUITheme(bool WXUNUSED(dark))
{
    return false;
}

#endif // __WXWINUI__ && wxUSE_WINUI3

void ConfigureTLW(HWND WXUNUSED(hwnd))
{
}

void EnableForAutoComplete()
{
}

void SetTheme(HWND WXUNUSED(hwnd), const wchar_t* WXUNUSED(themeName), const wchar_t* WXUNUSED(themeId))
{
}

void AllowForWindow(HWND WXUNUSED(hwnd), const wchar_t* WXUNUSED(themeClass), const wchar_t* WXUNUSED(themeId))
{
}

wxColour GetColour(wxSystemColour WXUNUSED(index))
{
    return wxColour();
}

wxPen GetBorderPen()
{
    return wxPen{};
}

HBRUSH GetBackgroundBrush()
{
    return 0;
}

wxBitmap InvertBitmap(const wxBitmap& WXUNUSED(bmp))
{
    return wxBitmap();
}

bool PaintIfNecessary(HWND WXUNUSED(hwnd), WXWNDPROC WXUNUSED(defWndProc))
{
    return false;
}

bool
HandleMenuMessage(WXLRESULT* WXUNUSED(result),
                  wxWindow* WXUNUSED(w),
                  WXUINT WXUNUSED(nMsg),
                  WXWPARAM WXUNUSED(wParam),
                  WXLPARAM WXUNUSED(lParam))
{
    return false;
}

void NotifySysColorChange()
{
}

UINT_PTR CALLBACK CommonDialogHookProc(HWND WXUNUSED(hwnd),
    UINT WXUNUSED(uiMsg), WPARAM WXUNUSED(wParam), LPARAM WXUNUSED(lParam))
{
    return 0;
}

bool HasDarkTheme()
{
    return false;
}

void DrawGauge(wxDC& WXUNUSED(dc), const wxRect& WXUNUSED(rect),
    int WXUNUSED(value), int WXUNUSED(max), int WXUNUSED(flags))
{
}

void DrawCheckBox(HDC WXUNUSED(hdc), const RECT& WXUNUSED(rect), int WXUNUSED(flags))
{
}

void DrawRadioButton(HDC WXUNUSED(hdc), const RECT& WXUNUSED(rect), int WXUNUSED(flags))
{
}

void DrawSpinButton(HWND WXUNUSED(hwnd), WXWNDPROC WXUNUSED(wndProc))
{
}

#if wxUSE_CALENDARCTRL
void CalendarSetColour(HWND WXUNUSED(hwnd))
{
}

void CalendarMouseEvent(HWND WXUNUSED(hwnd), WXUINT WXUNUSED(msg),
                        LPARAM WXUNUSED(lParam), wxDateTime& WXUNUSED(mousePos))
{
}

void CalendarPaint(HWND WXUNUSED(hwnd), WXWNDPROC WXUNUSED(wndProc),
                   wxDateTime WXUNUSED(mousePos), unsigned WXUNUSED(dayState))
{
}
#endif // wxUSE_CALENDARCTRL

void DrawCollapseButton(HWND WXUNUSED(hwnd), HDC WXUNUSED(hdc),
    const RECT& WXUNUSED(rect), int WXUNUSED(flags))
{
}

} // namespace wxMSWDarkMode

void wxMSWImpl::PaintScrollBarCorner(wxWindow* WXUNUSED(w))
{
}

#endif // wxUSE_DARK_MODE/!wxUSE_DARK_MODE

void wxMSWImpl::EnableRoundCorners(HWND hwnd)
{
    const auto dwmSetWinAttr = wxDarkModeModule::GetDwmSetWindowAttribute();
    if ( !dwmSetWinAttr )
        return;

    constexpr DWORD DWMWA_WINDOW_CORNER_PREFERENCE = 33;
    constexpr DWORD DWMWA_BORDER_COLOR = 34;
    constexpr int WindowCornerPreference = 3; // DWMWCP_ROUNDSMALL

    // Apply rounded corners
    HRESULT hr = dwmSetWinAttr(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE,
                               &WindowCornerPreference,
                               sizeof(WindowCornerPreference));

    if ( FAILED(hr) )
        return;

    // Clean up conflicting styles like drop shadows.
    DWORD style = ::GetClassLongPtr(hwnd, GCL_STYLE);
    if ( style & CS_DROPSHADOW )
    {
        style &= ~CS_DROPSHADOW;
        ::SetClassLongPtr(hwnd, GCL_STYLE, style);
    }

    // Determine the appropriate border colour for the current theme.
    auto hTheme = wxUxThemeHandle::NewAtStdDPI
        (
            hwnd,
            L"LightMode_ImmersiveStart::Menu;MENU",
            L"DarkMode_ImmersiveStart::Menu;DarkMode::Menu;MENU"
        );
    wxColour colBorder = hTheme.GetColour(MENU_POPUPBORDERS, TMT_FILLCOLORHINT);
    if ( !colBorder.IsOk() )
        colBorder = wxSystemSettings::GetColour(wxSYS_COLOUR_ACTIVEBORDER);

    DWORD color = static_cast<DWORD>(wxColourToRGB(colBorder));
    dwmSetWinAttr(hwnd, DWMWA_BORDER_COLOR, &color, sizeof(color));
}
