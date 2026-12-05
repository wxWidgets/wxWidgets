///////////////////////////////////////////////////////////////////////////////
// Name:        wx/unix/private/glegl.h
// Purpose:     wxGLContext EGL-based implementation
// Author:      Vadim Zeitlin
// Created:     2025-12-07
// Copyright:   (c) 2025 Vadim Zeitlin <vadim@wxwidgets.org>
// Licence:     wxWindows licence
///////////////////////////////////////////////////////////////////////////////

#ifndef _WX_UNIX_PRIVATE_GLEGL_H_
#define _WX_UNIX_PRIVATE_GLEGL_H_

#include "wx/unix/private/glcanvas.h"

#include <EGL/egl.h>
#include <EGL/eglext.h>

struct wl_compositor;
struct wl_subcompositor;
struct wl_callback;
struct wl_egl_window;
struct wl_surface;
struct wl_region;
struct wl_subsurface;
struct wp_viewporter;
struct wp_viewport;

// ----------------------------------------------------------------------------
// wxGLContextEGL
// ----------------------------------------------------------------------------

class wxGLContextEGL : public wxGLContextImpl
{
public:
    wxGLContextEGL(wxGLCanvas *win,
                   const wxGLContext *other = nullptr,
                   const wxGLContextAttrs *ctxAttrs = nullptr);
    virtual ~wxGLContextEGL();

    virtual bool SetCurrent(const wxGLCanvas& win) const override;

private:
    EGLContext m_glContext;
};

// ----------------------------------------------------------------------------
// wxGLCanvasEGL
// ----------------------------------------------------------------------------

class wxGLCanvasEGL : public wxGLCanvasUnixImpl
{
public:
    explicit wxGLCanvasEGL(wxGLCanvasUnix* canvas)
        : wxGLCanvasUnixImpl(canvas)
    {
    }

    virtual ~wxGLCanvasEGL() override;

    virtual bool InitVisual(const wxGLAttributes& dispAttrs) override;

    virtual bool SwapBuffers() override;

    virtual wxGLCanvas::SwapInterval DoSetSwapInterval(int interval) override;
    virtual int GetSwapInterval() const override;

    virtual void OnRealized() override;
    virtual void OnUnrealized() override;

    virtual bool HasWindow() const override;

    virtual void* GetXVisualInfo() const override { return nullptr; }
    virtual unsigned long GetXVisualID() const override;

    // implementation only from now on
    // -------------------------------

    void CreateWaylandSubsurface();
    void DestroyWaylandSubsurface();

    EGLConfig GetEGLConfig() const { return m_config; }
    EGLDisplay GetEGLDisplay() const { return m_display; }
    EGLSurface GetEGLSurface() const { return m_surface; }

    static EGLDisplay GetDisplay();

    // initializes EGLConfig
    //
    // ctxAttrs are the attributes of the context which will be used with
    // this config, if known, and are used to determine the client API the
    // config must support; if null, any config is accepted
    //
    // returns nullptr if EGLConfig couldn't be initialized, otherwise caller
    // is responsible for freeing the pointer
    static EGLConfig InitConfig(const wxGLAttributes& dispAttrs,
                                const wxGLContextAttrs* ctxAttrs = nullptr);

    // Only called when using Wayland to indicate that we should be redrawn.
    void OnWLFrameCallback();

    wl_compositor *m_wlCompositor = nullptr;
    wl_subcompositor *m_wlSubcompositor = nullptr;
    wl_callback *m_wlFrameCallbackHandler = nullptr;
    wl_egl_window *m_wlEGLWindow = nullptr;
    wp_viewporter *m_wlViewporter = nullptr;

private:
    // Set correct m_wlSubsurface position.
    //
    // This is defined only when using Wayland.
    void UpdateSubsurfacePosition();
    void SetWLBufferScale(int scale);

    // Call eglCreatePlatformWindowSurface() when using EGL 1.5 or later,
    // otherwise try eglCreatePlatformWindowSurfaceEXT() if it's available and
    // fall back on eglCreateWindowSurface() otherwise.
    //
    // This function uses m_display and m_config which must be initialized
    // before using it.
    //
    // Window parameter is passed twice because some of the functions above
    // take it by value while others take it by pointer and this depends on
    // whether we use X11 or Wayland. Use wrappers below taking correct window
    // type instead of calling this function directly.
    EGLSurface
    DoCallCreatePlatformWindowSurface(wxUIntPtr windowID, void* windowPtr) const;

    // This one is for X11.
    EGLSurface CallCreatePlatformWindowSurface(wxUIntPtr xwindow) const
    {
        return DoCallCreatePlatformWindowSurface(xwindow, &xwindow);
    }

    // And this one is for Wayland.
    EGLSurface CallCreatePlatformWindowSurface(struct wl_egl_window* window) const
    {
        return DoCallCreatePlatformWindowSurface(wxPtrToUInt(window), window);
    }


    EGLConfig m_config = nullptr;
    EGLDisplay m_display = nullptr;
    EGLSurface m_surface = nullptr;

    unsigned long m_xwindow = 0;
    wl_surface *m_wlSurface = nullptr;
    wp_viewport *m_wlViewport = nullptr;
    int m_wlBufferScale = 1;
    wl_region *m_wlRegion = nullptr;
    wl_subsurface *m_wlSubsurface = nullptr;

    bool m_readyToDraw = false;

    // Called from GTK callbacks and needs access to private members.
    friend void wxEGLUpdateGeometry(GtkWidget* widget, wxGLCanvasEGL* win);
};

// ----------------------------------------------------------------------------
// wxGLBackendEGL
// ----------------------------------------------------------------------------

class wxGLBackendEGL : public wxGLBackend
{
public:
    static wxGLBackend& Get();

    wxGLBackendEGL() = default;

    std::unique_ptr<wxGLContextImpl>
    CreateContextImpl(wxGLCanvas* win,
                      const wxGLContext* other,
                      const wxGLContextAttrs* ctxAttrs) override;

    std::unique_ptr<wxGLCanvasUnixImpl>
    CreateCanvasImpl(wxGLCanvasUnix* canvas) override;

    void ClearCurrentContext() override;
    wxGLExtFunction GetProcAddress(const wxString& name) override;

    bool IsExtensionSupported(const char* extension) override;
    bool IsDisplaySupported(const wxGLAttributes& dispAttrs) override;
    bool GetEGLVersion(int* major, int* minor) override;
    int GetGLXVersion() override;
    bool IsGLXMultiSampleAvailable() override;

    bool InitDefaultVisualInfo(const int* attribList) override;
    void* GetDefaultVisualInfo() override;
    void FreeDefaultVisualInfo() override;

    wxGLContextAttrs& CoreProfile(wxGLContextAttrs& attrs) override;
    wxGLContextAttrs& MajorVersion(wxGLContextAttrs& attrs, int val) override;
    wxGLContextAttrs& MinorVersion(wxGLContextAttrs& attrs, int val) override;
    wxGLContextAttrs& CompatibilityProfile(wxGLContextAttrs& attrs) override;
    wxGLContextAttrs& ForwardCompatible(wxGLContextAttrs& attrs) override;
    wxGLContextAttrs& ES2(wxGLContextAttrs& attrs) override;
    wxGLContextAttrs& DebugCtx(wxGLContextAttrs& attrs) override;
    wxGLContextAttrs& Robust(wxGLContextAttrs& attrs) override;
    wxGLContextAttrs& NoResetNotify(wxGLContextAttrs& attrs) override;
    wxGLContextAttrs& LoseOnReset(wxGLContextAttrs& attrs) override;
    wxGLContextAttrs& ResetIsolation(wxGLContextAttrs& attrs) override;
    wxGLContextAttrs& ReleaseFlush(wxGLContextAttrs& attrs, int val) override;
    wxGLContextAttrs& PlatformDefaults(wxGLContextAttrs& attrs) override;

    wxGLAttributes& RGBA(wxGLAttributes& attrs) override;
    wxGLAttributes& BufferSize(wxGLAttributes& attrs, int val) override;
    wxGLAttributes& Level(wxGLAttributes& attrs, int val) override;
    wxGLAttributes& DoubleBuffer(wxGLAttributes& attrs) override;
    wxGLAttributes& Stereo(wxGLAttributes& attrs) override;
    wxGLAttributes& AuxBuffers(wxGLAttributes& attrs, int val) override;
    wxGLAttributes& MinRGBA(wxGLAttributes& attrs, int mRed, int mGreen, int mBlue, int mAlpha) override;
    wxGLAttributes& Depth(wxGLAttributes& attrs, int val) override;
    wxGLAttributes& Stencil(wxGLAttributes& attrs, int val) override;
    wxGLAttributes& MinAcumRGBA(wxGLAttributes& attrs, int mRed, int mGreen, int mBlue, int mAlpha) override;
    wxGLAttributes& PlatformDefaults(wxGLAttributes& attrs) override;
    wxGLAttributes& SampleBuffers(wxGLAttributes& attrs, int val) override;
    wxGLAttributes& Samplers(wxGLAttributes& attrs, int val) override;
    wxGLAttributes& FrameBuffersRGB(wxGLAttributes& attrs) override;

    void EndList(wxGLAttribsBase& attrs) override;
};

#endif // _WX_UNIX_PRIVATE_GLEGL_H_
