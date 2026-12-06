/////////////////////////////////////////////////////////////////////////////
// Name:        src/gtk/checkbox.cpp
// Purpose:
// Author:      Robert Roebling
// Copyright:   (c) 1998 Robert Roebling
// Licence:     wxWindows licence
/////////////////////////////////////////////////////////////////////////////

// For compilers that support precompilation, includes "wx.h".
#include "wx/wxprec.h"

#if wxUSE_CHECKBOX

#include "wx/checkbox.h"
#include "wx/app.h"

#include "wx/gtk/private/wrapgtk.h"
#include "wx/gtk/private/eventsdisabler.h"

//-----------------------------------------------------------------------------
// data
//-----------------------------------------------------------------------------

extern bool           g_blockEventsOnDrag;

//-----------------------------------------------------------------------------
// "clicked"
//-----------------------------------------------------------------------------

extern "C" {
static void gtk_checkbox_toggled_callback(GtkWidget *widget, wxCheckBox *cb)
{
    if (g_blockEventsOnDrag) return;

    // Transitions for 3state checkbox must be done manually, GTK's checkbox
    // is 2state with additional "undetermined state" flag which isn't
    // changed automatically:
    if (cb->Is3State())
    {
        GtkToggleButton *toggle = GTK_TOGGLE_BUTTON(widget);

        // The 3 states cycle like this when clicked:
        // checked -> undetermined -> unchecked -> checked -> ...

        if (gtk_toggle_button_get_inconsistent(toggle))
        {
            // undetermined -> unchecked
            wxGtkEventsDisabler<wxCheckBox> noEvents(cb);
            gtk_toggle_button_set_active(toggle, false);
            gtk_toggle_button_set_inconsistent(toggle, false);
        }
        else if (!gtk_toggle_button_get_active(toggle))
        {
            if (cb->Is3rdStateAllowedForUser())
            {
                // checked -> undetermined
                gtk_toggle_button_set_inconsistent(toggle, true);
            }
            // else checked -> unchecked
        }
        // else unchecked -> checked
    }

    wxCommandEvent event(wxEVT_CHECKBOX, cb->GetId());
    event.SetInt(cb->Get3StateValue());
    event.SetEventObject(cb);
    cb->HandleWindowEvent(event);
}
}

//-----------------------------------------------------------------------------
// wxCheckBox
//-----------------------------------------------------------------------------

wxCheckBox::wxCheckBox()
{
    m_widgetCheckbox = nullptr;
}

wxCheckBox::~wxCheckBox()
{
    if (m_widgetCheckbox && m_widgetCheckbox != m_widget)
        GTKDisconnect(m_widgetCheckbox);
}

bool wxCheckBox::Create(wxWindow *parent,
                        wxWindowID id,
                        const wxString &label,
                        const wxPoint &pos,
                        const wxSize &size,
                        long style,
                        const wxValidator& validator,
                        const wxString &name )
{
    WXValidateStyle( &style );
    if (!PreCreation( parent, pos, size ) ||
        !CreateBase( parent, id, pos, size, style, validator, name ))
    {
        wxFAIL_MSG( wxT("wxCheckBox creation failed") );
        return false;
    }

    // Right-aligned checkbox is created exactly like the normal one and the
    // check mark is moved to the right of the label by flipping the layout
    // direction of the GTK widget, see SetLayoutDirection() below. This keeps
    // the label inside the button, so that clicking it toggles the checkbox
    // and it gets the focus rectangle, mnemonic handling, etc, as expected.
    m_widgetCheckbox = gtk_check_button_new_with_label("");
    m_widgetLabel = gtk_bin_get_child(GTK_BIN(m_widgetCheckbox));
    m_widget = m_widgetCheckbox;
    g_object_ref(m_widget);
    SetLabel( label );

#ifdef __WXGTK3__
    // Don't let GTK stretch the button beyond its natural size, otherwise the
    // clickable area (and the control as GTK sees it) extends far past the label.
    // START/END are relative to the widget's own text direction, which is
    // flipped for wxALIGN_RIGHT, so END is what keeps that one at the same edge.
    gtk_widget_set_halign(m_widgetLabel,
                          (style & wxALIGN_RIGHT) ? GTK_ALIGN_END
                                                  : GTK_ALIGN_START);
#endif // __WXGTK3__

    if ( style & wxNO_BORDER )
    {
        gtk_container_set_border_width(GTK_CONTAINER(m_widgetCheckbox), 0);
    }

    g_signal_connect (m_widgetCheckbox, "toggled",
                      G_CALLBACK (gtk_checkbox_toggled_callback), this);

    m_parent->DoAddChild( this );

    PostCreation(size);

    return true;
}

void wxCheckBox::SetLayoutDirection(wxLayoutDirection dir)
{
    if ( !HasFlag(wxALIGN_RIGHT) )
    {
        base_type::SetLayoutDirection(dir);
        return;
    }

    // GTK puts the check mark on the right in the RTL mode, which is exactly
    // what we want for wxALIGN_RIGHT in the (default) LTR layout. In an RTL
    // layout the check mark is already on the right by default, so we need to
    // do the opposite to put it on the left, which is what wxALIGN_RIGHT
    // means: "text on the left of the checkbox" is a mirror image of it.
    if ( dir == wxLayout_Default )
    {
        // Resolve the direction in the same way as the base class does.
        const wxWindow* const parent = GetParent();
        dir = parent ? parent->GetLayoutDirection()
                     : wxTheApp->GetLayoutDirection();

        if ( dir == wxLayout_Default )
            return;
    }

    base_type::SetLayoutDirection(dir == wxLayout_RightToLeft
                                    ? wxLayout_LeftToRight
                                    : wxLayout_RightToLeft);
}

wxLayoutDirection wxCheckBox::GetLayoutDirection() const
{
    const wxLayoutDirection dir = base_type::GetLayoutDirection();

    // Undo the flipping done in SetLayoutDirection() so that the layout
    // direction seen by the application is the logical one.
    if ( HasFlag(wxALIGN_RIGHT) )
    {
        if ( dir == wxLayout_RightToLeft )
            return wxLayout_LeftToRight;
        if ( dir == wxLayout_LeftToRight )
            return wxLayout_RightToLeft;
    }

    return dir;
}


void wxCheckBox::GTKRemoveBorder()
{
    // CSS added if the window has wxBORDER_NONE makes
    // checkbox look broken in the default GTK 3 theme
}

void wxCheckBox::GTKDisableEvents()
{
    g_signal_handlers_block_by_func(m_widgetCheckbox,
        (gpointer) gtk_checkbox_toggled_callback, this);
}

void wxCheckBox::GTKEnableEvents()
{
    g_signal_handlers_unblock_by_func(m_widgetCheckbox,
        (gpointer) gtk_checkbox_toggled_callback, this);
}

void wxCheckBox::SetValue( bool state )
{
    wxCHECK_RET( m_widgetCheckbox != nullptr, wxT("invalid checkbox") );

    DoSet3StateValue(state ? wxCHK_CHECKED : wxCHK_UNCHECKED);
}

bool wxCheckBox::GetValue() const
{
    wxCHECK_MSG( m_widgetCheckbox != nullptr, false, wxT("invalid checkbox") );

    return DoGet3StateValue() != wxCHK_UNCHECKED;
}

void wxCheckBox::DoSet3StateValue(wxCheckBoxState state)
{
    if (DoGet3StateValue() == state)
        return;

    GtkToggleButton* tglbtn = GTK_TOGGLE_BUTTON(m_widgetCheckbox);

    wxGtkEventsDisabler<wxCheckBox> noEvents(this);
    gtk_toggle_button_set_inconsistent(tglbtn, state == wxCHK_UNDETERMINED);
    gtk_toggle_button_set_active(tglbtn, state == wxCHK_CHECKED);
}

wxCheckBoxState wxCheckBox::DoGet3StateValue() const
{
    GtkToggleButton* tglbtn = GTK_TOGGLE_BUTTON(m_widgetCheckbox);

    if (gtk_toggle_button_get_inconsistent(GTK_TOGGLE_BUTTON(tglbtn)))
        return wxCHK_UNDETERMINED;

    return gtk_toggle_button_get_active(tglbtn) ? wxCHK_CHECKED : wxCHK_UNCHECKED;
}

void wxCheckBox::SetLabel( const wxString& label )
{
    wxCHECK_RET( m_widgetLabel != nullptr, wxT("invalid checkbox") );

    // If we don't hide the empty label, in some themes a focus rectangle is
    // still drawn around it and this looks out of place.
    if ( label.empty() )
        gtk_widget_hide(m_widgetLabel);
    else
        gtk_widget_show(m_widgetLabel);

    // save the label inside m_label in case user calls GetLabel() later
    wxControl::SetLabel(label);

    GTKSetLabelForLabel(GTK_LABEL(m_widgetLabel), label);
}

void wxCheckBox::DoEnable(bool enable)
{
    if ( !m_widgetLabel )
        return;

    base_type::DoEnable(enable);

    gtk_widget_set_sensitive( m_widgetLabel, enable );

    if (enable)
        GTKFixSensitivity();
}

void wxCheckBox::DoApplyWidgetStyle(GtkRcStyle *style)
{
    GTKApplyStyle(m_widgetCheckbox, style);
    GTKApplyStyle(m_widgetLabel, style);
}

GdkWindow *wxCheckBox::GTKGetWindow(wxArrayGdkWindows& WXUNUSED(windows)) const
{
    return gtk_button_get_event_window(GTK_BUTTON(m_widgetCheckbox));
}

// static
wxVisualAttributes
wxCheckBox::GetClassDefaultAttributes(wxWindowVariant WXUNUSED(variant))
{
    return GetDefaultAttributesFromGTKWidget(gtk_check_button_new());
}

#endif
