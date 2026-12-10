/////////////////////////////////////////////////////////////////////////////
// Name:        wx/osx/dialog.h
// Purpose:     wxDialog class
// Author:      Stefan Csomor
// Created:     1998-01-01
// Copyright:   (c) Stefan Csomor
// Licence:     wxWindows licence
/////////////////////////////////////////////////////////////////////////////

#ifndef _WX_DIALOG_H_
#define _WX_DIALOG_H_

#include "wx/panel.h"

class WXDLLIMPEXP_FWD_CORE wxMacToolTip ;
class WXDLLIMPEXP_FWD_CORE wxModalEventLoop ;

// Dialog boxes
class WXDLLIMPEXP_CORE wxDialog : public wxDialogBase
{
    wxDECLARE_DYNAMIC_CLASS(wxDialog);

public:
    wxDialog() { Init(); }

    // Constructor with no modal flag - the new convention.
    wxDialog(wxWindow *parent, wxWindowID id,
             const wxString& title,
             const wxPoint& pos = wxDefaultPosition,
             const wxSize& size = wxDefaultSize,
             long style = wxDEFAULT_DIALOG_STYLE,
             const wxString& name = wxASCII_STR(wxDialogNameStr))
    {
        Init();
        Create(parent, id, title, pos, size, style, name);
    }

    bool Create(wxWindow *parent, wxWindowID id,
                const wxString& title,
                const wxPoint& pos = wxDefaultPosition,
                const wxSize& size = wxDefaultSize,
                long style = wxDEFAULT_DIALOG_STYLE,
                const wxString& name = wxASCII_STR(wxDialogNameStr));

    virtual ~wxDialog();

//    virtual bool Destroy();
    virtual bool Show(bool show = true) override;

    // return true if we're showing the dialog modally
    virtual bool IsModal() const override;

    // show the dialog modally and return the value passed to EndModal()
    virtual int ShowModal() override;

    virtual void ShowWindowModal() override;

    // may be called to terminate the dialog with the given return code
    virtual void EndModal(int retCode) override;

    static bool OSXHasModalDialogsOpen();
    void OSXBeginModalDialog();
    void OSXEndModalDialog();

#if wxOSX_USE_COCOA
    bool OSXGetWorksWhenModal();
    void OSXSetWorksWhenModal(bool worksWhenModal);
#endif

    // implementation
    // --------------

    wxWindowMode GetModality() const override;

#if wxOSX_USE_COCOA_OR_IPHONE
    virtual void ModalFinishedCallback(void* WXUNUSED(panel), int WXUNUSED(returnCode)) {}
#endif

protected:
    // show window modal dialog
    void DoShowWindowModal();

    // end window modal dialog.
    void EndWindowModal();

#if wxOSX_USE_COCOA
    // Finish a native panel shown as a sheet before notifying the caller.
    void OSXFinishModalSheet(WXWindow sheet);
#endif

    // mac also takes command-period as cancel
    virtual bool IsEscapeKey(const wxKeyEvent& event) override;


    wxWindowMode m_modality;

    wxModalEventLoop* m_eventLoop;

private:
    void Init();

    static wxVector<wxDialog*> s_modalStack;
#if wxOSX_USE_COCOA
    static wxVector<bool> s_modalWorksStack;
#endif
};

#endif
    // _WX_DIALOG_H_
