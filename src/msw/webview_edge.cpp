/////////////////////////////////////////////////////////////////////////////
// Name:        src/msw/webview_edge.cpp
// Purpose:     wxMSW Edge Chromium wxWebView backend implementation
// Author:      Markus Pingel
// Created:     2019-12-15
// Copyright:   (c) 2019 wxWidgets development team
// Licence:     wxWindows licence
/////////////////////////////////////////////////////////////////////////////

// For compilers that support precompilation, includes "wx.h".
#include "wx/wxprec.h"

#include "wx/msw/webview_edge.h"

#if wxUSE_WEBVIEW && wxUSE_WEBVIEW_EDGE

#include "wx/filename.h"
#include "wx/module.h"
#include "wx/mstream.h"
#include "wx/log.h"
#include "wx/scopeguard.h"
#include "wx/stdpaths.h"
#include "wx/thread.h"
#include "wx/tokenzr.h"
#include "wx/uilocale.h"
#include "wx/uri.h"
#include "wx/private/jsscriptwrapper.h"
#include "wx/private/json.h"
#include "wx/private/webview.h"
#include "wx/msw/private.h"
#include "wx/msw/private/cotaskmemptr.h"
#include "wx/msw/private/webview_edge.h"
#include "wx/msw/private/comstream.h"

#include <algorithm>

#ifdef __VISUALC__
#include <wrl/event.h>
using namespace Microsoft::WRL;
#include "WebView2EnvironmentOptions.h"
#else
#include <wx/msw/wrl/event.h>
#endif // !__VISUALC__

wxIMPLEMENT_DYNAMIC_CLASS(wxWebViewEdge, wxWebView);

#define WX_ERROR2_CASE(error, wxerror) \
        case error: \
            event.SetString(#error); \
            event.SetInt(wxerror); \
            break;

#if wxUSE_WEBVIEW_EDGE_STATIC
    #define wxCreateCoreWebView2EnvironmentWithOptions ::CreateCoreWebView2EnvironmentWithOptions
    #define wxGetAvailableCoreWebView2BrowserVersionString ::GetAvailableCoreWebView2BrowserVersionString

    // Automatically link the static loader lib with MSVC
    #pragma comment(lib, "WebView2LoaderStatic")
#else
// WebView2Loader typedefs
typedef HRESULT (__stdcall *CreateCoreWebView2EnvironmentWithOptions_t)(
    PCWSTR browserExecutableFolder,
    PCWSTR userDataFolder,
    ICoreWebView2EnvironmentOptions* environmentOptions,
    ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler* environment_created_handler);
typedef HRESULT(__stdcall *GetAvailableCoreWebView2BrowserVersionString_t)(
    PCWSTR browserExecutableFolder,
    LPWSTR* versionInfo);

CreateCoreWebView2EnvironmentWithOptions_t wxCreateCoreWebView2EnvironmentWithOptions = nullptr;
GetAvailableCoreWebView2BrowserVersionString_t wxGetAvailableCoreWebView2BrowserVersionString = nullptr;
wxDynamicLibrary wxWebViewEdgeImpl::ms_loaderDll;
#endif // wxUSE_WEBVIEW_EDGE_STATIC

class wxWebViewEdgeHandlerRequest : public wxWebViewHandlerRequest
{
public:
    wxWebViewEdgeHandlerRequest(ICoreWebView2WebResourceRequest* request):
        m_request(request),
        m_handler(nullptr),
        m_dataStream(nullptr)
    { }

    ~wxWebViewEdgeHandlerRequest()
    {
        wxDELETE(m_dataStream);
    }

    void SetHandler(wxWebViewHandler* handler) { m_handler = handler; }

    virtual wxString GetRawURI() const override
    {
        wxCoTaskMemPtr<wchar_t> uri;
        if (SUCCEEDED(m_request->get_Uri(&uri)))
            return wxString(uri);
        else
            return wxString();
    }

    virtual wxString GetURI() const override
    {
        wxURI rawURI(GetRawURI());
        wxString path = rawURI.GetPath();
        if (!path.empty() && path[0] == '/') // Remove '/' in front if present
            path.erase(0, 1);
        wxString uri = wxString::Format("%s:%s", m_handler->GetName(), path);
        return uri;
    }

    virtual wxInputStream* GetData() const override
    {
        if (!m_dataStream)
        {
            wxCOMPtr<IStream> dataStream;
            if (SUCCEEDED(m_request->get_Content(&dataStream)) && dataStream)
            {
                ULARGE_INTEGER size;
                LARGE_INTEGER pos;
                pos.QuadPart = 0;
                HRESULT hr = dataStream->Seek(pos, STREAM_SEEK_END, &size);
                if (FAILED(hr))
                    return nullptr;
                hr = dataStream->Seek(pos, STREAM_SEEK_SET, nullptr);
                if (FAILED(hr))
                    return nullptr;
                hr = dataStream->Read(m_data.GetWriteBuf(size.QuadPart), size.QuadPart, nullptr);
                if (FAILED(hr))
                    return nullptr;
                m_dataStream = new wxMemoryInputStream(m_data.GetData(), size.QuadPart);
            }
        }

        return m_dataStream;
    }

    virtual wxString GetMethod() const override
    {
        wxCoTaskMemPtr<wchar_t> method;
        if (SUCCEEDED(m_request->get_Method(&method)))
            return wxString(method);
        else
            return wxString();
    }

    virtual wxString GetHeader(const wxString& name) const override
    {
        wxCOMPtr<ICoreWebView2HttpRequestHeaders> headers;
        if (SUCCEEDED(m_request->get_Headers(&headers)))
        {
            wxCoTaskMemPtr<wchar_t> value;
            if (SUCCEEDED(headers->GetHeader(name.wc_str(), &value)))
                return wxString(value);
        }

        return wxString();
    }

    wxCOMPtr<ICoreWebView2WebResourceRequest> m_request;
    wxWebViewHandler* m_handler;
    mutable wxInputStream* m_dataStream;
    mutable wxMemoryBuffer m_data;
};

class wxWebViewEdgeHandlerResponseStream : public wxCOMInputStreamAdapter
{
public:
    wxWebViewEdgeHandlerResponseStream(wxSharedPtr<wxWebViewHandlerResponseData> data):
        wxCOMInputStreamAdapter(data->GetStream()),
        m_data(data)
    { }

    wxSharedPtr<wxWebViewHandlerResponseData> m_data;
};

class wxWebViewEdgeHandlerResponse : public wxWebViewHandlerResponse
{
public:
    wxWebViewEdgeHandlerResponse(ICoreWebView2WebResourceRequestedEventArgs* args, ICoreWebView2WebResourceResponse* response):
        m_response(response),
        m_args(args)
    {
        HRESULT hr = m_args->GetDeferral(&m_deferral);
        if (FAILED(hr))
            wxLogApiError("GetDeferral", hr);
    }

    void SetReason(const wxString& reason)
    {
        HRESULT hr = m_response->put_ReasonPhrase(reason.wc_str());
        if (FAILED(hr))
            wxLogApiError("put_ReasonPhrase", hr);
    }

    virtual void SetStatus(int status) override
    {
        HRESULT hr = m_response->put_StatusCode(status);
        if (FAILED(hr))
            wxLogApiError("put_StatusCode", hr);
    }

    virtual void SetContentType(const wxString& contentType) override
    { SetHeader("Content-Type", contentType); }

    virtual void SetHeader(const wxString& name, const wxString& value) override
    {
        wxCOMPtr<ICoreWebView2HttpResponseHeaders> headers;
        if (SUCCEEDED(m_response->get_Headers(&headers)))
            headers->AppendHeader(name.wc_str(), value.wc_str());
    }

    bool SendResponse()
    {
        // put response
        HRESULT hr = m_args->put_Response(m_response);
        if (FAILED(hr))
        {
            wxLogApiError("put_Response", hr);
            return false;
        }
        // Mark event as completed
        if ( m_deferral )
        {
            hr = m_deferral->Complete();
            if (FAILED(hr))
            {
                wxLogApiError("deferral->Complete()", hr);
                return false;
            }
        }

        return true;
    }

    using wxWebViewHandlerResponse::Finish;

    virtual void Finish(wxSharedPtr<wxWebViewHandlerResponseData> data) override
    {
        SetReason("OK");
        // put content
        if (data)
        {
            IStream* stream = new wxWebViewEdgeHandlerResponseStream(data);
            HRESULT hr = m_response->put_Content(stream);
            if (FAILED(hr))
                wxLogApiError("put_Content", hr);
        }
        SendResponse();
    }

    virtual void FinishWithError() override
    {
        SetStatus(500);
        SetReason("Error");
        SendResponse();
    }

    wxCOMPtr<ICoreWebView2WebResourceResponse> m_response;
    wxCOMPtr<ICoreWebView2Deferral> m_deferral;
    wxCOMPtr<ICoreWebView2WebResourceRequestedEventArgs> m_args;
};

// wxWebViewConfigurationImplEdge
class wxWebViewConfigurationImplEdge : public wxWebViewConfigurationImpl
{
public:
    wxWebViewConfigurationImplEdge(ICoreWebView2Environment* environment = nullptr):
        m_webViewEnvironment(environment)
    {
        m_dataPath = wxStandardPaths::Get().GetUserLocalDataDir();
#ifdef __VISUALC__
        m_webViewEnvironmentOptions = Make<CoreWebView2EnvironmentOptions>().Get();
#if wxUSE_INTL
        m_webViewEnvironmentOptions->put_Language(wxUILocale::GetCurrent().GetLocaleId().GetName().wc_str());
#endif

        wxCOMPtr<ICoreWebView2EnvironmentOptions3> options3;
        if (SUCCEEDED(m_webViewEnvironmentOptions->QueryInterface(IID_PPV_ARGS(&options3))))
        {
            // Contrary to what could be expected, Windows doesn't send crash
            // report to Microsoft when this setting is set to true, not false!
            options3->put_IsCustomCrashReportingEnabled(true);
        }
#endif
    }

    bool SetProxy(const wxString& proxy)
    {
#ifdef __VISUALC__
        m_webViewEnvironmentOptions->put_AdditionalBrowserArguments(
            wxString::Format("--proxy-server=\"%s\"", proxy).wc_str()
        );
        return true;
#else
        wxUnusedVar(proxy);

        wxLogError(_("This program was compiled without support for setting Edge proxy."));

        return false;
#endif
    }

    virtual void* GetNativeConfiguration() const override
    {
        return m_webViewEnvironmentOptions;
    }

    virtual void SetDataPath(const wxString& path) override { m_dataPath = path;}
    virtual wxString GetDataPath() const override { return m_dataPath; }

    virtual bool EnablePersistentStorage(bool enable) override
    {
        m_persistentStorage = enable;
        return true;
    }

    bool CreateOrGetEnvironment(wxWebViewEdgeImpl* impl)
    {
        if (!m_webViewEnvironment)
        {
            m_webViewsWaitingForEnvironment.push_back(impl);

            // keep us alive until the completion handler below runs, see #26491
            wxWebViewConfiguration keepAlive = impl->m_config;
            HRESULT hr = wxCreateCoreWebView2EnvironmentWithOptions(
                ms_browserExecutableDir.wc_str(),
                GetDataPath().wc_str(),
                m_webViewEnvironmentOptions,
                Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
                    [this, keepAlive]
                    (HRESULT result, ICoreWebView2Environment* env) -> HRESULT
                    {
                        return OnEnvironmentCreated(result, env);
                    }).Get());
            if (FAILED(hr))
            {
                wxLogApiError("CreateWebView2EnvironmentWithOptions", hr);
                return false;
            }
            else
                return true;
        }
        else
        {
            impl->EnvironmentAvailable(m_webViewEnvironment);
            return true;
        }
    }

    // Called from wxWebViewEdgeImpl dtor to ensure that we don't try to use a
    // WebView which had been destroyed while waiting for the environment
    // creation to complete, see #26491.
    void RemoveWaitingForEnvironment(wxWebViewEdgeImpl* impl)
    {
        m_webViewsWaitingForEnvironment.erase(
            std::remove(
                m_webViewsWaitingForEnvironment.begin(),
                m_webViewsWaitingForEnvironment.end(),
                impl
            ),
            m_webViewsWaitingForEnvironment.end()
        );
    }

    HRESULT OnEnvironmentCreated(HRESULT WXUNUSED(result), ICoreWebView2Environment* environment)
    {
        m_webViewEnvironment = environment;

        // Note that EnvironmentAvailable() doesn't run any user code and so
        // can't destroy any of the WebViews here, i.e. it can't modify the
        // vector we're iterating over.
        for (auto impl : m_webViewsWaitingForEnvironment)
            impl->EnvironmentAvailable(m_webViewEnvironment);

        m_webViewsWaitingForEnvironment.clear();
        return S_OK;
    }

    static wxString ms_browserExecutableDir;
    std::vector<wxWebViewEdgeImpl*> m_webViewsWaitingForEnvironment;
    wxCOMPtr<ICoreWebView2EnvironmentOptions> m_webViewEnvironmentOptions;
    wxCOMPtr<ICoreWebView2Environment> m_webViewEnvironment;
    wxString m_dataPath;
    bool m_persistentStorage = true;
};

wxString wxWebViewConfigurationImplEdge::ms_browserExecutableDir;

// wxWebViewWindowFeaturesEdge

class wxWebViewWindowFeaturesEdge : public wxWebViewWindowFeatures
{
public:
    wxWebViewWindowFeaturesEdge(wxWebView* childWebView, ICoreWebView2NewWindowRequestedEventArgs* args):
        wxWebViewWindowFeatures(childWebView),
        m_args(args)
    {
        m_args->get_WindowFeatures(&m_windowFeatures);
    }

    virtual wxPoint GetPosition() const override
    {
        wxPoint result(-1, -1);
        BOOL hasPosition;
        if (m_windowFeatures &&
            SUCCEEDED(m_windowFeatures->get_HasPosition(&hasPosition)) && hasPosition)
        {
            UINT32 x, y;
            if (SUCCEEDED(m_windowFeatures->get_Left(&x)) &&
                SUCCEEDED(m_windowFeatures->get_Top(&y)))
                result = wxPoint(x, y);
        }
        return result;
    }

    virtual wxSize GetSize() const override
    {
        wxSize result(-1, -1);
        BOOL hasSize;
        if (m_windowFeatures &&
            SUCCEEDED(m_windowFeatures->get_HasSize(&hasSize)) && hasSize)
        {
            UINT32 width, height;
            if (SUCCEEDED(m_windowFeatures->get_Width(&width)) &&
                SUCCEEDED(m_windowFeatures->get_Height(&height)))
                result = wxSize(width, height);
        }
        return result;
    }

    virtual bool ShouldDisplayMenuBar() const override
    {
        BOOL result;
        if (m_windowFeatures &&
            SUCCEEDED(m_windowFeatures->get_ShouldDisplayMenuBar(&result)))
            return result;
        else
            return true;
    }

    virtual bool ShouldDisplayStatusBar() const override
    {
        BOOL result;
        if (m_windowFeatures &&
            SUCCEEDED(m_windowFeatures->get_ShouldDisplayStatus(&result)))
            return result;
        else
            return true;
    }
    virtual bool ShouldDisplayToolBar() const override
    {
        BOOL result;
        if (m_windowFeatures &&
            SUCCEEDED(m_windowFeatures->get_ShouldDisplayToolbar(&result)))
            return result;
        else
            return true;
    }

    virtual bool ShouldDisplayScrollBars() const override
    {
        BOOL result;
        if (m_windowFeatures &&
            SUCCEEDED(m_windowFeatures->get_ShouldDisplayScrollBars(&result)))
            return result;
        else
            return true;
    }

private:
    wxCOMPtr<ICoreWebView2NewWindowRequestedEventArgs> m_args;
    wxCOMPtr<ICoreWebView2WindowFeatures> m_windowFeatures;
};

#define wxWEBVIEW_EDGE_EVENT_HANDLER_METHOD \
    m_inEventCallback = true; \
    wxON_BLOCK_EXIT_SET(m_inEventCallback, false);

wxWebViewEdgeImpl::wxWebViewEdgeImpl(wxWebViewEdge* webview, const wxWebViewConfiguration& config):
    m_ctrl(webview),
    m_config(config)
{
}

wxWebViewEdgeImpl::wxWebViewEdgeImpl(wxWebViewEdge* webview) :
    m_ctrl(webview),
    m_config(wxWebViewConfiguration(wxWebViewBackendEdge, new wxWebViewConfigurationImplEdge))
{
}

wxWebViewEdgeImpl::~wxWebViewEdgeImpl()
{
    *m_alive = false;

    // If we're still waiting for the environment creation to complete, we must
    // not be notified about it any more.
    auto* const config =
        static_cast<wxWebViewConfigurationImplEdge*>(m_config.GetImpl());
    if (config)
        config->RemoveWaitingForEnvironment(this);

    if (m_webView4)
        m_webView4->remove_DownloadStarting(m_downloadStartingToken);

    if (m_webView)
    {
        m_webView->remove_NavigationCompleted(m_navigationCompletedToken);
        m_webView->remove_SourceChanged(m_sourceChangedToken);
        m_webView->remove_NavigationStarting(m_navigationStartingToken);
        m_webView->remove_FrameNavigationStarting(m_frameNavigationStartingToken);
        m_webView->remove_NewWindowRequested(m_newWindowRequestedToken);
        m_webView->remove_DocumentTitleChanged(m_documentTitleChangedToken);
        m_webView->remove_DOMContentLoaded(m_DOMContentLoadedToken);
        m_webView->remove_ContainsFullScreenElementChanged(m_containsFullScreenElementChangedToken);
        m_webView->remove_WebMessageReceived(m_webMessageReceivedToken);
        m_webView->remove_WebResourceRequested(m_webResourceRequestedToken);
        m_webView->remove_WindowCloseRequested(m_windowCloseRequestedToken);
        m_webView->remove_ProcessFailed(m_processFailedToken);
    }
}

bool wxWebViewEdgeImpl::Create()
{
    m_initialized = false;
    m_isBusy = false;
    m_inEventCallback = false;
    m_pendingContextMenuEnabled = -1;
    // 0 to turn off dev tools by default
    m_pendingAccessToDevToolsEnabled = 0;
    m_pendingEnableBrowserAcceleratorKeys = -1;

    m_historyLoadingFromList = false;
    m_historyEnabled = true;
    m_historyPosition = -1;

    return static_cast<wxWebViewConfigurationImplEdge*>(m_config.GetImpl())->
        CreateOrGetEnvironment(this);
}

void wxWebViewEdgeImpl::EnvironmentAvailable(ICoreWebView2Environment* environment)
{
    environment->QueryInterface(IID_PPV_ARGS(&m_webViewEnvironment));
    wxCOMPtr<ICoreWebView2Environment10> environment10;

    // guard against completing after we're destroyed, see #26491
    std::shared_ptr<bool> alive = m_alive;
    auto onWebViewCreated =
        [this, alive]
        (HRESULT result, ICoreWebView2Controller* controller) -> HRESULT
        {
            if (!*alive)
                return S_OK;
            return OnWebViewCreated(result, controller);
        };

    if (SUCCEEDED(m_webViewEnvironment->QueryInterface(IID_PPV_ARGS(&environment10))))
    {
        wxCOMPtr<ICoreWebView2ControllerOptions> controllerOptions;
        if (SUCCEEDED(environment10->CreateCoreWebView2ControllerOptions(&controllerOptions)))
        {
            auto config = static_cast<wxWebViewConfigurationImplEdge*>(m_config.GetImpl());
            controllerOptions->put_IsInPrivateModeEnabled(config->m_persistentStorage ? FALSE : TRUE);

            environment10->CreateCoreWebView2ControllerWithOptions(
                m_ctrl->GetHWND(),
                controllerOptions.get(),
                Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                    onWebViewCreated).Get());
        }
    }
    else
        m_webViewEnvironment->CreateCoreWebView2Controller(
            m_ctrl->GetHWND(),
            Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                onWebViewCreated).Get());
}

bool wxWebViewEdgeImpl::Initialize()
{
#if !wxUSE_WEBVIEW_EDGE_STATIC
    if (ms_loaderDll.IsLoaded())
        return true;

    wxDynamicLibrary loaderDll;
    if (!loaderDll.Load("WebView2Loader.dll", wxDL_DEFAULT | wxDL_QUIET))
        return false;

    // Try to load functions from loader DLL
    wxDL_INIT_FUNC(wx, CreateCoreWebView2EnvironmentWithOptions, loaderDll);
    wxDL_INIT_FUNC(wx, GetAvailableCoreWebView2BrowserVersionString, loaderDll);
    if (!wxGetAvailableCoreWebView2BrowserVersionString || !wxCreateCoreWebView2EnvironmentWithOptions)
        return false;
#endif
    // Check if a Edge browser can be found by the loader DLL
    wxCoTaskMemPtr<wchar_t> versionStr;
    HRESULT hr = wxGetAvailableCoreWebView2BrowserVersionString(
        wxWebViewConfigurationImplEdge::ms_browserExecutableDir.wc_str(), &versionStr);
    if (FAILED(hr) || !versionStr)
    {
        wxLogApiError("GetCoreWebView2BrowserVersionInfo", hr);
        return false;
    }

#if !wxUSE_WEBVIEW_EDGE_STATIC
    ms_loaderDll.Attach(loaderDll.Detach());
#endif

    return true;
}

void wxWebViewEdgeImpl::Uninitialize()
{
#if !wxUSE_WEBVIEW_EDGE_STATIC
    ms_loaderDll.Unload();
#endif
}

void wxWebViewEdgeImpl::UpdateBounds()
{
    RECT r;
    wxCopyRectToRECT(m_ctrl->GetClientRect(), r);
    if ( m_webViewController )
        m_webViewController->put_Bounds(r);
}

template <typename EventArgs>
static wxWebViewNavigationActionFlags GetNavigationAction(EventArgs* args)
{
    BOOL isUserInitiated;
    if (FAILED(args->get_IsUserInitiated(&isUserInitiated)))
        return wxWEBVIEW_NAV_ACTION_NONE;

    return isUserInitiated ? wxWEBVIEW_NAV_ACTION_USER : wxWEBVIEW_NAV_ACTION_OTHER;
}

HRESULT wxWebViewEdgeImpl::OnNavigationStarting(ICoreWebView2* WXUNUSED(sender), ICoreWebView2NavigationStartingEventArgs* args)
{
    return HandleNavigationStarting(args, true);
}

HRESULT wxWebViewEdgeImpl::OnFrameNavigationStarting(ICoreWebView2* WXUNUSED(sender), ICoreWebView2NavigationStartingEventArgs* args)
{
    return HandleNavigationStarting(args, false);
}

HRESULT wxWebViewEdgeImpl::HandleNavigationStarting(ICoreWebView2NavigationStartingEventArgs* args, bool mainFrame)
{
    wxWEBVIEW_EDGE_EVENT_HANDLER_METHOD
    m_isBusy = true;
    wxString evtURL;
    wxCoTaskMemPtr<wchar_t> uri;
    if (SUCCEEDED(args->get_Uri(&uri)))
        evtURL = wxString(uri);

    // Check if this is a custom scheme URL that needs translation
    // (e.g., memory:page2.htm -> https://memory.wxsite/page2.htm)
    for (const auto& kv : m_handlers)
    {
        const wxString scheme = kv.second->GetName() + ":";
        if (evtURL.StartsWith(scheme))
        {
            // Cancel this navigation and redirect through LoadURL
            // which will translate the custom scheme URL
            args->put_Cancel(true);
            m_ctrl->LoadURL(evtURL);
            return S_OK;
        }
    }

    wxWebViewEvent event(wxEVT_WEBVIEW_NAVIGATING, m_ctrl->GetId(), evtURL,
                         wxString(), GetNavigationAction(args));
    event.SetEventObject(m_ctrl);
    if (mainFrame)
        event.SetInt(1);
    m_ctrl->HandleWindowEvent(event);

    if (!event.IsAllowed())
        args->put_Cancel(true);

    return S_OK;
}

void wxWebViewEdgeImpl::SendErrorEventForAPI(const wxString& api, HRESULT errorCode)
{
    wxLogApiError(api, errorCode);
    wxUnusedVar(api); // unused with wxDEBUG_LEVEL=0

    wxWebViewEvent event(wxEVT_WEBVIEW_ERROR, m_ctrl->GetId(), wxString(), wxString());
    event.SetEventObject(m_ctrl);
    event.SetInt(wxWEBVIEW_NAV_ERR_OTHER);
    event.SetString(wxSysErrorMsgStr(errorCode));

    m_ctrl->GetEventHandler()->AddPendingEvent(event);
}

HRESULT wxWebViewEdgeImpl::OnSourceChanged(ICoreWebView2 * WXUNUSED(sender), ICoreWebView2SourceChangedEventArgs * args)
{
    BOOL isNewDocument;
    if (SUCCEEDED(args->get_IsNewDocument(&isNewDocument)) && !isNewDocument)
    {
        // navigation within the current document, send apropriate events
        wxWebViewEvent event(wxEVT_WEBVIEW_NAVIGATING, m_ctrl->GetId(), m_ctrl->GetCurrentURL(), wxString());
        event.SetEventObject(m_ctrl);
        m_ctrl->GetEventHandler()->AddPendingEvent(event);
        OnNavigationCompleted(nullptr, nullptr);
        OnDOMContentLoaded(nullptr, nullptr);
    }
    return S_OK;
}

HRESULT wxWebViewEdgeImpl::OnNavigationCompleted(ICoreWebView2* WXUNUSED(sender), ICoreWebView2NavigationCompletedEventArgs* args)
{
    BOOL isSuccess;
    if (!args)
        isSuccess = true;
    else if (FAILED(args->get_IsSuccess(&isSuccess)))
        isSuccess = false;
    m_isBusy = false;
    wxString uri = m_ctrl->GetCurrentURL();

    if (!isSuccess)
    {
        COREWEBVIEW2_WEB_ERROR_STATUS status;
        bool ignoreStatus = false;

        wxWebViewEvent event(wxEVT_WEBVIEW_ERROR, m_ctrl->GetId(), uri, wxString());
        event.SetEventObject(m_ctrl);

        if (SUCCEEDED(args->get_WebErrorStatus(&status)))
        {
            switch (status)
            {
                WX_ERROR2_CASE(COREWEBVIEW2_WEB_ERROR_STATUS_UNKNOWN, wxWEBVIEW_NAV_ERR_OTHER)
                WX_ERROR2_CASE(COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_COMMON_NAME_IS_INCORRECT, wxWEBVIEW_NAV_ERR_CERTIFICATE)
                WX_ERROR2_CASE(COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_EXPIRED, wxWEBVIEW_NAV_ERR_CERTIFICATE)
                WX_ERROR2_CASE(COREWEBVIEW2_WEB_ERROR_STATUS_CLIENT_CERTIFICATE_CONTAINS_ERRORS, wxWEBVIEW_NAV_ERR_CERTIFICATE)
                WX_ERROR2_CASE(COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_REVOKED, wxWEBVIEW_NAV_ERR_CERTIFICATE)
                WX_ERROR2_CASE(COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_IS_INVALID, wxWEBVIEW_NAV_ERR_CERTIFICATE)
                WX_ERROR2_CASE(COREWEBVIEW2_WEB_ERROR_STATUS_SERVER_UNREACHABLE, wxWEBVIEW_NAV_ERR_CONNECTION)
                WX_ERROR2_CASE(COREWEBVIEW2_WEB_ERROR_STATUS_TIMEOUT, wxWEBVIEW_NAV_ERR_CONNECTION)
                WX_ERROR2_CASE(COREWEBVIEW2_WEB_ERROR_STATUS_ERROR_HTTP_INVALID_SERVER_RESPONSE, wxWEBVIEW_NAV_ERR_CONNECTION)
                WX_ERROR2_CASE(COREWEBVIEW2_WEB_ERROR_STATUS_CONNECTION_ABORTED, wxWEBVIEW_NAV_ERR_CONNECTION)
                WX_ERROR2_CASE(COREWEBVIEW2_WEB_ERROR_STATUS_CONNECTION_RESET, wxWEBVIEW_NAV_ERR_CONNECTION)
                WX_ERROR2_CASE(COREWEBVIEW2_WEB_ERROR_STATUS_DISCONNECTED, wxWEBVIEW_NAV_ERR_CONNECTION)
                WX_ERROR2_CASE(COREWEBVIEW2_WEB_ERROR_STATUS_CANNOT_CONNECT, wxWEBVIEW_NAV_ERR_CONNECTION)
                WX_ERROR2_CASE(COREWEBVIEW2_WEB_ERROR_STATUS_HOST_NAME_NOT_RESOLVED, wxWEBVIEW_NAV_ERR_CONNECTION)
                WX_ERROR2_CASE(COREWEBVIEW2_WEB_ERROR_STATUS_REDIRECT_FAILED, wxWEBVIEW_NAV_ERR_OTHER)
                WX_ERROR2_CASE(COREWEBVIEW2_WEB_ERROR_STATUS_UNEXPECTED_ERROR, wxWEBVIEW_NAV_ERR_OTHER)
                WX_ERROR2_CASE(COREWEBVIEW2_WEB_ERROR_STATUS_VALID_AUTHENTICATION_CREDENTIALS_REQUIRED, wxWEBVIEW_NAV_ERR_AUTH)
                WX_ERROR2_CASE(COREWEBVIEW2_WEB_ERROR_STATUS_VALID_PROXY_AUTHENTICATION_REQUIRED, wxWEBVIEW_NAV_ERR_AUTH)
            case COREWEBVIEW2_WEB_ERROR_STATUS_OPERATION_CANCELED:
                // This status is triggered by vetoing a wxEVT_WEBVIEW_NAVIGATING event
                ignoreStatus = true;
                break;
            }
        }
        if (!ignoreStatus)
            m_ctrl->GetEventHandler()->AddPendingEvent(event);
    }
    else
    {
        if ((m_historyEnabled && !m_historyLoadingFromList &&
            (uri == m_ctrl->GetCurrentURL())) ||
            (m_ctrl->GetCurrentURL().substr(0, 4) == "file" &&
                wxFileName::URLToFileName(m_ctrl->GetCurrentURL()).GetFullPath() == uri))
        {
            // If we are not at the end of the list, then erase everything
            // between us and the end before adding the new page
            if (m_historyPosition != wxSsize(m_historyList) - 1)
            {
                m_historyList.erase(m_historyList.begin() + m_historyPosition + 1,
                    m_historyList.end());
            }
            wxSharedPtr<wxWebViewHistoryItem> item(new wxWebViewHistoryItem(uri, m_ctrl->GetCurrentTitle()));
            m_historyList.push_back(item);
            m_historyPosition++;
        }
        //Reset as we are done now
        m_historyLoadingFromList = false;
        wxWebViewEvent evt(wxEVT_WEBVIEW_NAVIGATED, m_ctrl->GetId(), uri, wxString());
        m_ctrl->GetEventHandler()->AddPendingEvent(evt);
    }
    return S_OK;
}

HRESULT wxWebViewEdgeImpl::OnDownloadStarting(ICoreWebView2* WXUNUSED(sender), ICoreWebView2DownloadStartingEventArgs* args)
{
    wxWEBVIEW_EDGE_EVENT_HANDLER_METHOD
    wxCOMPtr<ICoreWebView2DownloadOperation> download;
    wxCoTaskMemPtr<wchar_t> uri;
    if (SUCCEEDED(args->get_DownloadOperation(&download)))
        download->get_Uri(&uri);

    if (!wxWebViewShouldDownload(*m_ctrl, wxString(uri)))
        return args->put_Cancel(TRUE);

    return S_OK;
}

HRESULT wxWebViewEdgeImpl::OnNewWindowRequested(ICoreWebView2* WXUNUSED(sender), ICoreWebView2NewWindowRequestedEventArgs* args)
{
    wxWEBVIEW_EDGE_EVENT_HANDLER_METHOD
    wxCoTaskMemPtr<wchar_t> uri;
    wxString evtURL;
    if (SUCCEEDED(args->get_Uri(&uri)))
        evtURL = wxString(uri);

    const wxWebViewNavigationActionFlags navFlags = GetNavigationAction(args);

    wxWebViewEvent newWindowEvent(wxEVT_WEBVIEW_NEWWINDOW, m_ctrl->GetId(), evtURL, wxString(), navFlags, "");
    m_ctrl->HandleWindowEvent(newWindowEvent);
    args->put_Handled(true);

    if (newWindowEvent.IsAllowed())
    {
        wxWebViewEdge* childWebView = new wxWebViewEdge(m_config);
        childWebView->m_impl->m_newWindowArgs = args;
        HRESULT hr = args->GetDeferral(&childWebView->m_impl->m_newWindowDeferral);
        if (FAILED(hr))
            wxLogApiError("GetDeferral", hr);

        wxWebViewWindowFeaturesEdge windowFeatures(childWebView, args);
        wxWebViewEvent featuresEvent(wxEVT_WEBVIEW_NEWWINDOW_FEATURES, m_ctrl->GetId(), evtURL, wxString(), navFlags, "");
        featuresEvent.SetClientData(&windowFeatures);
        m_ctrl->HandleWindowEvent(featuresEvent);
    }

    return S_OK;
}

HRESULT wxWebViewEdgeImpl::OnWindowCloseRequested(ICoreWebView2* WXUNUSED(sender), IUnknown* WXUNUSED(args))
{
    wxWebViewEvent evt(wxEVT_WEBVIEW_WINDOW_CLOSE_REQUESTED, m_ctrl->GetId(), m_ctrl->GetCurrentURL(), "");
    m_ctrl->GetEventHandler()->AddPendingEvent(evt);
    return S_OK;
}

// Return the explanation of the render process failure for the user.
static wxString
GetRenderProcessFailureExplanation(ICoreWebView2ProcessFailedEventArgs* args)
{
    wxCOMPtr<ICoreWebView2ProcessFailedEventArgs2> args2;
    if (SUCCEEDED(args->QueryInterface(IID_PPV_ARGS(&args2))))
    {
        COREWEBVIEW2_PROCESS_FAILED_REASON reason;
        if (SUCCEEDED(args2->get_Reason(&reason)))
        {
            switch (reason)
            {
                case COREWEBVIEW2_PROCESS_FAILED_REASON_CRASHED:
                    return _("The web content process crashed.");

                case COREWEBVIEW2_PROCESS_FAILED_REASON_OUT_OF_MEMORY:
                    return _("The web content process was terminated because "
                             "it used too much memory.");

                case COREWEBVIEW2_PROCESS_FAILED_REASON_TERMINATED:
                    return _("The web content process was terminated.");

                case COREWEBVIEW2_PROCESS_FAILED_REASON_LAUNCH_FAILED:
                    return _("The web content process couldn't be started.");

                default:
                    // Use the generic message below.
                    break;
            }
        }
    }

    return _("The web content process exited unexpectedly.");
}

HRESULT wxWebViewEdgeImpl::OnProcessFailed(ICoreWebView2* WXUNUSED(sender), ICoreWebView2ProcessFailedEventArgs* args)
{
    COREWEBVIEW2_PROCESS_FAILED_KIND kind;
    if (FAILED(args->get_ProcessFailedKind(&kind)))
        return S_OK;

    // Only notify about the failures which prevent the page from being shown:
    // the failure of a frame process only affects the frame, the other helper
    // processes are restarted automatically and unresponsive renderer could
    // become responsive again, so don't consider it to be a fatal failure.
    switch (kind)
    {
        case COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED:
        case COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED:
            break;

        default:
            return S_OK;
    }

    // The page won't finish loading if it was being loaded.
    m_isBusy = false;

    m_ctrl->NotifyWebViewFailed(
        kind == COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED
            ? wxString(_("The web browser process exited and the web view "
                         "can't be used any longer."))
            : GetRenderProcessFailureExplanation(args)
    );

    return S_OK;
}

HRESULT wxWebViewEdgeImpl::OnDocumentTitleChanged(ICoreWebView2* WXUNUSED(sender), IUnknown* WXUNUSED(args))
{
    wxWebViewEvent event(wxEVT_WEBVIEW_TITLE_CHANGED,
        m_ctrl->GetId(), m_ctrl->GetCurrentURL(), "");
    event.SetString(m_ctrl->GetCurrentTitle());
    event.SetEventObject(m_ctrl);
    m_ctrl->GetEventHandler()->AddPendingEvent(event);
    return S_OK;
}

HRESULT wxWebViewEdgeImpl::OnDOMContentLoaded(ICoreWebView2* WXUNUSED(sender), ICoreWebView2DOMContentLoadedEventArgs* WXUNUSED(args))
{
    wxWebViewEvent event(wxEVT_WEBVIEW_LOADED, m_ctrl->GetId(),
        m_ctrl->GetCurrentURL(), "");
    event.SetEventObject(m_ctrl);
    m_ctrl->GetEventHandler()->AddPendingEvent(event);
    return S_OK;
}

HRESULT wxWebViewEdgeImpl::OnContainsFullScreenElementChanged(ICoreWebView2* WXUNUSED(sender), IUnknown* WXUNUSED(args))
{
    BOOL containsFullscreenEvent;
    HRESULT hr = m_webView->get_ContainsFullScreenElement(&containsFullscreenEvent);
    if (FAILED(hr))
        return hr;

    wxWebViewEvent event(wxEVT_WEBVIEW_FULLSCREEN_CHANGED, m_ctrl->GetId(),
        m_ctrl->GetCurrentURL(), wxString());
    event.SetEventObject(m_ctrl);
    event.SetInt(containsFullscreenEvent);
    m_ctrl->GetEventHandler()->AddPendingEvent(event);

    return S_OK;
}

HRESULT
wxWebViewEdgeImpl::OnWebMessageReceived(ICoreWebView2* WXUNUSED(sender),
                                        ICoreWebView2WebMessageReceivedEventArgs* args)
{
    wxCoTaskMemPtr<wchar_t> msgContent;

    HRESULT hr = args->get_WebMessageAsJson(&msgContent);
    if (FAILED(hr))
    {
        wxLogApiError("get_WebMessageAsJson", hr);
        return hr;
    }

    wxWebViewEvent event(wxEVT_WEBVIEW_SCRIPT_MESSAGE_RECEIVED, m_ctrl->GetId(),
        m_ctrl->GetCurrentURL(), wxString(),
        wxWEBVIEW_NAV_ACTION_NONE, m_scriptMsgHandlerName);
    event.SetEventObject(m_ctrl);

    // Try to decode JSON string or return original
    // result if it's not a valid JSON string
    wxString msgStr;
    wxString msgJson(msgContent);
    if (!wxJSON::DecodeString(msgJson, &msgStr))
        msgStr = msgJson;
    event.SetString(msgStr);

    m_ctrl->GetEventHandler()->AddPendingEvent(event);

    return S_OK;
}

HRESULT wxWebViewEdgeImpl::OnWebResourceRequested(ICoreWebView2* WXUNUSED(sender), ICoreWebView2WebResourceRequestedEventArgs* args)
{
    wxCOMPtr<ICoreWebView2WebResourceRequest> apiRequest;
    HRESULT hr = args->get_Request(&apiRequest);
    if (FAILED(hr))
        return hr;
    wxWebViewEdgeHandlerRequest request(apiRequest);

    // Find handler by server (e.g., https://memory.wxsite/page1.htm)
    // or by scheme (e.g., memory:logo.png)
    wxURI uri(request.GetRawURI());
    wxSharedPtr<wxWebViewHandler> handler;

    if (uri.HasServer())
    {
        const auto it = m_handlers.find(uri.GetServer());
        if ( it != m_handlers.end() )
            handler = it->second;
    }

    if (!handler)
    {
        wxString scheme = uri.GetScheme();
        for (const auto& kv : m_handlers)
        {
            if (kv.second->GetName() == scheme)
            {
                handler = kv.second;
                break;
            }
        }
    }

    if (!handler)
        return E_INVALIDARG;

    request.SetHandler(handler.get());

    // Create response
    wxCOMPtr<ICoreWebView2WebResourceResponse> runtimeResponse;
    hr = m_webViewEnvironment->CreateWebResourceResponse(nullptr, 200, L"OK", nullptr, &runtimeResponse);
    if (FAILED(hr))
    {
        wxLogApiError("CreateWebResourceResponse", hr);
        return hr;
    }

    wxSharedPtr<wxWebViewHandlerResponse> resp(new wxWebViewEdgeHandlerResponse(args, runtimeResponse));
    handler->StartRequest(request, resp);
    return S_OK;
}

HRESULT wxWebViewEdgeImpl::OnWebViewCreated(HRESULT result, ICoreWebView2Controller* webViewController)
{
    if (FAILED(result))
    {
        SendErrorEventForAPI("WebView2::WebViewCreated", result);
        return result;
    }

    wxCOMPtr<ICoreWebView2> baseWebView;
    HRESULT hr = webViewController->get_CoreWebView2(&baseWebView);
    if (FAILED(hr))
    {
        SendErrorEventForAPI("WebView2::WebViewCreated (get_CoreWebView2)", hr);
        return result;
    }
    hr = baseWebView->QueryInterface(IID_PPV_ARGS(&m_webView));
    if (FAILED(hr))
    {
        SendErrorEventForAPI("WebView2::WebViewCreated (QueryInterface)", hr);
        return result;
    }

    m_webViewController = webViewController;

    m_initialized = true;
    UpdateBounds();
    m_webViewController->put_IsVisible(true);
    m_ctrl->NotifyWebViewCreated();

    // If focus moved to the WebView window before the Edge instance was fully
    // created, we couldn't call m_webViewController->MoveFocus at that time. If focus is
    // there now, call MoveFocus to ensure that focus is inside of the web
    // content window. This helps screen readers, since they  use the focus
    // window to influence their behavior.
    if (m_ctrl && m_ctrl->HasFocus())
        m_webViewController->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);

    // Connect and handle the various WebView events
    if (SUCCEEDED(m_webView->QueryInterface(IID_PPV_ARGS(&m_webView4))))
    {
        hr = m_webView4->add_DownloadStarting(
            Callback<ICoreWebView2DownloadStartingEventHandler>(
                this, &wxWebViewEdgeImpl::OnDownloadStarting).Get(),
            &m_downloadStartingToken);
        if (FAILED(hr))
        {
            wxLogApiError("add_DownloadStarting", hr);
            m_webView4.reset();
        }
    }

    m_webView->add_NavigationStarting(
        Callback<ICoreWebView2NavigationStartingEventHandler>(
            this, &wxWebViewEdgeImpl::OnNavigationStarting).Get(),
        &m_navigationStartingToken);
    m_webView->add_FrameNavigationStarting(
        Callback<ICoreWebView2NavigationStartingEventHandler>(
            this, &wxWebViewEdgeImpl::OnFrameNavigationStarting).Get(),
        &m_frameNavigationStartingToken);
    m_webView->add_SourceChanged(
        Callback<ICoreWebView2SourceChangedEventHandler>(
            this, &wxWebViewEdgeImpl::OnSourceChanged).Get(),
        &m_sourceChangedToken);
    m_webView->add_NavigationCompleted(
        Callback<ICoreWebView2NavigationCompletedEventHandler>(
            this, &wxWebViewEdgeImpl::OnNavigationCompleted).Get(),
        &m_navigationCompletedToken);
    m_webView->add_NewWindowRequested(
        Callback<ICoreWebView2NewWindowRequestedEventHandler>(
            this, &wxWebViewEdgeImpl::OnNewWindowRequested).Get(),
        &m_newWindowRequestedToken);
    m_webView->add_DocumentTitleChanged(
        Callback<ICoreWebView2DocumentTitleChangedEventHandler>(
            this, &wxWebViewEdgeImpl::OnDocumentTitleChanged).Get(),
        &m_documentTitleChangedToken);
    m_webView->add_DOMContentLoaded(
        Callback<ICoreWebView2DOMContentLoadedEventHandler>(
            this, &wxWebViewEdgeImpl::OnDOMContentLoaded).Get(),
        &m_DOMContentLoadedToken);
    m_webView->add_ContainsFullScreenElementChanged(
        Callback<ICoreWebView2ContainsFullScreenElementChangedEventHandler>(
            this, &wxWebViewEdgeImpl::OnContainsFullScreenElementChanged).Get(),
        &m_containsFullScreenElementChangedToken);
    m_webView->add_WebMessageReceived(
        Callback<ICoreWebView2WebMessageReceivedEventHandler>(
            this, &wxWebViewEdgeImpl::OnWebMessageReceived).Get(),
        &m_webMessageReceivedToken);
    m_webView->add_WebResourceRequested(
        Callback<ICoreWebView2WebResourceRequestedEventHandler>(
            this, &wxWebViewEdgeImpl::OnWebResourceRequested).Get(),
        &m_webResourceRequestedToken);
    m_webView->add_WindowCloseRequested(
        Callback<ICoreWebView2WindowCloseRequestedEventHandler>(
            this, &wxWebViewEdgeImpl::OnWindowCloseRequested).Get(),
        &m_windowCloseRequestedToken);
    m_webView->add_ProcessFailed(
        Callback<ICoreWebView2ProcessFailedEventHandler>(
            this, &wxWebViewEdgeImpl::OnProcessFailed).Get(),
        &m_processFailedToken);

    // Register handlers
    for (const auto& kv : m_handlers)
    {
        // Register filter for virtual host URLs (e.g., *://memory.wxsite/*)
        wxString filterURI = wxString::Format("*://%s/*", kv.first);
        AddWebResourceRequestedFilter(filterURI);

        // Also register filter for scheme URLs (e.g., memory:*)
        // This is needed for resources referenced in HTML like <img src='memory:logo.png'>
        wxString schemeFilter = kv.second->GetName() + ":*";
        AddWebResourceRequestedFilter(schemeFilter);
    }

    if (m_pendingContextMenuEnabled != -1)
    {
        m_ctrl->EnableContextMenu(m_pendingContextMenuEnabled == 1);
        m_pendingContextMenuEnabled = -1;
    }

    if (m_pendingAccessToDevToolsEnabled != -1)
    {
        m_ctrl->EnableAccessToDevTools(m_pendingAccessToDevToolsEnabled == 1);
        m_pendingAccessToDevToolsEnabled = -1;
    }

    if (m_pendingEnableBrowserAcceleratorKeys != -1)
    {
        m_ctrl->EnableBrowserAcceleratorKeys(m_pendingEnableBrowserAcceleratorKeys == 1);
        m_pendingEnableBrowserAcceleratorKeys = -1;
    }

    if (!m_pendingUserAgent.empty())
    {
        m_ctrl->SetUserAgent(m_pendingUserAgent);
        m_pendingUserAgent.clear();
    }

    wxCOMPtr<ICoreWebView2Settings> settings(GetSettings());
    if (settings)
    {
        settings->put_IsStatusBarEnabled(false);

        wxCOMPtr<ICoreWebView2Settings8> settings8;
        if (SUCCEEDED(settings->QueryInterface(IID_PPV_ARGS(&settings8))))
            settings8->put_IsReputationCheckingRequired(false);
    }
    UpdateWebMessageHandler();

    if (!m_pendingUserScripts.empty())
    {
        for (wxVector<wxString>::iterator it = m_pendingUserScripts.begin();
            it != m_pendingUserScripts.end(); ++it)
            m_ctrl->AddUserScript(*it);
        m_pendingUserScripts.clear();
    }

    if (m_newWindowArgs)
    {
        if (FAILED(m_newWindowArgs->put_NewWindow(baseWebView)))
            SendErrorEventForAPI("WebView2::WebViewCreated (put_NewWindow)", hr);
        if (m_newWindowDeferral && FAILED(m_newWindowDeferral->Complete()))
            SendErrorEventForAPI("WebView2::WebViewCreated (Complete)", hr);
        m_newWindowArgs.reset();
        m_newWindowDeferral.reset();

        return S_OK;
    }

    if (!m_pendingURL.empty())
    {
        m_ctrl->LoadURL(m_pendingURL);
        m_pendingURL.clear();
    }

    if (!m_pendingPage.empty())
    {
        m_ctrl->SetPage(m_pendingPage, "");
        m_pendingPage.clear();
    }

    return S_OK;
}

void wxWebViewEdgeImpl::UpdateWebMessageHandler()
{
    wxCOMPtr<ICoreWebView2Settings> settings(GetSettings());
    if (!settings)
        return;

    settings->put_IsWebMessageEnabled(!m_scriptMsgHandlerName.empty());

    if (!m_scriptMsgHandlerName.empty())
    {
        // Make edge message handler available under common name
        wxString js = wxString::Format("window.%s = window.chrome.webview;",
            m_scriptMsgHandlerName);
        m_ctrl->AddUserScript(js);
        m_webView->ExecuteScript(js.wc_str(), nullptr);
    }
}

void wxWebViewEdgeImpl::AddWebResourceRequestedFilter(const wxString& filterURI)
{
    // Try to use the newer API that properly handles iframes if available,
    // fall back to the deprecated method otherwise.
    wxCOMPtr<ICoreWebView2_22> webView22;
    if (SUCCEEDED(m_webView->QueryInterface(IID_PPV_ARGS(&webView22))))
    {
        HRESULT hr = webView22->AddWebResourceRequestedFilterWithRequestSourceKinds(
            filterURI.wc_str(),
            COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL,
            COREWEBVIEW2_WEB_RESOURCE_REQUEST_SOURCE_KINDS_ALL);
        if (FAILED(hr))
            wxLogApiError("AddWebResourceRequestedFilterWithRequestSourceKinds", hr);
    }
    else
    {
        HRESULT hr = m_webView->AddWebResourceRequestedFilter(
            filterURI.wc_str(),
            COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
        if (FAILED(hr))
            wxLogApiError("AddWebResourceRequestedFilter", hr);
    }
}

ICoreWebView2Settings* wxWebViewEdgeImpl::GetSettings()
{
    if (!m_webView)
        return nullptr;

    ICoreWebView2Settings* settings;
    HRESULT hr = m_webView->get_Settings(&settings);
    if (FAILED(hr))
    {
        wxLogApiError("WebView2::get_Settings", hr);
        return nullptr;
    }

    return settings;
}

ICoreWebView2Settings3* wxWebViewEdgeImpl::GetSettings3()
{
    ICoreWebView2Settings3* settings3 = nullptr;
    wxCOMPtr<ICoreWebView2Settings> settings(GetSettings());
    if (settings)
    {
        HRESULT hr = settings->QueryInterface(IID_PPV_ARGS(&settings3));
        if (FAILED(hr))
        {
            wxLogApiError("WebView2::get_Settings3", hr);
            return nullptr;
        }
    }

    return settings3;
}

wxWebViewEdge::wxWebViewEdge():
    m_impl(new wxWebViewEdgeImpl(this))
{

}

wxWebViewEdge::wxWebViewEdge(const wxWebViewConfiguration& config):
    m_impl(new wxWebViewEdgeImpl(this, config))
{
}

wxWebViewEdge::wxWebViewEdge(wxWindow* parent,
    wxWindowID id,
    const wxString& url,
    const wxPoint& pos,
    const wxSize& size,
    long style,
    const wxString& name):
    m_impl(new wxWebViewEdgeImpl(this))
{
    Create(parent, id, url, pos, size, style, name);
}

wxWebViewEdge::~wxWebViewEdge()
{
    Unbind(wxEVT_SIZE, &wxWebViewEdge::OnSize, this);
    Unbind(wxEVT_SET_FOCUS, &wxWebViewEdge::OnSetFocus, this);
    wxWindow* topLevelParent = wxGetTopLevelParent(this);
    if (topLevelParent)
        topLevelParent->Unbind(wxEVT_ICONIZE, &wxWebViewEdge::OnTopLevelParentIconized, this);
    Unbind(wxEVT_SHOW, &wxWebViewEdge::OnShow, this);
    delete m_impl;
}

bool wxWebViewEdge::Create(wxWindow* parent,
    wxWindowID id,
    const wxString& url,
    const wxPoint& pos,
    const wxSize& size,
    long style,
    const wxString& name)
{
    if (!wxWebViewEdgeImpl::Initialize())
        return false;

    if (!wxControl::Create(parent, id, pos, size, style,
        wxDefaultValidator, name))
    {
        return false;
    }

    if (!m_impl->Create())
        return false;
    Bind(wxEVT_SIZE, &wxWebViewEdge::OnSize, this);
    Bind(wxEVT_SET_FOCUS, &wxWebViewEdge::OnSetFocus, this);
    wxWindow* topLevelParent = wxGetTopLevelParent(this);
    if (topLevelParent)
        topLevelParent->Bind(wxEVT_ICONIZE, &wxWebViewEdge::OnTopLevelParentIconized, this);
    Bind(wxEVT_SHOW, &wxWebViewEdge::OnShow, this);

    LoadURL(url);
    return true;
}

void wxWebViewEdge::OnSize(wxSizeEvent& event)
{
    m_impl->UpdateBounds();
    event.Skip();
}

void wxWebViewEdge::OnSetFocus(wxFocusEvent& event)
{
    if (m_impl && m_impl->m_webViewController)
        m_impl->m_webViewController->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
    event.Skip();
}

void wxWebViewEdge::OnTopLevelParentIconized(wxIconizeEvent& event)
{
    if (m_impl && m_impl->m_webViewController)
        m_impl->m_webViewController->put_IsVisible(!event.IsIconized());
    event.Skip();
}

void wxWebViewEdge::OnShow(wxShowEvent& event)
{
    if ( m_impl && m_impl->m_webViewController )
    {
        m_impl->m_webViewController->put_IsVisible(event.IsShown());
        // Force a refresh by refreshing its paint area
        if ( event.IsShown() )
        {
            // put_Bounds is a no-op when the rect is unchanged, so collapse to
            // zero first to guarantee a bounds change that forces a repaint
            m_impl->m_webViewController->put_Bounds(RECT{});
            CallAfter([this]
            {
                if ( m_impl && m_impl->m_webViewController )
                    m_impl->UpdateBounds();
            });
        }
    }
    event.Skip();
}

void wxWebViewEdge::LoadURL(const wxString& url)
{
    if (!m_impl->m_webView)
    {
        m_impl->m_pendingPage.clear();
        m_impl->m_pendingURL = url;
        return;
    }
    wxString navURL = url;
    if (!m_impl->m_handlers.empty())
    {
        // Emulate custom protocol support for LoadURL()
        for (const auto& kv : m_impl->m_handlers)
        {
            wxString scheme = kv.second->GetName() + ":";
            if (navURL.StartsWith(scheme))
            {
                navURL.Remove(0, scheme.Length());
                navURL.insert(0, "https://" + kv.second->GetVirtualHost() + "/");
                break;
            }
        }
    }
    HRESULT hr = m_impl->m_webView->Navigate(navURL.wc_str());
    if (FAILED(hr))
        wxLogApiError("WebView2::Navigate", hr);
}

void wxWebViewEdge::LoadHistoryItem(wxSharedPtr<wxWebViewHistoryItem> item)
{
    int pos = -1;
    for (unsigned int i = 0; i < m_impl->m_historyList.size(); i++)
    {
        //We compare the actual pointers to find the correct item
        if (m_impl->m_historyList[i].get() == item.get())
            pos = i;
    }
    wxASSERT_MSG(pos != wxSsize(m_impl->m_historyList), "invalid history item");
    m_impl->m_historyLoadingFromList = true;
    LoadURL(item->GetUrl());
    m_impl->m_historyPosition = pos;
}

wxVector<wxSharedPtr<wxWebViewHistoryItem> > wxWebViewEdge::GetBackwardHistory()
{
    wxVector<wxSharedPtr<wxWebViewHistoryItem> > backhist;
    //As we don't have std::copy or an iterator constructor in the wxwidgets
    //native vector we construct it by hand
    for (int i = 0; i < m_impl->m_historyPosition; i++)
    {
        backhist.push_back(m_impl->m_historyList[i]);
    }
    return backhist;
}

wxVector<wxSharedPtr<wxWebViewHistoryItem> > wxWebViewEdge::GetForwardHistory()
{
    wxVector<wxSharedPtr<wxWebViewHistoryItem> > forwardhist;
    //As we don't have std::copy or an iterator constructor in the wxwidgets
    //native vector we construct it by hand
    for (int i = m_impl->m_historyPosition + 1; i < wxSsize(m_impl->m_historyList); i++)
    {
        forwardhist.push_back(m_impl->m_historyList[i]);
    }
    return forwardhist;
}

bool wxWebViewEdge::CanGoForward() const
{
    if (m_impl->m_historyEnabled)
        return m_impl->m_historyPosition != wxSsize(m_impl->m_historyList) - 1;
    else
        return false;
}

bool wxWebViewEdge::CanGoBack() const
{
    if (m_impl->m_historyEnabled)
        return m_impl->m_historyPosition > 0;
    else
        return false;
}

void wxWebViewEdge::GoBack()
{
    LoadHistoryItem(m_impl->m_historyList[m_impl->m_historyPosition - 1]);
}

void wxWebViewEdge::GoForward()
{
    LoadHistoryItem(m_impl->m_historyList[m_impl->m_historyPosition + 1]);
}

void wxWebViewEdge::ClearHistory()
{
    m_impl->m_historyList.clear();
    m_impl->m_historyPosition = -1;
}

void wxWebViewEdge::EnableHistory(bool enable)
{
    m_impl->m_historyEnabled = enable;
    m_impl->m_historyList.clear();
    m_impl->m_historyPosition = -1;
}

void wxWebViewEdge::Stop()
{
    if (m_impl->m_webView)
        m_impl->m_webView->Stop();
}

void wxWebViewEdge::Reload(wxWebViewReloadFlags WXUNUSED(flags))
{
    if (m_impl->m_webView)
        m_impl->m_webView->Reload();
}

bool wxWebViewEdge::IsBusy() const
{
    return m_impl->m_isBusy;
}

wxString wxWebViewEdge::GetCurrentURL() const
{
    wxCoTaskMemPtr<wchar_t> uri;
    if (m_impl->m_webView && SUCCEEDED(m_impl->m_webView->get_Source(&uri)))
        return wxString(uri);
    else
        return wxString();
}

wxString wxWebViewEdge::GetCurrentTitle() const
{
    wxCoTaskMemPtr<wchar_t> title;
    if (m_impl->m_webView && SUCCEEDED(m_impl->m_webView->get_DocumentTitle(&title)))
        return wxString(title);
    else
        return wxString();
}

void wxWebViewEdge::SetZoomType(wxWebViewZoomType)
{
    // only wxWEBVIEW_ZOOM_TYPE_LAYOUT is supported
}

wxWebViewZoomType wxWebViewEdge::GetZoomType() const
{
    return wxWEBVIEW_ZOOM_TYPE_LAYOUT;
}

bool wxWebViewEdge::CanSetZoomType(wxWebViewZoomType type) const
{
    return (type == wxWEBVIEW_ZOOM_TYPE_LAYOUT);
}

void wxWebViewEdge::Print()
{
    RunScript("window.print();");
}

#if wxUSE_PRINTING_ARCHITECTURE
#include "wx/cmndata.h"
#include "wx/paper.h"

void wxWebViewEdge::Print(const wxPrintData& printData, int flags)
{
    if (!m_impl->m_webView)
    {
        wxWebView::Print(printData, flags);
        return;
    }

    // Try to use ICoreWebView2_16::Print with ICoreWebView2PrintSettings
    wxCOMPtr<ICoreWebView2_16> webView16;
    if (FAILED(m_impl->m_webView->QueryInterface(IID_PPV_ARGS(&webView16))))
    {
        // Fallback to default print
        Print();
        return;
    }

    wxCOMPtr<ICoreWebView2Environment6> environment6;
    if (FAILED(m_impl->m_webViewEnvironment->QueryInterface(IID_PPV_ARGS(&environment6))))
    {
        Print();
        return;
    }

    wxCOMPtr<ICoreWebView2PrintSettings> printSettings;
    HRESULT hr = environment6->CreatePrintSettings(&printSettings);
    if (FAILED(hr))
    {
        wxLogApiError("CreatePrintSettings", hr);
        Print();
        return;
    }

    // Set orientation
    printSettings->put_Orientation(
        printData.GetOrientation() == wxLANDSCAPE
            ? COREWEBVIEW2_PRINT_ORIENTATION_LANDSCAPE
            : COREWEBVIEW2_PRINT_ORIENTATION_PORTRAIT);

    // Set paper size (convert from tenths of mm to inches)
    wxSize paperSizeTenthsMM = wxThePrintPaperDatabase->GetSize(printData.GetPaperId());
    if (paperSizeTenthsMM.x > 0 && paperSizeTenthsMM.y > 0)
    {
        double widthInches = paperSizeTenthsMM.x / 254.0;
        double heightInches = paperSizeTenthsMM.y / 254.0;
        printSettings->put_PageWidth(widthInches);
        printSettings->put_PageHeight(heightInches);
    }

    // Set header/footer
    printSettings->put_ShouldPrintHeaderAndFooter(
        (flags & wxWEBVIEW_PRINT_HIDE_HEADER_FOOTER) ? FALSE : TRUE);

    // Try ICoreWebView2PrintSettings2 for extended settings
    wxCOMPtr<ICoreWebView2PrintSettings2> printSettings2;
    if (SUCCEEDED(printSettings->QueryInterface(IID_PPV_ARGS(&printSettings2))))
    {
        // Copies
        int copies = printData.GetNoCopies();
        if (copies > 0)
            printSettings2->put_Copies(copies);

        // Collation
        if (printData.GetCollate())
            printSettings2->put_Collation(COREWEBVIEW2_PRINT_COLLATION_COLLATED);

        // Duplex
        switch (printData.GetDuplex())
        {
            case wxDUPLEX_SIMPLEX:
                printSettings2->put_Duplex(COREWEBVIEW2_PRINT_DUPLEX_ONE_SIDED);
                break;
            case wxDUPLEX_HORIZONTAL:
                printSettings2->put_Duplex(COREWEBVIEW2_PRINT_DUPLEX_TWO_SIDED_SHORT_EDGE);
                break;
            case wxDUPLEX_VERTICAL:
                printSettings2->put_Duplex(COREWEBVIEW2_PRINT_DUPLEX_TWO_SIDED_LONG_EDGE);
                break;
        }

        // Color mode
        if (!printData.GetColour())
            printSettings2->put_ColorMode(COREWEBVIEW2_PRINT_COLOR_MODE_GRAYSCALE);
    }

    // Print with settings (no callback needed for now)
    hr = webView16->Print(printSettings,
        Callback<ICoreWebView2PrintCompletedHandler>(
            [](HRESULT errorCode, COREWEBVIEW2_PRINT_STATUS) -> HRESULT
            {
                if (FAILED(errorCode))
                    wxLogApiError("WebView2::Print", errorCode);
                return S_OK;
            }).Get());

    if (FAILED(hr))
        wxLogApiError("ICoreWebView2_16::Print", hr);
}
#endif // wxUSE_PRINTING_ARCHITECTURE

bool wxWebViewEdge::DoCallPrintToPdf(const wxString& filePath, ICoreWebView2PrintSettings* printSettings)
{
    wxCOMPtr<ICoreWebView2_7> webView7;
    if (FAILED(m_impl->m_webView->QueryInterface(IID_PPV_ARGS(&webView7))))
    {
        wxLogError(_("PDF export requires a newer version of the WebView2 runtime."));
        return false;
    }

    const wxString filePathCopy = filePath;
    HRESULT hr = webView7->PrintToPdf(
        filePath.wc_str(),
        printSettings,
        Callback<ICoreWebView2PrintToPdfCompletedHandler>(
            [this, filePathCopy](HRESULT errorCode, BOOL isSuccessful) -> HRESULT
            {
                wxWebViewEvent* event = new wxWebViewEvent(wxEVT_WEBVIEW_PDF_SAVED, GetId(), filePathCopy, wxString());
                event->SetInt((SUCCEEDED(errorCode) && isSuccessful) ? 1 : 0);
                event->SetEventObject(this);
                QueueEvent(event);
                return S_OK;
            }).Get());

    if (FAILED(hr))
    {
        wxLogApiError("ICoreWebView2_7::PrintToPdf", hr);
        return false;
    }
    return true;
}

bool wxWebViewEdge::PrintToPDF(const wxString& filePath)
{
    if (!m_impl->m_webView)
        return false;

    return DoCallPrintToPdf(filePath, nullptr);
}

#if wxUSE_PRINTING_ARCHITECTURE
bool wxWebViewEdge::PrintToPDF(const wxString& filePath, const wxPrintData& printData)
{
    if (!m_impl->m_webView)
        return false;

    wxCOMPtr<ICoreWebView2Environment6> environment6;
    if (FAILED(m_impl->m_webViewEnvironment->QueryInterface(IID_PPV_ARGS(&environment6))))
        return PrintToPDF(filePath);

    wxCOMPtr<ICoreWebView2PrintSettings> printSettings;
    HRESULT hr = environment6->CreatePrintSettings(&printSettings);
    if (FAILED(hr))
    {
        wxLogApiError("CreatePrintSettings", hr);
        return PrintToPDF(filePath);
    }

    printSettings->put_Orientation(
        printData.GetOrientation() == wxLANDSCAPE
            ? COREWEBVIEW2_PRINT_ORIENTATION_LANDSCAPE
            : COREWEBVIEW2_PRINT_ORIENTATION_PORTRAIT);

    wxSize paperSizeTenthsMM = wxThePrintPaperDatabase->GetSize(printData.GetPaperId());
    if (paperSizeTenthsMM.x > 0 && paperSizeTenthsMM.y > 0)
    {
        double widthInches = paperSizeTenthsMM.x / 254.0;
        double heightInches = paperSizeTenthsMM.y / 254.0;
        printSettings->put_PageWidth(widthInches);
        printSettings->put_PageHeight(heightInches);
    }

    printSettings->put_ShouldPrintHeaderAndFooter(FALSE);

    return DoCallPrintToPdf(filePath, printSettings);
}
#endif // wxUSE_PRINTING_ARCHITECTURE

float wxWebViewEdge::GetZoomFactor() const
{
    if ( !m_impl->m_webViewController )
        return 1.0f;

    double zoomFactor = 1.0;
    m_impl->m_webViewController->get_ZoomFactor(&zoomFactor);
    return zoomFactor;
}

void wxWebViewEdge::SetZoomFactor(float zoom)
{
    if ( m_impl->m_webViewController )
        m_impl->m_webViewController->put_ZoomFactor(double(zoom));
}

bool wxWebViewEdge::CanUndo() const
{
    return QueryCommandEnabled("undo");
}

bool wxWebViewEdge::CanRedo() const
{
    return QueryCommandEnabled("redo");
}

void wxWebViewEdge::Undo()
{
    ExecCommand("undo");
}

void wxWebViewEdge::Redo()
{
    ExecCommand("redo");
}

//Editing functions
void wxWebViewEdge::SetEditable(bool WXUNUSED(enable))
{
    wxLogError("Not available");
}

bool wxWebViewEdge::IsEditable() const
{
    return false;
}

void wxWebViewEdge::EnableContextMenu(bool enable)
{
    wxCOMPtr<ICoreWebView2Settings> settings(m_impl->GetSettings());
    if (settings)
        settings->put_AreDefaultContextMenusEnabled(enable);
    else
        m_impl->m_pendingContextMenuEnabled = enable ? 1 : 0;
}

bool wxWebViewEdge::IsContextMenuEnabled() const
{
    wxCOMPtr<ICoreWebView2Settings> settings(m_impl->GetSettings());
    if (settings)
    {
        BOOL menusEnabled = TRUE;
        settings->get_AreDefaultContextMenusEnabled(&menusEnabled);

        if (!menusEnabled)
            return false;
    }
    return true;
}

void wxWebViewEdge::EnableAccessToDevTools(bool enable)
{
    wxCOMPtr<ICoreWebView2Settings> settings(m_impl->GetSettings());
    if (settings)
        settings->put_AreDevToolsEnabled(enable);
    else
        m_impl->m_pendingAccessToDevToolsEnabled = enable ? 1 : 0;
}

bool wxWebViewEdge::ShowDevTools()
{
    if ( !m_impl->m_webView )
        return false;

    const HRESULT hr = m_impl->m_webView->OpenDevToolsWindow();
    if ( FAILED(hr) )
    {
        wxLogApiError("ICoreWebView2::OpenDevToolsWindow", hr);
        return false;
    }

    return true;
}

bool wxWebViewEdge::IsAccessToDevToolsEnabled() const
{
    wxCOMPtr<ICoreWebView2Settings> settings(m_impl->GetSettings());
    if (settings)
    {
        BOOL devToolsEnabled = TRUE;
        settings->get_AreDevToolsEnabled(&devToolsEnabled);

        if (!devToolsEnabled)
            return false;
    }

    return true;
}

void wxWebViewEdge::EnableBrowserAcceleratorKeys(bool enable)
{
    wxCOMPtr<ICoreWebView2Settings3> settings(m_impl->GetSettings3());
    if (settings)
        settings->put_AreBrowserAcceleratorKeysEnabled(enable);
    else
        m_impl->m_pendingEnableBrowserAcceleratorKeys = enable ? 1 : 0;
}

bool wxWebViewEdge::AreBrowserAcceleratorKeysEnabled() const
{
    wxCOMPtr<ICoreWebView2Settings3> settings(m_impl->GetSettings3());
    if (settings)
    {
        BOOL browserAcceleratorKeysEnabled = TRUE;
        settings->get_AreBrowserAcceleratorKeysEnabled(&browserAcceleratorKeysEnabled);

        if (!browserAcceleratorKeysEnabled)
            return false;
    }

    return true;
}


bool wxWebViewEdge::SetUserAgent(const wxString& userAgent)
{
    wxCOMPtr<ICoreWebView2Settings3> settings(m_impl->GetSettings3());
    if (settings)
        return SUCCEEDED(settings->put_UserAgent(userAgent.wc_str()));
    else
        m_impl->m_pendingUserAgent = userAgent;

    return true;
}

wxString wxWebViewEdge::GetUserAgent() const
{
    wxCOMPtr<ICoreWebView2Settings3> settings(m_impl->GetSettings3());
    if (settings)
    {
        wxCoTaskMemPtr<wchar_t> userAgent;
        if (SUCCEEDED(settings->get_UserAgent(&userAgent)))
            return wxString(userAgent);
    }

    return wxString{};
}


bool wxWebViewEdge::SetProxy(const wxString& proxy)
{
    wxCHECK_MSG(!m_impl->m_webViewController, false,
                "Proxy must be set before calling Create()");

    auto configImpl = static_cast<wxWebViewConfigurationImplEdge*>(m_impl->m_config.GetImpl());

    return configImpl->SetProxy(proxy);
}

#if wxUSE_DATETIME
bool wxWebViewEdge::ClearBrowsingData(int types, wxDateTime since)
{
    if ( !m_impl->m_webView )
        return false;

    wxCOMPtr<ICoreWebView2_13> webView13;
    if (FAILED(m_impl->m_webView->QueryInterface(IID_PPV_ARGS(&webView13))))
        return false;
    wxCOMPtr<ICoreWebView2Profile> profile;
    if (FAILED(webView13->get_Profile(&profile)))
        return false;
    wxCOMPtr<ICoreWebView2Profile2> profile2;
    if (FAILED(profile->QueryInterface(IID_PPV_ARGS(&profile2))))
        return false;

    int dataKinds = 0;
    if (types & wxWEBVIEW_BROWSING_DATA_ALL)
    {
        dataKinds = COREWEBVIEW2_BROWSING_DATA_KINDS_ALL_PROFILE;
    }
    else
    {
        if (types & wxWEBVIEW_BROWSING_DATA_CACHE)
            dataKinds |= COREWEBVIEW2_BROWSING_DATA_KINDS_DISK_CACHE;

        // This makes the code a bit more complicated, but prefer to use "ALL
        // SITE" if we want to delete both cookies and DOM storage because this
        // will include any other kind of data that may be added in the future.
        switch ( types & (wxWEBVIEW_BROWSING_DATA_COOKIES |
                          wxWEBVIEW_BROWSING_DATA_DOM_STORAGE) )
        {
            case wxWEBVIEW_BROWSING_DATA_COOKIES:
                dataKinds |= COREWEBVIEW2_BROWSING_DATA_KINDS_COOKIES;
                break;

            case wxWEBVIEW_BROWSING_DATA_DOM_STORAGE:
                dataKinds |= COREWEBVIEW2_BROWSING_DATA_KINDS_ALL_DOM_STORAGE;
                break;

            case wxWEBVIEW_BROWSING_DATA_COOKIES | wxWEBVIEW_BROWSING_DATA_DOM_STORAGE:
                dataKinds |= COREWEBVIEW2_BROWSING_DATA_KINDS_ALL_SITE;
                break;
        }

        if (types & wxWEBVIEW_BROWSING_DATA_OTHER)
        {
            // All the other kinds not already mentioned above.
            dataKinds |= COREWEBVIEW2_BROWSING_DATA_KINDS_BROWSING_HISTORY |
                         COREWEBVIEW2_BROWSING_DATA_KINDS_SETTINGS |
                         COREWEBVIEW2_BROWSING_DATA_KINDS_DOWNLOAD_HISTORY |
                         COREWEBVIEW2_BROWSING_DATA_KINDS_GENERAL_AUTOFILL |
                         COREWEBVIEW2_BROWSING_DATA_KINDS_PASSWORD_AUTOSAVE;
        }
    }

    profile2->ClearBrowsingDataInTimeRange(
        (COREWEBVIEW2_BROWSING_DATA_KINDS) dataKinds,
        (double) (since.IsValid() ? since.GetTicks() : 0),
        (double) wxDateTime::Now().GetTicks(),
        Callback<ICoreWebView2ClearBrowsingDataCompletedHandler>(
            [this](HRESULT error) -> HRESULT
        {
            wxWebViewEvent event(wxEVT_WEBVIEW_BROWSING_DATA_CLEARED, GetId(), wxString(), wxString());
            event.SetInt(SUCCEEDED(error) ? 1 : 0);
            event.SetEventObject(this);
            AddPendingEvent(event);
            return S_OK;
        }).Get());

    return true;
}
#endif // wxUSE_DATETIME

void *wxWebViewEdge::GetNativeBackend() const
{
    return m_impl->m_webView;
}

void wxWebViewEdge::MSWSetBrowserExecutableDir(const wxString & path)
{
    wxWebViewConfigurationImplEdge::ms_browserExecutableDir = path;
}

bool wxWebViewEdge::RunScript(const wxString& javascript, wxString* output) const
{
    wxCHECK_MSG(!m_impl->m_inEventCallback, false,
        "RunScript() cannot be used during event callbacks. Consider using RunScriptAsync()");
    return wxWebView::RunScript(javascript, output);
}

void wxWebViewEdge::RunScriptAsync(const wxString& javascript, void* clientData) const
{
    if (!m_impl->m_webView)
    {
        SendScriptResult(clientData, false, "");
        return; // TODO: postpone execution
    }

    wxJSScriptWrapper wrapJS(javascript, wxJSScriptWrapper::JS_OUTPUT_STRING);

    // Start script execution
    HRESULT executionResult = m_impl->m_webView->ExecuteScript(wrapJS.GetWrappedCode().wc_str(), Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
        [this, clientData](HRESULT error, PCWSTR result) -> HRESULT
    {
        // Handle script execution callback
        if (error == S_OK)
        {
            wxString scriptDecodedResult;
            // Try to decode JSON string or return original
            // result if it's not a valid JSON string
            if (!wxJSON::DecodeString(result, &scriptDecodedResult))
                scriptDecodedResult = result;

            wxString scriptExtractedOutput;
            bool success = wxJSScriptWrapper::ExtractOutput(scriptDecodedResult, &scriptExtractedOutput);
            SendScriptResult(clientData, success, scriptExtractedOutput);
        }
        else
        {
            SendScriptResult(clientData, false, wxString::Format("%s (0x%08lx)",
                wxSysErrorMsgStr(error), error));
        }

        return S_OK;
    }).Get());
    if (FAILED(executionResult))
    {
        SendScriptResult(clientData, false, wxString::Format("%s (0x%08lx)",
            wxSysErrorMsgStr(executionResult), executionResult));
    }
}

bool wxWebViewEdge::AddScriptMessageHandler(const wxString& name)
{
    // Edge only supports a single message handler
    if (!m_impl->m_scriptMsgHandlerName.empty())
        return false;

    m_impl->m_scriptMsgHandlerName = name;
    m_impl->UpdateWebMessageHandler();

    return true;
}

bool wxWebViewEdge::RemoveScriptMessageHandler(const wxString& WXUNUSED(name))
{
    m_impl->m_scriptMsgHandlerName.clear();
    m_impl->UpdateWebMessageHandler();
    return true;
}

HRESULT wxWebViewEdgeImpl::OnAddScriptToExecuteOnDocumentedCreatedCompleted(HRESULT errorCode, LPCWSTR id)
{
    if (SUCCEEDED(errorCode))
        m_userScriptIds.push_back(id);
    return S_OK;
}

bool wxWebViewEdge::AddUserScript(const wxString& javascript,
    wxWebViewUserScriptInjectionTime injectionTime)
{
    // Currently only AT_DOCUMENT_START is supported
    if (injectionTime != wxWEBVIEW_INJECT_AT_DOCUMENT_START)
        return false;

    if (m_impl->m_webView)
    {
        HRESULT hr = m_impl->m_webView->AddScriptToExecuteOnDocumentCreated(javascript.wc_str(),
            Callback<ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler>(m_impl,
            &wxWebViewEdgeImpl::OnAddScriptToExecuteOnDocumentedCreatedCompleted).Get());
        if (FAILED(hr))
            return false;
    }
    else
        m_impl->m_pendingUserScripts.push_back(javascript);

    return true;
}

void wxWebViewEdge::RemoveAllUserScripts()
{
    m_impl->m_pendingUserScripts.clear();
    for (auto& scriptId : m_impl->m_userScriptIds)
    {
        HRESULT hr = m_impl->m_webView->RemoveScriptToExecuteOnDocumentCreated(scriptId.wc_str());
        if (FAILED(hr))
            wxLogApiError("RemoveScriptToExecuteOnDocumentCreated", hr);
    }
    m_impl->m_userScriptIds.clear();
}

void wxWebViewEdge::RegisterHandler(wxSharedPtr<wxWebViewHandler> handler)
{
    wxString handlerHost = handler->GetVirtualHost();
    m_impl->m_handlers[handlerHost] = handler;

    if (m_impl->m_webView)
    {
        // Register filter for virtual host URLs (e.g., *://memory.wxsite/*)
        wxString filterURI = wxString::Format("*://%s/*", handlerHost);
        m_impl->AddWebResourceRequestedFilter(filterURI);

        // Also register filter for scheme URLs (e.g., memory:*)
        // This is needed for resources referenced in HTML like <img src='memory:logo.png'>
        wxString schemeFilter = handler->GetName() + ":*";
        m_impl->AddWebResourceRequestedFilter(schemeFilter);
    }
}

void wxWebViewEdge::DoSetPage(const wxString& html, const wxString& WXUNUSED(baseUrl))
{
    if (!m_impl->m_webView)
    {
        m_impl->m_pendingPage = html;
        m_impl->m_pendingURL.clear();
        return;
    }
    HRESULT hr = m_impl->m_webView->NavigateToString(html.wc_str());
    if (FAILED(hr))
        wxLogApiError("WebView2::NavigateToString", hr);
}

// wxWebViewFactoryEdge

wxWebView* wxWebViewFactoryEdge::CreateWithConfig(const wxWebViewConfiguration& config)
{
    return new wxWebViewEdge(config);
}

bool wxWebViewFactoryEdge::IsAvailable()
{
    return wxWebViewEdgeImpl::Initialize();
}

wxVersionInfo wxWebViewFactoryEdge::GetVersionInfo(wxVersionContext context)
{
    switch ( context )
    {
        case wxVersionContext::BuildTime:
            // There is no build-time version for this backend.
            break;

        case wxVersionContext::RunTime:
            long major = 0,
                 minor = 0,
                 micro = 0,
                 revision = 0;

            if (wxWebViewEdgeImpl::Initialize())
            {
                wxCoTaskMemPtr<wchar_t> nativeVersionStr;
                HRESULT hr = wxGetAvailableCoreWebView2BrowserVersionString(
                    wxWebViewConfigurationImplEdge::ms_browserExecutableDir.wc_str(), &nativeVersionStr);
                if (SUCCEEDED(hr) && nativeVersionStr)
                {
                    wxStringTokenizer tk(wxString(nativeVersionStr), ". ");
                    // Ignore the return value because if the version component is missing
                    // or invalid (i.e. non-numeric), the only thing we can do is to ignore
                    // it anyhow.
                    tk.GetNextToken().ToLong(&major);
                    tk.GetNextToken().ToLong(&minor);
                    tk.GetNextToken().ToLong(&micro);
                    tk.GetNextToken().ToLong(&revision);
                }
            }

            return wxVersionInfo("Microsoft Edge WebView2", major, minor, micro, revision);
    }

    return {};
}

wxWebViewConfiguration wxWebViewFactoryEdge::CreateConfiguration()
{
    return wxWebViewConfiguration(wxWebViewBackendEdge, new wxWebViewConfigurationImplEdge);
}

// ----------------------------------------------------------------------------
// Module ensuring all global/singleton objects are destroyed on shutdown.
// ----------------------------------------------------------------------------

class wxWebViewEdgeModule : public wxModule
{
public:
    wxWebViewEdgeModule()
    {
    }

    virtual bool OnInit() override
    {
        return true;
    }

    virtual void OnExit() override
    {
        wxWebViewEdgeImpl::Uninitialize();
    }

private:
    wxDECLARE_DYNAMIC_CLASS(wxWebViewEdgeModule);
};

wxIMPLEMENT_DYNAMIC_CLASS(wxWebViewEdgeModule, wxModule);

#endif // wxUSE_WEBVIEW && wxUSE_WEBVIEW_EDGE
