/////////////////////////////////////////////////////////////////////////////
// Name:        src/osx/cocoa/statbox.mm
// Purpose:     wxStaticBox
// Author:      Stefan Csomor
// Created:     1998-01-01
// Copyright:   (c) Stefan Csomor
// Licence:       wxWindows licence
/////////////////////////////////////////////////////////////////////////////

#include "wx/wxprec.h"

#if wxUSE_STATBOX

#include "wx/statbox.h"
#include "wx/osx/private.h"

@interface wxNSBoxContentView : NSView

@end

@implementation wxNSBoxContentView

#if wxOSX_USE_NATIVE_FLIPPED
- (BOOL)isFlipped
{
    return YES;
}
#endif

@end

@implementation wxNSBox

+ (void)initialize
{
    static BOOL initialized = NO;
    if (!initialized)
    {
        initialized = YES;
        wxOSXCocoaClassAddWXMethods( self );
    }
}

@end

namespace
{
    class wxStaticBoxCocoaImpl : public wxWidgetCocoaImpl
    {
    public:
        wxStaticBoxCocoaImpl(wxWindowMac *wxpeer, wxNSBox *v)
        : wxWidgetCocoaImpl(wxpeer, v)
        {
        }

        virtual void SetLabel( const wxString& title ) override
        {
            if (title.empty())
                [GetNSBox() setTitlePosition:NSNoTitle];
            else
                [GetNSBox() setTitlePosition:NSAtTop];

            wxWidgetCocoaImpl::SetLabel(title);
        }

        // The box only positions its title, according to its layout
        // direction, when the title is set, so set it again.
        virtual void SetLayoutDirection(wxLayoutDirection dir) override
        {
            wxWidgetCocoaImpl::SetLayoutDirection(dir);

            NSBox* const box = GetNSBox();
            const bool rtl = dir == wxLayout_RightToLeft;
            id titleCell = [box titleCell];
            [titleCell setUserInterfaceLayoutDirection:
                rtl ? NSUserInterfaceLayoutDirectionRightToLeft
                    : NSUserInterfaceLayoutDirectionLeftToRight];
            [titleCell setAlignment:rtl ? NSRightTextAlignment : NSLeftTextAlignment];

            const NSTitlePosition pos = [box titlePosition];
            if ( pos != NSNoTitle )
            {
                NSString* const title = [[[box title] copy] autorelease];
                [box setTitlePosition:NSNoTitle];
                [box setTitle:@""];
                [box setTitle:title];
                [box setTitlePosition:pos];
            }

            [box setNeedsDisplay:YES];
        }

    private:
        NSBox *GetNSBox() const
        {
            wxASSERT( [m_osxView isKindOfClass:[NSBox class]] );

            return static_cast<NSBox*>(m_osxView);
        }
    };
} // anonymous namespace


wxWidgetImplType* wxWidgetImpl::CreateGroupBox( wxWindowMac* wxpeer,
                                    wxWindowMac* WXUNUSED(parent),
                                    wxWindowID WXUNUSED(id),
                                    const wxString& WXUNUSED(label),
                                    const wxPoint& pos,
                                    const wxSize& size,
                                    long WXUNUSED(style),
                                    long WXUNUSED(extraStyle))
{
    NSRect r = wxOSXGetFrameForControl( wxpeer, pos , size ) ;
    wxNSBox* v = [[wxNSBox alloc] initWithFrame:r];
    NSSize margin = { 0.0, 0.0 };
    [v setContentView:[[[wxNSBoxContentView alloc] init] autorelease]];
    [v setContentViewMargins: margin];
    [v sizeToFit];
    wxStaticBoxCocoaImpl* c = new wxStaticBoxCocoaImpl( wxpeer, v );
#if !wxOSX_USE_NATIVE_FLIPPED
    c->SetFlipped(false);
#endif
    return c;
}

#endif // wxUSE_STATBOX

