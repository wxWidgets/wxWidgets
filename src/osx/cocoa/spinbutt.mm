/////////////////////////////////////////////////////////////////////////////
// Name:        src/osx/cocoa/spinbutt.mm
// Purpose:     wxSpinButton
// Author:      Stefan Csomor
// Created:     1998-01-01
// Copyright:   (c) Stefan Csomor
// Licence:       wxWindows licence
/////////////////////////////////////////////////////////////////////////////

#include "wx/wxprec.h"

#if wxUSE_SPINBTN

#include "wx/spinbutt.h"
#include "wx/osx/private.h"

@interface wxNSStepper : NSStepper
{
}
@end

@implementation wxNSStepper

+ (void)initialize
{
    static BOOL initialized = NO;
    if (!initialized)
    {
        initialized = YES;
        wxOSXCocoaClassAddWXMethods(self);
    }
}

@end

class wxSpinButtonCocoaImpl : public wxWidgetCocoaImpl
{
public :
    wxSpinButtonCocoaImpl(wxWindowMac* peer , WXWidget w) :
        wxWidgetCocoaImpl(peer, w)
    {
        m_formerValue = [(NSStepper*)w intValue];
    }

    ~wxSpinButtonCocoaImpl()
    {
    }

    virtual void SetValue(wxInt32 v) override;
    virtual void SetMinimum(wxInt32 v) override;
    virtual void SetMaximum(wxInt32 v) override;
    virtual void SetIncrement(int value) override;
    virtual int GetIncrement() const override;
    virtual void controlAction(WXWidget slf, void* _cmd, void *sender) override;
private:
    // The last value known to wx, used to find out how the user changed it.
    int m_formerValue;
};

void wxSpinButtonCocoaImpl::SetValue(wxInt32 v)
{
    [(NSStepper*)m_osxView setIntValue:v];
    m_formerValue = [(NSStepper*)m_osxView intValue];
}

void wxSpinButtonCocoaImpl::SetMinimum(wxInt32 v)
{
    [(NSStepper*)m_osxView setMinValue:(double)v];
    // Current value might be adjusted.
    m_formerValue = [(NSStepper*)m_osxView intValue];
}

void wxSpinButtonCocoaImpl::SetMaximum(wxInt32 v)
{
    [(NSStepper*)m_osxView setMaxValue:(double)v];
    // Current value might be adjusted.
    m_formerValue = [(NSStepper*)m_osxView intValue];
}

void wxSpinButtonCocoaImpl::controlAction( WXWidget WXUNUSED(slf), void *WXUNUSED(_cmd), void *WXUNUSED(sender))
{
    wxWindow* wxpeer = (wxWindow*) GetWXPeer();
    if ( wxpeer )
    {
        // because wx expects to be able to veto
        // a change we must revert the value change
        // and expose it
        NSStepper* const stepper = (NSStepper*)m_osxView;
        const int currentValue = [stepper intValue];
        [stepper setIntValue:m_formerValue];

        if ( currentValue != m_formerValue )
        {
            bool up = currentValue > m_formerValue;

            // adjust for wrap arounds
            if ( [stepper valueWraps] )
            {
                const int inc = GetIncrement();
                if ( up )
                {
                    if ( currentValue != m_formerValue + inc &&
                            m_formerValue - inc < [stepper minValue] )
                        up = false;
                }
                else
                {
                    if ( currentValue != m_formerValue - inc &&
                            m_formerValue + inc > [stepper maxValue] )
                        up = true;
                }
            }

            wxpeer->TriggerScrollEvent(up ? wxEVT_SCROLL_LINEUP
                                          : wxEVT_SCROLL_LINEDOWN);
        }

        m_formerValue = [stepper intValue];
    }
}

void wxSpinButtonCocoaImpl::SetIncrement(int value)
{
    [(NSStepper*)m_osxView setIncrement:value];
}

int wxSpinButtonCocoaImpl::GetIncrement() const
{
    return [(NSStepper *) m_osxView increment];
}

wxWidgetImplType* wxWidgetImpl::CreateSpinButton( wxWindowMac* wxpeer,
                                    wxWindowMac* WXUNUSED(parent),
                                    wxWindowID WXUNUSED(id),
                                    wxInt32 value,
                                    wxInt32 minimum,
                                    wxInt32 maximum,
                                    const wxPoint& pos,
                                    const wxSize& size,
                                    long style,
                                    long WXUNUSED(extraStyle))
{
    NSRect r = wxOSXGetFrameForControl( wxpeer, pos , size ) ;
    wxNSStepper* v = [[wxNSStepper alloc] initWithFrame:r];

    [v setMinValue: minimum];
    [v setMaxValue: maximum];
    [v setIntValue: value];

    if ( style & wxSP_HORIZONTAL )
        [v rotateByAngle:90.0];

    BOOL wrap = NO;
    if ( style & wxSP_WRAP )
        wrap = YES;
    [v setValueWraps:wrap];

    wxWidgetCocoaImpl* c = new wxSpinButtonCocoaImpl( wxpeer, v );
    return c;
}

#endif // wxUSE_SPINBTN
