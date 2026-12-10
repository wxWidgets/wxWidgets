/////////////////////////////////////////////////////////////////////////////
// Name:        src/osx/cocoa/checkbox.mm
// Purpose:     wxCheckBox
// Author:      Stefan Csomor
// Created:     2008-08-20
// Copyright:   (c) Stefan Csomor
// Licence:       wxWindows licence
/////////////////////////////////////////////////////////////////////////////

#include "wx/wxprec.h"

#if wxUSE_CHECKBOX

#include "wx/checkbox.h"
#include "wx/osx/private.h"

namespace
{

// Sets the side of the check box image and the text alignment of a check box
// from its wxALIGN_RIGHT style and its layout direction: as in wxGTK, the box
// is on the right in RTL windows unless wxALIGN_RIGHT moves it to the left.
//
// Explicit left and right positions are used instead of the leading/trailing
// ones as the latter are not available in all the supported macOS versions.
void wxOSXSetCheckBoxSides(NSButton* v, long style, bool rtl)
{
    const bool boxOnRight = ((style & wxALIGN_RIGHT) != 0) != rtl;
    [v setImagePosition: boxOnRight ? NSImageRight : NSImageLeft];
    [v setAlignment: boxOnRight ? NSRightTextAlignment : NSLeftTextAlignment];
}

class wxCheckBoxCocoaImpl : public wxWidgetCocoaImpl
{
public:
    wxCheckBoxCocoaImpl(wxWindowMac* peer, WXWidget w, long style)
        : wxWidgetCocoaImpl(peer, w),
          m_style(style)
    {
    }

    virtual void SetLayoutDirection(wxLayoutDirection dir) override
    {
        wxWidgetCocoaImpl::SetLayoutDirection(dir);

        wxOSXSetCheckBoxSides((NSButton*)GetWXWidget(), m_style,
                              dir == wxLayout_RightToLeft);
    }

private:
    const long m_style;
};

} // anonymous namespace

wxWidgetImplType* wxWidgetImpl::CreateCheckBox( wxWindowMac* wxpeer,
                                    wxWindowMac* WXUNUSED(parent),
                                    wxWindowID WXUNUSED(id),
                                    const wxString& WXUNUSED(label),
                                    const wxPoint& pos,
                                    const wxSize& size,
                                    long style,
                                    long WXUNUSED(extraStyle))
{
    NSRect r = wxOSXGetFrameForControl( wxpeer, pos , size ) ;
    wxNSButton* v = [[wxNSButton alloc] initWithFrame:r];

    [v setButtonType:NSSwitchButton];
    if (style & wxCHK_3STATE)
        [v setAllowsMixedState:YES];
    wxOSXSetCheckBoxSides(v, style, false);

    wxWidgetCocoaImpl* c = new wxCheckBoxCocoaImpl( wxpeer, v, style );
    return c;
}

#endif
