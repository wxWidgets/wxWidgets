/////////////////////////////////////////////////////////////////////////////
// Name:        src/osx/carbon/dcclient.cpp
// Purpose:     wxClientDCImpl class
// Author:      Stefan Csomor
// Created:     01/02/97
// Copyright:   (c) Stefan Csomor
// Licence:     wxWindows licence
/////////////////////////////////////////////////////////////////////////////

#include "wx/wxprec.h"

#include "wx/dcclient.h"

#ifndef WX_PRECOMP
    #include "wx/log.h"
    #include "wx/window.h"
    #include "wx/dcmemory.h"
    #include "wx/settings.h"
    #include "wx/toplevel.h"
    #include "wx/math.h"
    #include "wx/region.h"
#endif

#include "wx/graphics.h"
#include "wx/rawbmp.h"
#include "wx/osx/private.h"
#include "wx/osx/dcclient.h"

#include <cmath>

//-----------------------------------------------------------------------------
// wxWindowDCImpl
//-----------------------------------------------------------------------------

wxIMPLEMENT_ABSTRACT_CLASS(wxWindowDCImpl, wxGCDCImpl);

wxWindowDCImpl::wxWindowDCImpl( wxDC *owner )
   : wxGCDCImpl( owner )
{
    m_release = false;
}


wxWindowDCImpl::wxWindowDCImpl( wxDC *owner, wxWindow *window )
   : wxGCDCImpl( owner )
{
    m_window = window;

    m_ok = true ;

    m_window->GetSize( &m_width , &m_height);
#ifndef __WXOSX_IPHONE__
    if ( !m_window->IsShownOnScreen() )
        m_width = m_height = 0;
#endif

    CGContextRef cg = (CGContextRef) window->MacGetCGContextRef();

    auto macBorder{window->MacGetBorderSize()};

    m_release = false;
    // The width of the native view, about which a right-to-left window's
    // drawing is mirrored, as its children are (see wxWidgetCocoaImpl::Move()).
    int viewWidth = 0, viewHeight = 0;
    window->GetPeer()->GetSize(viewWidth, viewHeight);

    if ( cg == nullptr )
    {
        SetGraphicsContext( wxGraphicsContext::Create( window ) ) ;
        m_contentScaleFactor = window->GetContentScaleFactor();
        SetDeviceOrigin(-macBorder.left, -macBorder.top);

        // the context is in the coordinates of the view
        m_mirrorWidth = viewWidth;
    }
    else
    {
        // determine content scale
        CGRect userrect = CGRectMake(0, 0, 10, 10);
        CGRect devicerect;
        devicerect = CGContextConvertRectToDeviceSpace(cg, userrect);
        m_contentScaleFactor = devicerect.size.height / userrect.size.height;

        CGContextSaveGState( cg );
        m_release = true ;

        // make sure the context is having its origin at the wx-window
        // coordinates of the view (read at the top of window.cpp about the
        // differences)
        if ( macBorder.left != 0 || macBorder.top != 0 )
            CGContextTranslateCTM( cg, -macBorder.left, -macBorder.top );

        wxWidgetImpl *impl = (wxWidgetImpl *) window->GetPeer();
        wxPoint origin( impl->GetDeviceLocalOrigin() );
        CGContextTranslateCTM( cg, -origin.x, -origin.y );

        wxGraphicsContext* context = wxGraphicsContext::CreateFromNative( cg );
        context->SetContentScaleFactor(m_contentScaleFactor);
        SetGraphicsContext( context );

        // The context was moved by the border and the origin above, so to
        // mirror within the view it is mirrored about this width instead.
        m_mirrorWidth = viewWidth + 2*(macBorder.left + origin.x);
    }
    DoSetClippingRegion( 0 , 0 , m_width , m_height ) ;

    SetBackground(window->GetBackgroundColour());

    SetFont( window->GetFont() ) ;

    wxWidgetImpl *impl = (wxWidgetImpl*)window->GetPeer();
    wxPoint origin( impl->GetDeviceLocalOrigin() );
    SetDeviceLocalOrigin( origin.x, origin.y );

    SetLayoutDirection(wxLayout_Default);
}

wxWindowDCImpl::~wxWindowDCImpl()
{
    if ( m_release )
    {
        // this must not necessarily be the current context, we must restore the state of the
        // cg we started with above (before the CGContextTranslateCTM call)
        CGContextRef cg = (CGContextRef) m_window->MacGetCGContextRef();
        CGContextRestoreGState(cg);
    }
}

void wxWindowDCImpl::DoGetSize( int* width, int* height ) const
{
    if ( width )
        *width = m_width;
    if ( height )
        *height = m_height;
}

void wxWindowDCImpl::DestroyClippingRegion()
{
    wxGCDCImpl::DestroyClippingRegion();

    wxPoint clipPos = DeviceToLogical(m_origin.x, m_origin.y);
    wxSize clipDim = DeviceToLogicalRel(m_width, m_height);
    DoSetClippingRegion(clipPos.x, clipPos.y, clipDim.x, clipDim.y);
}

// ----------------------------------------------------------------------------
// right-to-left layout
// ----------------------------------------------------------------------------

namespace
{

// While it exists, the drawing is mirrored back about the vertical line at
// the given x, so that something drawn centred there (a bitmap, some text) is
// not mirrored itself, but stays where the mirrored drawing puts it.
class wxOSXUnmirror
{
public:
    wxOSXUnmirror(wxGraphicsContext* gc, bool rtl, double xCentre)
        : m_gc(rtl ? gc : nullptr)
    {
        if ( m_gc )
        {
            m_gc->PushState();
            m_gc->Translate(2*xCentre, 0);
            m_gc->Scale(-1, 1);
        }
    }

    ~wxOSXUnmirror()
    {
        if ( m_gc )
            m_gc->PopState();
    }

private:
    wxGraphicsContext* const m_gc;

    wxDECLARE_NO_COPY_CLASS(wxOSXUnmirror);
};

} // anonymous namespace

void wxWindowDCImpl::SetLayoutDirection(wxLayoutDirection dir)
{
    if ( dir == wxLayout_Default )
        dir = m_window ? m_window->GetLayoutDirection() : wxLayout_LeftToRight;
    if ( dir != wxLayout_RightToLeft )
        dir = wxLayout_LeftToRight;

    if ( dir == m_layoutDir || !m_graphicContext )
        return;

    m_layoutDir = dir;

    // Mirroring is its own inverse, so the same transformation both puts the
    // mirroring on and takes it off. It comes before all the others, so it
    // mirrors the whole of the drawing, as the device would under MSW.
    m_matrixOriginal.Concat(m_graphicContext->CreateMatrix(-1, 0, 0, 1, m_mirrorWidth, 0));
    ComputeScaleAndOrigin();
}

wxLayoutDirection wxWindowDCImpl::GetLayoutDirection() const
{
    return m_layoutDir;
}

void wxWindowDCImpl::DoSetDeviceClippingRegion(const wxRegion& region)
{
    if ( !IsRTL() || !region.IsOk() || region.IsEmpty() )
    {
        wxGCDCImpl::DoSetDeviceClippingRegion(region);
        return;
    }

    // As under MSW, the device coordinates of a right-to-left DC are mirrored
    // too, so x is measured from its right edge. wxGCDCImpl sets the region
    // without any of the context's transformations, the mirroring included,
    // so mirror the region itself.
    wxRegion mirrored;
    for ( wxRegionIterator it(region); it; ++it )
    {
        const wxRect r = it.GetRect();
        mirrored.Union(wxRound(m_mirrorWidth) - r.GetRight() - 1, r.y,
                       r.width, r.height);
    }

    wxGCDCImpl::DoSetDeviceClippingRegion(mirrored);
}

void wxWindowDCImpl::SetGraphicsContext( wxGraphicsContext* ctx )
{
    // A new context starts unmirrored: mirror it as the old one was.
    const wxLayoutDirection dir = m_layoutDir;
    m_layoutDir = wxLayout_LeftToRight;
    wxGCDCImpl::SetGraphicsContext(ctx);
    if ( dir == wxLayout_RightToLeft )
        SetLayoutDirection(dir);
}

void wxWindowDCImpl::DoDrawBitmap(const wxBitmap &bmp, wxCoord x, wxCoord y,
                                  bool useMask)
{
    wxCHECK_RET( bmp.IsOk(), wxT("invalid bitmap") );

    // a bitmap is not mirrored
    wxOSXUnmirror unmirror(m_graphicContext, IsRTL(), x + bmp.GetLogicalWidth()/2.0);
    wxGCDCImpl::DoDrawBitmap(bmp, x, y, useMask);
}

void wxWindowDCImpl::DoDrawIcon(const wxIcon& icon, wxCoord x, wxCoord y)
{
    wxCHECK_RET( icon.IsOk(), wxT("invalid icon") );

    // an icon is not mirrored
    wxOSXUnmirror unmirror(m_graphicContext, IsRTL(), x + icon.GetLogicalWidth()/2.0);
    wxGCDCImpl::DoDrawIcon(icon, x, y);
}

void wxWindowDCImpl::DoDrawText(const wxString& text, wxCoord x, wxCoord y)
{
    if ( !IsRTL() || text.empty() )
    {
        wxGCDCImpl::DoDrawText(text, x, y);
        return;
    }

    // As under GTK: each line is put in place separately, so that the lines
    // line up on the right, as the mirrored drawing puts them. DrawLabel()
    // splits the text and calls back here for each line.
    if ( text.find('\n') != wxString::npos )
    {
        GetOwner()->DrawLabel(text, wxRect(x, y, 0, 0));
        return;
    }

    // text is not mirrored
    wxCoord w = 0;
    DoGetTextExtent(text, &w, nullptr);
    wxOSXUnmirror unmirror(m_graphicContext, true, x + w/2.0);
    wxGCDCImpl::DoDrawText(text, x, y);
}

void wxWindowDCImpl::DoDrawRotatedText(const wxString& text, wxCoord x, wxCoord y,
                                       double angle)
{
    if ( !IsRTL() || text.empty() )
    {
        wxGCDCImpl::DoDrawRotatedText(text, x, y, angle);
        return;
    }

    // As under GTK: the text is drawn by DoDrawText() above, so that it is not
    // mirrored, after rotating the (mirrored) drawing. That would update the
    // bounding box wrongly, so it is kept, and updated here instead.
    const bool isBBoxValid = m_isBBoxValid;
    const wxCoord minX = m_minX, minY = m_minY, maxX = m_maxX, maxY = m_maxY;

    const double rad = wxDegToRad(-angle);
    m_graphicContext->PushState();
    m_graphicContext->Translate(x, y);
    m_graphicContext->Rotate(rad);
    DoDrawText(text, 0, 0);
    m_graphicContext->PopState();

    m_isBBoxValid = isBBoxValid;
    m_minX = minX; m_minY = minY; m_maxX = maxX; m_maxY = maxY;

    if ( AreAutomaticBoundingBoxUpdatesEnabled() )
    {
        wxCoord w = 0, h = 0;
        DoGetTextExtent(text, &w, &h);
        const double c = std::cos(rad), s = std::sin(rad);
        const double corners[4][2] = { { 0, 0 }, { double(w), 0 },
                                       { double(w), double(h) }, { 0, double(h) } };
        for ( const auto& p : corners )
        {
            CalcBoundingBox(wxRound(x + p[0]*c - p[1]*s),
                            wxRound(y + p[0]*s + p[1]*c));
        }
    }
}

void wxWindowDCImpl::DoDrawCheckMark(wxCoord x, wxCoord y,
                                     wxCoord width, wxCoord height)
{
    // a check mark is not mirrored
    wxOSXUnmirror unmirror(m_graphicContext, IsRTL(), x + width/2.0);
    wxGCDCImpl::DoDrawCheckMark(x, y, width, height);
}

bool wxWindowDCImpl::DoStretchBlit(wxCoord xdest, wxCoord ydest,
                                   wxCoord dstWidth, wxCoord dstHeight,
                                   wxDC *source,
                                   wxCoord xsrc, wxCoord ysrc,
                                   wxCoord srcWidth, wxCoord srcHeight,
                                   wxRasterOperationMode rop, bool useMask,
                                   wxCoord xsrcMask, wxCoord ysrcMask)
{
    // what is copied is not mirrored
    wxOSXUnmirror unmirror(m_graphicContext, IsRTL(), xdest + dstWidth/2.0);
    return wxGCDCImpl::DoStretchBlit(xdest, ydest, dstWidth, dstHeight,
                                     source, xsrc, ysrc, srcWidth, srcHeight,
                                     rop, useMask, xsrcMask, ysrcMask);
}

#if WXWIN_COMPATIBILITY_3_2
wxPoint wxWindowDCImpl::OSXGetOrigin() const
{
    return m_origin;
}
#endif // WXWIN_COMPATIBILITY_3_2

/*
 * wxClientDCImpl
 */

wxIMPLEMENT_ABSTRACT_CLASS(wxClientDCImpl, wxWindowDCImpl);

wxClientDCImpl::wxClientDCImpl( wxDC *owner )
 : wxWindowDCImpl( owner )
{
}

wxClientDCImpl::wxClientDCImpl( wxDC *owner, wxWindow *window ) :
    wxWindowDCImpl( owner, window )
{
    wxCHECK_RET( window, wxT("invalid window in wxClientDCImpl") );
    m_origin = window->GetClientAreaOrigin() ;
    m_window->GetClientSize( &m_width , &m_height);
    if ( !m_window->IsShownOnScreen() )
        m_width = m_height = 0;

    int x0,y0;
    DoGetDeviceOrigin(&x0,&y0);
    SetDeviceOrigin( m_origin.x + x0, m_origin.y + y0 );

    DoSetClippingRegion( 0 , 0 , m_width , m_height ) ;
}

wxClientDCImpl::~wxClientDCImpl()
{
    if( GetGraphicsContext() && GetGraphicsContext()->GetNativeContext() && !m_release )
        Flush();
}

/*
 * wxPaintDCImpl
 */

wxIMPLEMENT_ABSTRACT_CLASS(wxPaintDCImpl, wxWindowDCImpl);

wxPaintDCImpl::wxPaintDCImpl( wxDC *owner )
 : wxWindowDCImpl( owner )
{
}

wxPaintDCImpl::wxPaintDCImpl( wxDC *owner, wxWindow *window ) :
    wxWindowDCImpl( owner, window )
{
    m_origin = window->GetClientAreaOrigin() ;
    m_window->GetClientSize( &m_width , &m_height);
    SetDeviceOrigin( m_origin.x, m_origin.y );
    DoSetClippingRegion( 0 , 0 , m_width , m_height ) ;
}

wxPaintDCImpl::~wxPaintDCImpl()
{
}
