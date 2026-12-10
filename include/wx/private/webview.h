///////////////////////////////////////////////////////////////////////////////
// Name:        wx/private/webview.h
// Purpose:     wxWebView implementation classes
// Author:      Tobias Taschner
// Created:     2023-03-16
// Copyright:   (c) 2023 wxWidgets development team
// Licence:     wxWindows licence
///////////////////////////////////////////////////////////////////////////////

#ifndef _WX_PRIVATE_WEBVIEW_H_
#define _WX_PRIVATE_WEBVIEW_H_

#include "wx/webview.h"

inline bool wxWebViewShouldDownload(wxWebView& view, const wxString& url)
{
    wxWebViewEvent event(wxEVT_WEBVIEW_DOWNLOAD_REQUESTED, view.GetId(), url, wxString());
    event.SetEventObject(&view);

    // downloads are forbidden by default:
    event.Veto();

    view.HandleWindowEvent(event);
    return event.IsAllowed();
}

class WXDLLIMPEXP_WEBVIEW wxWebViewConfigurationImpl
{
public:
    virtual ~wxWebViewConfigurationImpl() = default;
    virtual void* GetNativeConfiguration() const { return nullptr; }
    virtual void SetDataPath(const wxString& WXUNUSED(path)) {}
    virtual wxString GetDataPath() const { return wxString{}; }
    virtual bool EnablePersistentStorage(bool WXUNUSED(enable)) { return false; }
};

#endif // _WX_PRIVATE_WEBVIEW_H_
