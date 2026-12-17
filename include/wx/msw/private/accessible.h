///////////////////////////////////////////////////////////////////////////////
// Name:        wx/msw/private/accessible.h
// Purpose:     Accessible helpers for wxMSW owner-drawn controls
// Author:      Quin Gillespie
// Created:     2026-02-13
// Copyright:   (c) 2026 Quin Gillespie
// Licence:     wxWindows licence
///////////////////////////////////////////////////////////////////////////////

#ifndef _WX_PRIVATE_ACCESSIBLE_H_
#define _WX_PRIVATE_ACCESSIBLE_H_

#include "wx/access.h"

#if wxUSE_ACCESSIBILITY

// When controls such as wxCheckBox and wxRadioButton are switched to
// owner-drawn mode (e.g. to support custom foreground colours in dark mode),
// Windows replaces the native button style with BS_OWNERDRAW. The standard
// IAccessible implementation that Windows provides via
// CreateStdAccessibleObject() inspects the window style to determine the
// control role, so it reports owner-drawn controls as generic buttons.
//
// This base class provides the correct role (specified as the template
// parameter) and state (via virtual MSWGetCheckedState() function) for
// owner-drawn controls.
//
// Note that it only takes effect when the control is actually owner-drawn;
// otherwise it returns wxACC_NOT_IMPLEMENTED to fall back to the standard
// Windows accessible.
template <class TControl, wxAccRole Role>
class wxOwnerDrawnAccessible : public wxWindowAccessible
{
public:
    explicit wxOwnerDrawnAccessible(TControl* win)
        : wxWindowAccessible(win)
    {
    }

    virtual wxAccStatus GetRole(int childId, wxAccRole* role) override
    {
        if ( childId != wxACC_SELF )
            return wxACC_NOT_IMPLEMENTED;

        TControl* const ctrl = wxStaticCast(GetWindow(), TControl);
        wxCHECK(ctrl, wxACC_FAIL);

        if ( !ctrl->MSWIsOwnerDrawn() )
            return wxACC_NOT_IMPLEMENTED;

        *role = Role;

        return wxACC_OK;
    }

    virtual wxAccStatus GetState(int childId, long* state) override
    {
        if ( childId != wxACC_SELF )
            return wxACC_NOT_IMPLEMENTED;

        TControl* const ctrl = wxStaticCast(GetWindow(), TControl);
        wxCHECK(ctrl, wxACC_FAIL);

        if ( !ctrl->MSWIsOwnerDrawn() )
            return wxACC_NOT_IMPLEMENTED;

        long st = 0;
        if ( !ctrl->IsEnabled() )
            st |= wxACC_STATE_SYSTEM_UNAVAILABLE;
        if ( !ctrl->IsShown() )
            st |= wxACC_STATE_SYSTEM_INVISIBLE;
        if ( ctrl->IsFocusable() )
            st |= wxACC_STATE_SYSTEM_FOCUSABLE;
        if ( ctrl->HasFocus() )
            st |= wxACC_STATE_SYSTEM_FOCUSED;

        st |= MSWGetCheckedState(ctrl);

        *state = st;
        return wxACC_OK;
    }

protected:
    // Return checked state flags (e.g. wxACC_STATE_SYSTEM_CHECKED) for the
    // current state of the control.
    virtual long MSWGetCheckedState(TControl* ctrl) const = 0;
};

// Some native controls, notably rich edit ones, have their own accessible
// object, which would be replaced by the one created by wxAccessible. This
// function sets the name of such a control using MSAA dynamic annotation
// instead, which keeps the native object, and does nothing and returns false
// if the control doesn't have its own accessible object. Passing an empty
// name removes the name set before.
bool wxMSWSetNativeAccessibleName(wxWindow* win, const wxString& name);

// Removes the name set by wxMSWSetNativeAccessibleName(), if any: must be
// called before destroying the window.
void wxMSWClearNativeAccessibleName(WXHWND hwnd);

#endif // wxUSE_ACCESSIBILITY

#endif // _WX_PRIVATE_ACCESSIBLE_H_
