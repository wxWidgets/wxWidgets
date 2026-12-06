/////////////////////////////////////////////////////////////////////////////
// Name:        src/qt/checkbox.cpp
// Author:      Peter Most, Mariano Reingart
// Copyright:   (c) 2009 wxWidgets dev team
// Licence:     wxWindows licence
/////////////////////////////////////////////////////////////////////////////

// For compilers that support precompilation, includes "wx.h".
#include "wx/wxprec.h"

#if wxUSE_CHECKBOX

#include "wx/checkbox.h"
#include "wx/qt/private/utils.h"
#include "wx/qt/private/converter.h"
#include "wx/qt/private/winevent.h"

#include <QtWidgets/QCheckBox>

class wxQtCheckBox : public wxQtEventSignalHandler< QCheckBox, wxCheckBox >
{
public:
    wxQtCheckBox( wxWindow *parent, wxCheckBox *handler );

private:
    void clicked( bool checked );
};

wxQtCheckBox::wxQtCheckBox( wxWindow *parent, wxCheckBox *handler )
    : wxQtEventSignalHandler< QCheckBox, wxCheckBox >( parent, handler )
{
    connect(this, &QCheckBox::clicked, this, &wxQtCheckBox::clicked);
}

void wxQtCheckBox::clicked( bool checked )
{
    wxCheckBox *handler = GetHandler();
    if ( handler )
    {
        wxCommandEvent event( wxEVT_CHECKBOX, handler->GetId() );
        if (!handler->Is3rdStateAllowedForUser() &&
            checkState() == Qt::PartiallyChecked)
            setCheckState(Qt::Checked);

        event.SetInt( checked );
        EmitEvent( event );
    }
}

wxCheckBox::wxCheckBox( wxWindow *parent, wxWindowID id, const wxString& label,
        const wxPoint& pos, const wxSize& size, long style, const wxValidator& validator,
        const wxString& name )
{
    Create( parent, id, label, pos, size, style, validator, name );
}

bool wxCheckBox::Create(wxWindow *parent, wxWindowID id, const wxString& label,
            const wxPoint& pos, const wxSize& size, long style, const wxValidator& validator,
            const wxString& name )
{
    m_qtWindow = new wxQtCheckBox( parent, this );

    GetQCheckBox()->setText( wxQtConvertString( label ) );

    WXValidateStyle(&style);

    if ( style & wxCHK_2STATE )
        GetQCheckBox()->setTristate( false );
    else if ( style & wxCHK_3STATE )
        GetQCheckBox()->setTristate( true );

    // Note that wxALIGN_RIGHT is handled by SetLayoutDirection(), which is
    // called from wxWindowQt::Create() (and would override anything we set
    // here), see below.

    return wxCheckBoxBase::Create( parent, id, pos, size, style, validator, name );
}

// Qt puts the check indicator on the right side of the label when the widget
// uses the right-to-left layout direction, so we implement wxALIGN_RIGHT by
// flipping the direction of the Qt widget with respect to the logical wx
// layout direction (inherited from the parent by default).
//
// We can't simply use Qt::RightToLeft for the widget as wxWindowQt would then
// consider that the window itself uses RTL layout and mirror its position,
// the coordinates of its events etc, which is not what we want here.
void wxCheckBox::SetLayoutDirection(wxLayoutDirection dir)
{
    wxCheckBoxBase::SetLayoutDirection(dir);

    if ( HasFlag(wxALIGN_RIGHT) )
    {
        QCheckBox* const qtCheckBox = GetQCheckBox();
        qtCheckBox->setLayoutDirection(
            qtCheckBox->layoutDirection() == Qt::RightToLeft
                ? Qt::LeftToRight
                : Qt::RightToLeft );
    }
}

wxLayoutDirection wxCheckBox::GetLayoutDirection() const
{
    const wxLayoutDirection dir = wxCheckBoxBase::GetLayoutDirection();

    if ( !HasFlag(wxALIGN_RIGHT) )
        return dir;

    // Undo the flip done in SetLayoutDirection() to return the logical value.
    return dir == wxLayout_RightToLeft ? wxLayout_LeftToRight
                                       : wxLayout_RightToLeft;
}

QCheckBox* wxCheckBox::GetQCheckBox() const
{
    return static_cast<QCheckBox*>(m_qtWindow);
}

void wxCheckBox::SetValue(bool value)
{
    GetQCheckBox()->setChecked( value );
}

bool wxCheckBox::GetValue() const
{
    return GetQCheckBox()->isChecked();
}

void wxCheckBox::DoSet3StateValue(wxCheckBoxState state)
{
    switch (state)
    {
    case wxCHK_UNCHECKED:
        GetQCheckBox()->setCheckState(Qt::Unchecked);
        break;

    case wxCHK_CHECKED:
        GetQCheckBox()->setCheckState(Qt::Checked);
        break;

    case wxCHK_UNDETERMINED:
        GetQCheckBox()->setCheckState(Qt::PartiallyChecked);
        break;
    }
}

wxCheckBoxState wxCheckBox::DoGet3StateValue() const
{
    switch (GetQCheckBox()->checkState())
    {
    case Qt::Unchecked:
        return wxCHK_UNCHECKED;

    case Qt::Checked:
        return wxCHK_CHECKED;

    case Qt::PartiallyChecked:
        return wxCHK_UNDETERMINED;
    }

    wxFAIL_MSG( "unknown QCheckBox state" );
    return wxCHK_UNDETERMINED;
}

wxString wxCheckBox::GetLabel() const
{
    return wxQtConvertString( GetQCheckBox()->text() );
}

void wxCheckBox::SetLabel(const wxString& label)
{
    wxCheckBoxBase::SetLabel( label );

    GetQCheckBox()->setText( wxQtConvertString(label) );
}

#endif // wxUSE_CHECKBOX
