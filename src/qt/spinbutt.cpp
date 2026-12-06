/////////////////////////////////////////////////////////////////////////////
// Name:        src/qt/spinbutt.cpp
// Author:      Peter Most, Mariano Reingart
// Copyright:   (c) 2010 wxWidgets dev team
// Licence:     wxWindows licence
/////////////////////////////////////////////////////////////////////////////

// For compilers that support precompilation, includes "wx.h".
#include "wx/wxprec.h"

#if wxUSE_SPINBTN

#include "wx/spinbutt.h"
#include "wx/qt/private/winevent.h"

#include <QtWidgets/QSpinBox>
#include <QtWidgets/QStyle>
#include <QtWidgets/QStyleOptionSpinBox>

namespace
{

// Width of just the up/down buttons (plus the trailing frame) in the
// current style, i.e. without any space for the text field.
int wxQtGetSpinButtonsWidth(QSpinBox* spin)
{
    QStyleOptionSpinBox opt;
    opt.initFrom(spin);
    opt.rect = QRect(0, 0, 1000, spin->sizeHint().height());
    opt.buttonSymbols = QAbstractSpinBox::UpDownArrows;
    opt.subControls = QStyle::SC_All;
    opt.frame = spin->hasFrame();

    const QRect up = spin->style()->subControlRect(QStyle::CC_SpinBox, &opt,
                                                   QStyle::SC_SpinBoxUp, spin);
    return opt.rect.width() - up.left();
}

} // anonymous namespace

class wxQtSpinButton : public wxQtEventSignalHandler< QSpinBox, wxSpinButton  >
{
public:
    wxQtSpinButton( wxWindow *parent, wxSpinButton *handler );

private:
    void valueChanged(int value);
    virtual void stepBy(int steps) override; // see QAbstractSpinBox::stepBy()
};

wxQtSpinButton::wxQtSpinButton( wxWindow *parent, wxSpinButton *handler )
    : wxQtEventSignalHandler< QSpinBox, wxSpinButton >( parent, handler )
{
    connect(this, static_cast<void (QSpinBox::*)(int index)>(&QSpinBox::valueChanged),
            this, &wxQtSpinButton::valueChanged);
}

void wxQtSpinButton::valueChanged(int value)
{
    wxSpinButton *handler = GetHandler();
    if ( handler )
    {
        wxSpinEvent event( wxEVT_SPIN, handler->GetId() );
        event.SetInt( value );
        EmitEvent( event );
    }
}

void wxQtSpinButton::stepBy(int steps)
{
    wxSpinButton* const handler = GetHandler();
    if ( !handler )
        return;

    int eventType = steps < 0 ? wxEVT_SPIN_DOWN : wxEVT_SPIN_UP;
    wxSpinEvent directionEvent(eventType, handler->GetId());
    directionEvent.SetPosition(value());
    directionEvent.SetInt(value() + steps * singleStep());
    directionEvent.SetEventObject(handler);

    if ( !handler->HandleWindowEvent(directionEvent) || directionEvent.IsAllowed() )
    {
        QSpinBox::stepBy(steps);
    }
}


wxSpinButton::wxSpinButton(wxWindow *parent,
             wxWindowID id,
             const wxPoint& pos,
             const wxSize& size,
             long style,
             const wxString& name)
{
    Create( parent, id, pos, size, style, name );
}

bool wxSpinButton::Create(wxWindow *parent,
            wxWindowID id,
            const wxPoint& pos,
            const wxSize& size,
            long style,
            const wxString& name)
{
    m_qtWindow = new wxQtSpinButton( parent, this );

    GetQSpinBox()->setRange(wxSpinButtonBase::GetMin(), wxSpinButtonBase::GetMax());

    // Make the control exactly as wide as its buttons so that the text
    // field is not visible at all.
    wxSize newSize( size );
    newSize.SetWidth( wxQtGetSpinButtonsWidth(GetQSpinBox()) );

    return wxSpinButtonBase::Create( parent, id, pos, newSize, style, wxDefaultValidator, name );
}

QSpinBox* wxSpinButton::GetQSpinBox() const
{
    return static_cast<QSpinBox*>(m_qtWindow);
}

void wxSpinButton::SetRange(int min, int max)
{
    wxSpinButtonBase::SetRange(min, max); // cache the values

    if ( GetQSpinBox() )
    {
        GetQSpinBox()->setRange(min, max);
    }
}

int wxSpinButton::GetValue() const
{
    return GetQSpinBox()->value();
}

void wxSpinButton::SetValue(int val)
{
    GetQSpinBox()->setValue( val );
}

#endif // wxUSE_SPINBTN
