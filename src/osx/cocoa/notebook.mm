///////////////////////////////////////////////////////////////////////////////
// Name:        src/osx/cocoa/notebook.mm
// Purpose:     implementation of wxNotebook
// Author:      Stefan Csomor
// Created:     1998-01-01
// Copyright:   (c) Stefan Csomor
// Licence:     wxWindows licence
///////////////////////////////////////////////////////////////////////////////

#include "wx/wxprec.h"

#if wxUSE_NOTEBOOK

#include "wx/notebook.h"

#ifndef WX_PRECOMP
    #include "wx/string.h"
    #include "wx/log.h"
    #include "wx/app.h"
    #include "wx/image.h"
#endif

#include "wx/string.h"
#include "wx/private/bmpbndl.h"
#include "wx/osx/private.h"
#include "wx/osx/private/available.h"

//
// controller
//

@interface wxTabViewController : NSObject <NSTabViewDelegate>
{
}

- (BOOL)tabView:(NSTabView *)tabView shouldSelectTabViewItem:(NSTabViewItem *)tabViewItem;
- (void)tabView:(NSTabView *)tabView didSelectTabViewItem:(NSTabViewItem *)tabViewItem;

@end

@interface wxNSTabView : NSTabView
{
}

@end

@implementation wxTabViewController

- (id) init
{
    self = [super init];
    return self;
}

- (BOOL)tabView:(NSTabView *)tabView shouldSelectTabViewItem:(NSTabViewItem *)tabViewItem
{
    wxUnusedVar(tabViewItem);
    wxNSTabView* view = (wxNSTabView*) tabView;
    wxWidgetCocoaImpl* viewimpl = (wxWidgetCocoaImpl* ) wxWidgetImpl::FindFromWXWidget( view );

    if ( viewimpl )
    {
        // wxNotebook* wxpeer = (wxNotebook*) viewimpl->GetWXPeer();
    }
    return YES;
}

- (void)tabView:(NSTabView *)tabView didSelectTabViewItem:(NSTabViewItem *)tabViewItem
{
    wxUnusedVar(tabViewItem);
    wxNSTabView* view = (wxNSTabView*) tabView;
    wxWidgetCocoaImpl* viewimpl = (wxWidgetCocoaImpl* ) wxWidgetImpl::FindFromWXWidget( view );
    if ( viewimpl )
    {
        wxNotebook* wxpeer = (wxNotebook*) viewimpl->GetWXPeer();
        wxpeer->OSXHandleClicked(0);
    }
}

@end

@implementation wxNSTabView

+ (void)initialize
{
    static BOOL initialized = NO;
    if (!initialized)
    {
        initialized = YES;

        // On macOS 26 Tahoe, the mere presence of drawRect: in derived class,
        // even if it just calls super's implementation, triggers legacy
        // rendering of NSTabView.
#if __MAC_OS_X_VERSION_MAX_ALLOWED >= MAC_OS_VERSION_26_0
        if (WX_IS_MACOS_AVAILABLE(26, 0))
        {
            wxOSXCocoaClassAddWXMethods(self, wxOSXSKIP_DRAW);
        }
        else
#endif
        {
            wxOSXCocoaClassAddWXMethods(self);
        }
    }
}

@end

// ========================================================================
// WXCTabViewImageItem
// ========================================================================
@interface WXCTabViewImageItem : NSTabViewItem
{
    NSImage *m_image;
}
- (id)init;
- (void)dealloc;
- (NSSize)sizeOfLabel:(BOOL)shouldTruncateLabel;
- (void)drawLabel:(BOOL)shouldTruncateLabel inRect:(NSRect)tabRect;
- (NSImage*)image;
- (void)setImage:(NSImage*)image;
@end // interface WXCTabViewImageItem : NSTabViewItem


@implementation WXCTabViewImageItem : NSTabViewItem
- (id)init
{
    // With 10.12 SDK initWithIdentifier: is declared as taking a non-nil value
    // and while this was fixed in 10.13 by adding the missing "nullable",
    // avoid the annoying warning with 10.12 by explicitly disabling it.
    wxCLANG_WARNING_SUPPRESS(nonnull)

    if (self = [super initWithIdentifier:nil])
    {
        m_image = nil;
    }

    wxCLANG_WARNING_RESTORE(nonnull)

    return self;
}
- (void)dealloc
{
    [m_image release];
    [super dealloc];
}
- (NSSize)sizeOfLabel:(BOOL)shouldTruncateLabel
{
    NSSize labelSize = [super sizeOfLabel:shouldTruncateLabel];
    if(!m_image)
        return labelSize;
    NSSize imageSize = [m_image size];
    // scale image size
    if(imageSize.height > labelSize.height)
    {
        imageSize.width *= labelSize.height/imageSize.height;
        imageSize.height *= labelSize.height/imageSize.height;
        [m_image setSize: imageSize];
    }
    labelSize.width += imageSize.width;
    return labelSize;
}
- (void)drawLabel:(BOOL)shouldTruncateLabel inRect:(NSRect)tabRect
{
    if(m_image)
    {
        NSSize imageSize = [m_image size];
        NSAffineTransform* imageTransform = [NSAffineTransform transform];
        if( [[self view] isFlipped] )
        {
            [imageTransform translateXBy:tabRect.origin.x yBy:tabRect.origin.y+imageSize.height];
            [imageTransform scaleXBy:1.0 yBy:-1.0];
            [imageTransform concat];
        }
        [m_image drawAtPoint:NSZeroPoint fromRect:NSZeroRect operation:NSCompositeSourceOver fraction:1.0];
        if( [[self view] isFlipped] )
        {
            [imageTransform invert];
            [imageTransform concat];
        }
        tabRect.size.width -= imageSize.width;
        tabRect.origin.x += imageSize.width;
    }
    [super drawLabel:shouldTruncateLabel inRect:tabRect];
}
- (NSImage*)image
{
    return m_image;
}

- (void)setImage:(NSImage*)image
{
    [image retain];
    [m_image release];
    m_image = image;
    if(!m_image)
        return;
}

@end // implementation WXCTabViewImageItem : NSTabViewItem


class wxCocoaTabView : public wxWidgetCocoaImpl
{
public:
    wxCocoaTabView( wxWindowMac* peer , WXWidget w ) : wxWidgetCocoaImpl(peer, w)
    {
    }

    void GetContentArea( int &left , int &top , int &width , int &height ) const override
    {
        wxNSTabView* slf = (wxNSTabView*) m_osxView;
        NSRect r = [slf contentRect];
        left = (int)r.origin.x;
        top = (int)r.origin.y;
        width = (int)r.size.width;
        height = (int)r.size.height;
    }

    void SetValue( wxInt32 value ) override
    {
        wxNSTabView* slf = (wxNSTabView*) m_osxView;
        // avoid 'changed' events when setting the tab programmatically
        wxTabViewController* controller = [slf delegate];
        [slf setDelegate:nil];
        if ( value > 0 )
            [slf selectTabViewItemAtIndex:ConvertTabIndex(value-1)];
        [slf setDelegate:controller];
    }

    wxInt32 GetValue() const override
    {
        wxNSTabView* slf = (wxNSTabView*) m_osxView;
        NSTabViewItem* selectedItem = [slf selectedTabViewItem];
        if ( selectedItem == nil )
            return 0;
        else
            return ConvertTabIndex([slf indexOfTabViewItem:selectedItem])+1;
    }

    void SetupTabs( const wxNotebook& notebook) override
    {
        wxNSTabView* slf = (wxNSTabView*) m_osxView;
        // avoid 'changed' events when setting the tab programmatically
        wxTabViewController* controller = [slf delegate];
        [slf setDelegate:nil];

        // Each page keeps its tab view item: changing the view of an existing
        // item, and notably of the selected one, doesn't update the view shown
        // by the tab view. So find the item of each page, or make a new one,
        // in the native order, which is the reverse one in right-to-left
        // layout (see ConvertTabIndex()).
        const int maximum = notebook.GetPageCount();
        const bool rtl = GetWXPeer()->GetLayoutDirection() == wxLayout_RightToLeft;
        NSArray* const oldItems = [slf tabViewItems];
        NSTabViewItem* const selectedItem = [slf selectedTabViewItem];
        NSMutableArray* const items = [NSMutableArray arrayWithCapacity:maximum];
        for ( int n = 0; n < maximum; ++n )
        {
            const int page = rtl ? maximum - 1 - n : n;
            NSView* const view = notebook.GetPage(page)->GetHandle();

            NSTabViewItem* item = nil;
            for ( NSTabViewItem* oldItem in oldItems )
            {
                if ( [oldItem view] == view )
                {
                    item = oldItem;
                    break;
                }
            }

            if ( !item )
                item = [[[WXCTabViewImageItem alloc] init] autorelease];

            SetupTabItem(notebook, page, item);
            [items addObject:item];
        }

        // Remove the items of the pages that don't exist any more...
        for ( NSTabViewItem* oldItem in [[oldItems copy] autorelease] )
        {
            if ( ![items containsObject:oldItem] )
                [slf removeTabViewItem:oldItem];
        }

        // ... and put all the others at their place.
        for ( int n = 0; n < maximum; ++n )
        {
            NSTabViewItem* const item = [items objectAtIndex:n];
            if ( n < [slf numberOfTabViewItems] && [slf tabViewItemAtIndex:n] == item )
                continue;

            if ( [slf indexOfTabViewItem:item] != NSNotFound )
                [slf removeTabViewItem:item];

            [slf insertTabViewItem:item atIndex:n];
        }

        // Inserting and removing items may change the selected one, but the
        // selected page must stay the same, as when appending pages in
        // left-to-right layout (wx changes the selection itself if needed).
        if ( selectedItem && [items containsObject:selectedItem] &&
                [slf selectedTabViewItem] != selectedItem )
            [slf selectTabViewItem:selectedItem];

        [slf setDelegate:controller];
    }

    // The native tab view doesn't lay out its tabs from right to left itself,
    // so they're put in the reverse order in it in right-to-left layout.
    void SetLayoutDirection(wxLayoutDirection dir) override
    {
        wxWidgetCocoaImpl::SetLayoutDirection(dir);

        wxNotebook* const notebook = wxDynamicCast(GetWXPeer(), wxNotebook);
        if ( notebook && notebook->GetPageCount() )
        {
            SetupTabs(*notebook);

            const int sel = notebook->GetSelection();
            if ( sel != wxNOT_FOUND )
                SetValue(sel + 1);
        }
    }

    int TabHitTest(const wxPoint & pt, long* flags) override
    {
        int retval = wxNOT_FOUND;

        NSPoint nspt = wxToNSPoint( m_osxView, pt );

        wxNSTabView* slf = (wxNSTabView*) m_osxView;

        NSTabViewItem* hitItem = [slf tabViewItemAtPoint:nspt];

        if (!hitItem) {
            if ( flags )
                *flags = wxBK_HITTEST_NOWHERE;
        } else {
            retval = ConvertTabIndex([slf indexOfTabViewItem:hitItem]);
            if ( flags )
                *flags = wxBK_HITTEST_ONLABEL;
        }

        return retval;
    }

private:
    // Convert between the index of a page and of its native tab view item,
    // which are in the reverse order in right-to-left layout. As this
    // conversion is its own inverse, it is used in both directions.
    int ConvertTabIndex(int index) const
    {
        if ( index < 0 ||
                GetWXPeer()->GetLayoutDirection() != wxLayout_RightToLeft )
            return index;

        return [(wxNSTabView*) m_osxView numberOfTabViewItems] - 1 - index;
    }

    void SetupTabItem(const wxNotebook& notebook, int i, NSTabViewItem* item)
    {
        wxNotebookPage* page = notebook.GetPage(i);
        [item setView:page->GetHandle() ];
        wxCFStringRef cf( wxControl::RemoveMnemonics(notebook.GetPageText(i)) );
        [item setLabel:cf.AsNSString()];

        const wxBitmapBundle bitmap = notebook.GetPageBitmapBundle(i);
        if ( bitmap.IsOk() )
        {
            [(WXCTabViewImageItem*) item setImage: wxOSXGetImageFromBundle(bitmap)];
        }
    }
};


/*
#if 0
    Rect bounds = wxMacGetBoundsForControl( this, pos, size );

    if ( bounds.right <= bounds.left )
        bounds.right = bounds.left + 100;
    if ( bounds.bottom <= bounds.top )
        bounds.bottom = bounds.top + 100;

    UInt16 tabstyle = kControlTabDirectionNorth;
    if ( HasFlag(wxBK_LEFT) )
        tabstyle = kControlTabDirectionWest;
    else if ( HasFlag( wxBK_RIGHT ) )
        tabstyle = kControlTabDirectionEast;
    else if ( HasFlag( wxBK_BOTTOM ) )
        tabstyle = kControlTabDirectionSouth;

    ControlTabSize tabsize;
    switch (GetWindowVariant())
    {
        case wxWINDOW_VARIANT_MINI:
            tabsize = 3 ;
            break;

        case wxWINDOW_VARIANT_SMALL:
            tabsize = kControlTabSizeSmall;
            break;

        default:
            tabsize = kControlTabSizeLarge;
            break;
    }

    m_peer = new wxMacControl( this );
    OSStatus err = CreateTabsControl(
        MAC_WXHWND(parent->MacGetTopLevelWindowRef()), &bounds,
        tabsize, tabstyle, 0, nullptr, GetPeer()->GetControlRefAddr() );
    verify_noerr( err );
#endif
*/
wxWidgetImplType* wxWidgetImpl::CreateTabView( wxWindowMac* wxpeer,
                                    wxWindowMac* WXUNUSED(parent),
                                    wxWindowID WXUNUSED(id),
                                    const wxPoint& pos,
                                    const wxSize& size,
                                    long style,
                                    long WXUNUSED(extraStyle))
{
    static wxTabViewController* controller = nullptr;

    if ( !controller )
        controller =[[wxTabViewController alloc] init];

    NSRect r = wxOSXGetFrameForControl( wxpeer, pos , size ) ;

    NSTabViewType tabstyle = NSTopTabsBezelBorder;
    if ( style & wxBK_LEFT )
        tabstyle = NSLeftTabsBezelBorder;
    else if ( style & wxBK_RIGHT )
        tabstyle = NSRightTabsBezelBorder;
    else if ( style & wxBK_BOTTOM )
        tabstyle = NSBottomTabsBezelBorder;

    wxNSTabView* v = [[wxNSTabView alloc] initWithFrame:r];
    [v setTabViewType:tabstyle];
    wxWidgetCocoaImpl* c = new wxCocoaTabView( wxpeer, v );
    [v setDelegate: controller];
    return c;
}

#endif
