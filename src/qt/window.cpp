/////////////////////////////////////////////////////////////////////////////
// Name:        src/qt/window.cpp
// Author:      Peter Most, Javier Torres, Mariano Reingart
// Copyright:   (c) 2010 wxWidgets dev team
// Licence:     wxWindows licence
/////////////////////////////////////////////////////////////////////////////

// For compilers that support precompilation, includes "wx.h".
#include "wx/wxprec.h"


#include <QtGui/QPicture>
#include <QtGui/QPainter>
#include <QtGui/QWindow>
#include <QtWidgets/QScrollBar>
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QApplication>
#include <QtWidgets/QWidget>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QMainWindow>
#include <QtWidgets/QMenu>
#include <QShortcut>

#ifndef WX_PRECOMP
    #include "wx/app.h"
    #include "wx/dcclient.h"
    #include "wx/frame.h"
    #include "wx/log.h"
    #include "wx/menu.h"
    #include "wx/scrolbar.h"
#endif // WX_PRECOMP

#include "wx/window.h"
#include "wx/dnd.h"
#include "wx/tooltip.h"
#include "wx/qt/private/utils.h"
#include "wx/qt/private/converter.h"
#include "wx/qt/private/compat.h"
#include "wx/qt/private/winevent.h"


#define TRACE_QT_WINDOW "qtwindow"

namespace
{
inline QWidget* wxQtGetDrawingWidget(QAbstractScrollArea* qtContainer,
                                     QWidget* qtWidget)
{
    if ( qtContainer && qtContainer->viewport() )
        return qtContainer->viewport();

    return qtWidget;
}

void wxQtChangeRoleColour(QPalette::ColorRole role,
                          QWidget* widget,
                          const wxColour& colour)
{
    QPalette palette = widget->palette();
    palette.setColor(role, colour.GetQColor());
    widget->setPalette(palette);
}
}

extern wxSize wxQtGetBestSize(QWidget* qtWidget)
{
    auto size = qtWidget->sizeHint();
    // best effort to ensure a correct size (note that some qt controls
    // implement just one or both size hints)
    size = size.expandedTo(qtWidget->minimumSizeHint());
    return wxQtConvertSize(size);
}


// Base Widget helper (no scrollbar, used by wxWindow)
// We derive from QFrame instead of QWidget because the former can also be used
// directly for creating simple placeholder frames without any contents, as the
// Qt documentation says, and also to be able to apply border styles like
// wxBORDER_XXX to it.

class wxQtWidget : public wxQtEventSignalHandler< QFrame, wxWindowQt >
{
    public:
        wxQtWidget( wxWindowQt *parent, wxWindowQt *handler );

        virtual QSize sizeHint() const override
        {
            // Make sure the window has a valid initial size because the default size of a
            // generic control (e.g. wxPanel) is (0, 0) when created. Quoting the Qt docs:
            //
            //   "Setting the size to QSize(0, 0) will cause the widget
            //    to not appear on screen. This also applies to windows."
            //
            // The value 20 seems to be the default for wxPanel under wxMSW.
            return QSize(20, 20);
        }

};

wxQtWidget::wxQtWidget( wxWindowQt *parent, wxWindowQt *handler )
    : wxQtEventSignalHandler< QFrame, wxWindowQt >( parent, handler )
{
}

// Scroll Area helper (container to show scroll bars for wxScrolledWindow):

class wxQtScrollArea : public wxQtEventSignalHandler< QScrollArea, wxWindowQt >
{
public:
    wxQtScrollArea(wxWindowQt *parent, wxWindowQt *handler);

    bool event(QEvent *e) override;

    void OnActionTriggered(int action);
    void OnSliderReleased();
};

wxQtScrollArea::wxQtScrollArea( wxWindowQt *parent, wxWindowQt *handler )
    : wxQtEventSignalHandler< QScrollArea, wxWindowQt >( parent, handler )
{
    auto sb = horizontalScrollBar();
    if ( sb )
    {
        connect( sb, &QScrollBar::actionTriggered, this, &wxQtScrollArea::OnActionTriggered );
        connect( sb, &QScrollBar::sliderReleased, this, &wxQtScrollArea::OnSliderReleased );
    }

    sb = verticalScrollBar();

    if ( sb )
    {
        connect( sb, &QScrollBar::actionTriggered, this, &wxQtScrollArea::OnActionTriggered );
        connect( sb, &QScrollBar::sliderReleased, this, &wxQtScrollArea::OnSliderReleased );
    }
}

bool wxQtScrollArea::event(QEvent *e)
{
    wxWindowQt* handler = GetHandler();
    if ( handler && handler->HasCapture() )
    {
        switch ( e->type() )
        {
            case QEvent::MouseButtonRelease:
            case QEvent::MouseButtonDblClick:
            case QEvent::MouseMove:
            case QEvent::Wheel:
            case QEvent::TouchUpdate:
            case QEvent::TouchEnd:
                return viewportEvent(e);
            default:
                break;
        }
    }
    //  QGesture events arrive without mouse capture
    else if ( handler )
    {
        switch ( e->type() )
        {
            case QEvent::Gesture:
            {
                QScrollArea::event(e);

                if ( QScrollBar *vBar = verticalScrollBar() )
                    vBar->triggerAction( QAbstractSlider::SliderMove );
                if ( QScrollBar *hBar = horizontalScrollBar() )
                    hBar->triggerAction( QAbstractSlider::SliderMove );

                return true;
            }

            default:
                break;
        }
    }

    return QScrollArea::event(e);
}

void wxQtScrollArea::OnActionTriggered( int action )
{
    wxEventType eventType = wxEVT_NULL;
    switch( action )
    {
        case QAbstractSlider::SliderSingleStepAdd:
            eventType = wxEVT_SCROLLWIN_LINEDOWN;
            break;
        case QAbstractSlider::SliderSingleStepSub:
            eventType = wxEVT_SCROLLWIN_LINEUP;
            break;
        case QAbstractSlider::SliderPageStepAdd:
            eventType = wxEVT_SCROLLWIN_PAGEDOWN;
            break;
        case QAbstractSlider::SliderPageStepSub:
            eventType = wxEVT_SCROLLWIN_PAGEUP;
            break;
        case QAbstractSlider::SliderToMinimum:
            eventType = wxEVT_SCROLLWIN_TOP;
            break;
        case QAbstractSlider::SliderToMaximum:
            eventType = wxEVT_SCROLLWIN_BOTTOM;
            break;
        case QAbstractSlider::SliderMove:
            eventType = wxEVT_SCROLLWIN_THUMBTRACK;
            break;
        default:
            return;
    }

    if ( GetHandler() )
    {
        auto sb = static_cast<QScrollBar*>(sender());
        if ( sb )
        {
            wxScrollWinEvent e( eventType, sb->sliderPosition(),
                                wxQtConvertOrientation( sb->orientation() ) );
            EmitEvent( e );
        }
    }
}

void wxQtScrollArea::OnSliderReleased()
{
    if ( GetHandler() )
    {
        auto sb = static_cast<QScrollBar*>(sender());
        if ( sb )
        {
            wxScrollWinEvent e( wxEVT_SCROLLWIN_THUMBRELEASE, sb->sliderPosition(),
                                wxQtConvertOrientation( sb->orientation() ) );
            EmitEvent( e );
        }
    }
}

#if wxUSE_ACCEL || defined( Q_MOC_RUN )

class wxQtShortcutHandler : public QObject
{
public:
    explicit wxQtShortcutHandler( wxWindow *handler ) : m_handler(handler) { }

    void activated()
    {
        const int command = sender()->property("wxQt_Command").toInt();

        m_handler->QtHandleShortcut( command );
    }

private:

    wxWindow* const m_handler;
};

#endif // wxUSE_ACCEL

//##############################################################################

#ifdef __WXUNIVERSAL__
    wxIMPLEMENT_ABSTRACT_CLASS(wxWindow, wxWindowBase);
#endif // __WXUNIVERSAL__

// We use the QObject property capabilities to store the wxWindow pointer, so we
// don't need to use a separate lookup table. We also want to use it in the proper
// way and not use/store store void pointers e.g.:
// qVariantSetValue( variant, static_cast< void * >( window ));
// static_cast< wxWindow * >( qVariantValue< void * >( variant ));
// so we declare the corresponding Qt meta type:

Q_DECLARE_METATYPE( const wxWindow * )

static const char WINDOW_POINTER_PROPERTY_NAME[] = "wxWindowPointer";

// We accept a 'const wxWindow *' to indicate that the pointer is only stored:

/* static */ void wxWindowQt::QtStoreWindowPointer( QWidget *widget, const wxWindowQt *window )
{
    QVariant variant;
    variant.setValue( window );
    widget->setProperty( WINDOW_POINTER_PROPERTY_NAME, variant );
}

/* static */ wxWindowQt *wxWindowQt::QtRetrieveWindowPointer( const QWidget *widget )
{
    QVariant variant = widget->property( WINDOW_POINTER_PROPERTY_NAME );
    return const_cast< wxWindowQt * >( ( variant.value< const wxWindow * >() ));
}

/* static */
void wxWindowQt::QtSendSetCursorEvent(wxWindowQt* win, const wxPoint& posClient)
{
    const wxRect rect(win->GetClientAreaOrigin(), win->GetClientSize());

    if ( rect.Contains(posClient) )
    {
        wxSetCursorEvent event( posClient.x , posClient.y );
        event.SetId(win->GetId());
        event.SetEventObject(win);

        const bool processedEvtSetCursor = win->HandleWindowEvent(event);
        if ( processedEvtSetCursor && event.HasCursor() )
        {
            win->SetCursor(event.GetCursor());
        }
        else
        {
            // Notice that GetCursor() can return an invalid cursor even if the window already
            // has a valid cursor set at the Qt level. Don't override it if this is the case.
            const bool hasCursor = win->GetHandle()->testAttribute(Qt::WA_SetCursor);

            if ( !hasCursor || (!wxIsBusy() && !win->GetParent()) )
            {
                win->SetCursor( *wxSTANDARD_CURSOR );
            }
        }
    }
}

static wxWindowQt *s_capturedWindow = nullptr;

/* static */ wxWindowQt *wxWindowBase::DoFindFocus()
{
    wxWindowQt *window = nullptr;
    QWidget *qtWidget = QApplication::focusWidget();
    if ( qtWidget != nullptr )
        window = wxWindowQt::QtRetrieveWindowPointer( qtWidget );

    return window;
}

void wxWindowQt::Init()
{
    m_qtPainter.reset(new QPainter());

    m_mouseInside = false;

#if wxUSE_ACCEL
    m_qtShortcutHandler.reset(new wxQtShortcutHandler(this));
#endif
    m_qtWindow = nullptr;
    m_qtContainer = nullptr;

    m_pendingClientSize = wxDefaultSize;
}

wxWindowQt::wxWindowQt()
{
    Init();

}


wxWindowQt::wxWindowQt(wxWindowQt *parent, wxWindowID id, const wxPoint& pos, const wxSize& size,
    long style, const wxString& name)
{
    Init();

    Create( parent, id, pos, size, style, name );
}


wxWindowQt::~wxWindowQt()
{
    if ( !m_qtWindow )
    {
        // Pseudo windows don't have a valid m_qtWindow, so just return.
        return;
    }

    if ( s_capturedWindow == this )
        s_capturedWindow = nullptr;

    SendDestroyEvent();

    QtStoreWindowPointer( GetHandle(), nullptr );

#if wxUSE_DRAG_AND_DROP
    SetDropTarget(nullptr);
#endif

    DestroyChildren(); // This also destroys scrollbars

    auto* const p = m_qtWindow->parentWidget();

    if ( p && p->isVisible() && m_qtWindow->testAttribute(Qt::WA_PendingResizeEvent) )
    {
        // To prevent a potential use-after-delete error, m_qtWindow should not be deleted
        // until after the parent window's QShowEvent handler has fully completed. IOW,
        // this occurs when a child window is destroyed while the parent is in the middle
        // of showing its children in the QShowEvent handler.

        m_qtWindow->deleteLater();
    }
    else
    {
        delete m_qtWindow;
    }
}


bool wxWindowQt::Create( wxWindowQt * parent, wxWindowID id, const wxPoint & pos,
        const wxSize & size, long style, const wxString &name )
{
    // If the underlying control hasn't been created then this most probably means
    // that a generic control, like wxPanel, is being created, so we need a very
    // simple control as a base:

    bool isGeneric = false;

    if ( GetHandle() == nullptr )
    {
        isGeneric = true;

        if ( style & (wxHSCROLL | wxVSCROLL) )
        {
            m_qtWindow =
            m_qtContainer = new wxQtScrollArea( parent, this );
        }
        else
        {
            m_qtWindow = new wxQtWidget( parent, this );
        }
    }
    else
    {
        m_qtContainer = dynamic_cast<QAbstractScrollArea*>(m_qtWindow);
    }

    if ( m_qtContainer )
    {
        // If wx[HV]SCROLL is not given, the corresponding scrollbar is not shown
        // at all. Otherwise it may be shown only on demand (default) or always, if
        // the wxALWAYS_SHOW_SB is specified.
        Qt::ScrollBarPolicy horzPolicy = (style & wxHSCROLL)
                                          ? HasFlag(wxALWAYS_SHOW_SB)
                                              ? Qt::ScrollBarAlwaysOn
                                              : Qt::ScrollBarAsNeeded
                                          : Qt::ScrollBarAlwaysOff;
        Qt::ScrollBarPolicy vertPolicy = (style & wxVSCROLL)
                                          ? HasFlag(wxALWAYS_SHOW_SB)
                                              ? Qt::ScrollBarAlwaysOn
                                              : Qt::ScrollBarAsNeeded
                                          : Qt::ScrollBarAlwaysOff;

        m_qtContainer->setHorizontalScrollBarPolicy( horzPolicy );
        m_qtContainer->setVerticalScrollBarPolicy( vertPolicy );
    }

    if ( !wxWindowBase::CreateBase( parent, id, pos, size, style, wxDefaultValidator, name ))
        return false;

    if ( parent )
        parent->AddChild( this );

    SetLayoutDirection(wxLayout_Default);

    wxPoint p;
    if ( pos != wxDefaultPosition )
        p = pos;

    wxSize initialSize = size;
    initialSize.SetDefaults( IsTopLevel() && !GetHandle()->inherits("QDialog")
                                 ? wxTopLevelWindowBase::GetDefaultSize()
                                 : wxQtGetBestSize( GetHandle() ) );

    DoMoveWindow( p.x, p.y, initialSize.GetWidth(), initialSize.GetHeight() );

    PostCreation( isGeneric );

    return true;
}

void wxWindowQt::PostCreation(bool generic)
{
    if ( m_qtWindow == nullptr )
    {
        // store pointer to the QWidget subclass (to be used in the destructor)
        m_qtWindow = GetHandle();
    }
    wxLogTrace(TRACE_QT_WINDOW, wxT("wxWindow::Create %s m_qtWindow=%p"), GetName(), m_qtWindow);

    // set the background style after creation (not before like in wxGTK)
    // (only for generic controls, to use qt defaults elsewere)
    if (generic)
        QtSetBackgroundStyle();
    else if (m_backgroundStyle != wxBG_STYLE_TRANSPARENT)
        SetBackgroundStyle(wxBG_STYLE_SYSTEM);

    QtApplyFrameBorder();

//    // Use custom Qt window flags (allow to turn on or off
//    // the minimize/maximize/close buttons and title bar)
//    Qt::WindowFlags qtFlags = GetHandle()->windowFlags();
//
//    qtFlags |= Qt::CustomizeWindowHint;
//    qtFlags |= Qt::WindowTitleHint;
//    qtFlags |= Qt::WindowSystemMenuHint;
//    qtFlags |= Qt::WindowMinMaxButtonsHint;
//    qtFlags |= Qt::WindowCloseButtonHint;
//
//    GetHandle()->setWindowFlags( qtFlags );
//
//    SetWindowStyleFlag( style );
//

    // Apply the colours set before the window creation, if any: note that we
    // must not set them to the default colours here, as this would make them
    // appear as if they were explicitly set, and GetDefaultAttributes() takes
    // care of returning the default colours anyhow.
    if ( QWidget* const widget = QtGetParentWidget() )
    {
        if ( m_backgroundColour.IsOk() )
            wxQtChangeRoleColour(widget->backgroundRole(), widget, m_backgroundColour);
        if ( m_foregroundColour.IsOk() )
            wxQtChangeRoleColour(widget->foregroundRole(), widget, m_foregroundColour);
    }

    GetHandle()->setFont( wxWindowBase::GetFont().GetHandle() );

    if ( !IsThisEnabled() )
        DoEnable(false);

    // The window might have been hidden before Create() and it needs to remain
    // hidden in this case.
    GetHandle()->setVisible(m_isShown);

    wxWindowCreateEvent event(this);
    HandleWindowEvent(event);
}

void wxWindowQt::AddChild( wxWindowBase *child )
{
    // Make sure all children are children of the inner scroll area widget (if any):

    if ( m_qtContainer )
        QtReparent( child->GetHandle(), m_qtContainer->viewport() );

    wxWindowBase::AddChild( child );
}

bool wxWindowQt::Show( bool show )
{
    if ( !wxWindowBase::Show( show ))
        return false;

    // Show can be called before the underlying window is created:

    if ( QWidget *qtWidget = GetHandle() )
    {
        qtWidget->setVisible( show );
    }

    return true;
}


void wxWindowQt::SetLabel(const wxString& label)
{
    GetHandle()->setWindowTitle( wxQtConvertString( label ));
}


wxString wxWindowQt::GetLabel() const
{
    return ( wxQtConvertString( GetHandle()->windowTitle() ));
}

void wxWindowQt::DoEnable(bool enable)
{
    if ( GetHandle() )
        GetHandle()->setEnabled(enable);
}

void wxWindowQt::SetFocus()
{
    if ( !GetHandle()->isActiveWindow() )
        GetHandle()->activateWindow();

    GetHandle()->setFocus();
}

/* static */ void wxWindowQt::QtReparent( QWidget *child, QWidget *parent )
{
    child->setParent( parent, child->windowFlags() );
}

bool wxWindowQt::Reparent( wxWindowBase *parent )
{
    if ( !wxWindowBase::Reparent( parent ))
        return false;

    QtReparent( GetHandle(), static_cast<wxWindow*>(parent)->QtGetParentWidget() );

    return true;
}

namespace
{
// Returns true if the position of the given window inside its parent must be
// mirrored, i.e. if the parent's client area is laid out right-to-left.
// Top-level windows are positioned in screen coordinates and never mirrored.
inline bool wxQtIsMirroredInParent(const wxWindowQt* win)
{
    if ( win->IsTopLevel() )
        return false;

    const wxWindow* const parent = win->GetParent();
    return parent && parent->GetLayoutDirection() == wxLayout_RightToLeft;
}
}

// Note that the parent client size, and not its Qt widget size, is used here
// because the former takes the size set while the parent was hidden into
// account (see m_pendingClientSize).
void wxWindowQt::QtPlaceInParent()
{
    QWidget* const qtWidget = GetHandle();

    int x = m_qtLogicalX;

    if ( wxQtIsMirroredInParent(this) )
    {
        int w;
        GetParent()->GetClientSize(&w, nullptr);
        x = w - (x + qtWidget->width());
    }

    qtWidget->move(x, qtWidget->y());
}

// Only the children living in our client area are placed here, but not the
// ones managed by Qt itself, such as the tool bar or the status bar of a
// frame, nor the top level windows owned by this one.
void wxWindowQt::QtPlaceChildren()
{
    QWidget* const clientWidget = QtGetClientWidget();

    for ( auto child : GetChildren() )
    {
        if ( child->IsTopLevel() )
            continue;

        QWidget* const qtChild = child->GetHandle();
        if ( qtChild && qtChild->parentWidget() == clientWidget )
        {
            child->QtPlaceInParent();
        }
    }
}

void wxWindowQt::Raise()
{
    if ( !IsShown() )
        return;

    GetHandle()->raise();
}

void wxWindowQt::Lower()
{
    GetHandle()->lower();
}


void wxWindowQt::WarpPointer(int x, int y)
{
    // QCursor::setPos takes global screen coordinates, so translate it:

    ClientToScreen( &x, &y );
    QCursor::setPos( x, y );
}

void wxWindowQt::Update()
{
    wxLogTrace(TRACE_QT_WINDOW, wxT("wxWindow::Update %s"), GetName());
    // send the paint event to the inner widget in scroll areas:

    QWidget* const widget = wxQtGetDrawingWidget(m_qtContainer, GetHandle());

    widget->repaint();
}

// Helper function to refresh the intersection area of the widget _widget_
// (and child widgets) with the rectangle _rect_.
static void wxQtRefreshChildWidgets(QWidget* widget, const QRect& rect)
{
    widget->update(rect);

    for ( auto child : widget->children() )
    {
        if ( auto childWidget = qobject_cast<QWidget*>(child) )
        {
            const auto childRect = rect.translated(-childWidget->pos());
            wxQtRefreshChildWidgets(childWidget, childRect & childWidget->rect());
        }
    }
}

void wxWindowQt::Refresh( bool WXUNUSED( eraseBackground ), const wxRect *rect )
{
    QWidget* const widget = wxQtGetDrawingWidget(m_qtContainer, GetHandle());

    if ( widget != nullptr )
    {
        if ( rect != nullptr )
        {
            wxLogTrace(TRACE_QT_WINDOW, wxT("wxWindow::Refresh %s rect %d %d %d %d"),
                       GetName(),
                       rect->x, rect->y, rect->width, rect->height);

            wxRect parentRect = *rect;

            if ( GetLayoutDirection() == wxLayout_RightToLeft )
            {
                parentRect.x = widget->rect().width() - (parentRect.x + parentRect.width);
            }

            wxQtRefreshChildWidgets(widget, wxQtConvertRect(parentRect));
        }
        else
        {
            wxLogTrace(TRACE_QT_WINDOW, wxT("wxWindow::Refresh %s"), GetName());
            widget->update();

            wxWindowList& children = GetChildren();
            for ( auto childWin : children )
            {
                childWin->Refresh();
            }
        }
    }
}

void wxWindowQt::ClearBackground()
{
    if ( !GetHandle()->autoFillBackground() )
    {
        // Rely on Qt to do the right thing with clearing the background.
        GetHandle()->setAutoFillBackground(true);
        GetHandle()->setAutoFillBackground(false);
    }
    // else: No need to do anything because Qt will fill the background
    //       of the widget before invoking the paint event anyhow.
}

bool wxWindowQt::SetCursor( const wxCursor &cursor )
{
    if (!wxWindowBase::SetCursor(cursor))
        return false;

    if ( cursor.IsOk() )
        GetHandle()->setCursor(cursor.GetHandle());
    else
        GetHandle()->unsetCursor();

    return true;
}

bool wxWindowQt::SetFont( const wxFont &font )
{
    // SetFont may be called before Create, so the font is stored
    // by the base class, and set in PostCreation

    if (GetHandle())
    {
        GetHandle()->setFont( font.GetHandle() );
    }

    return wxWindowBase::SetFont(font);
}


int wxWindowQt::GetCharHeight() const
{
    return ( GetHandle()->fontMetrics().height() );
}


int wxWindowQt::GetCharWidth() const
{
    return ( GetHandle()->fontMetrics().averageCharWidth() );
}

double wxWindowQt::GetContentScaleFactor() const
{
    if (GetHandle())
    {
        QWidget* npw = GetHandle()->nativeParentWidget();

        if (npw)
        {
            QWindow *win = npw->windowHandle();
            return win->devicePixelRatio();
        }
    }

    return qApp->devicePixelRatio();
}

double wxWindowQt::GetDPIScaleFactor() const
{
    return GetContentScaleFactor();
}

wxSize wxWindowQt::GetDPI() const
{
    return MakeDPIFromScaleFactor(GetDPIScaleFactor());
}

void wxWindowQt::DoGetTextExtent(const wxString& string, int *x, int *y, int *descent,
        int *externalLeading, const wxFont *font ) const
{
    if ( x )
        *x = 0;
    if ( y )
        *y = 0;
    if ( descent )
        *descent = 0;
    if ( externalLeading )
        *externalLeading = 0;

    // We can skip computing the string width and height if it is empty, but
    // not its descent and/or external leading, which still needs to be
    // returned even for an empty string.
    if ( string.empty() && !descent && !externalLeading )
        return;

    QFontMetrics fontMetrics( font != nullptr ? font->GetHandle() : GetHandle()->font() );

    if ( x != nullptr )
        *x = wxQtGetWidthFromMetrics(fontMetrics, wxQtConvertString( string ));

    if ( y != nullptr )
        *y = fontMetrics.height();

    if ( descent != nullptr )
        *descent = fontMetrics.descent();

    if ( externalLeading != nullptr )
        *externalLeading = fontMetrics.lineSpacing();
}

QWidget *wxWindowQt::QtGetClientWidget() const
{
    auto frame = wxDynamicCast(this, wxFrame);
    if ( frame )
    {
        // GetQMainWindow() may return nullptr if frame is wxMDIChildFrame.
        if ( auto qtMainWindow = frame->GetQMainWindow() )
        {
            return qtMainWindow->centralWidget();
        }
    }

    return wxQtGetDrawingWidget(m_qtContainer, GetHandle());
}

/* Returns a scrollbar for the given orientation */
QScrollBar *wxWindowQt::QtGetScrollBar( int orientation ) const
{
    wxCHECK_MSG( m_qtContainer, nullptr, "Window without scrolling area" );

    if ( orientation == wxHORIZONTAL )
    {
        return m_qtContainer->horizontalScrollBar();
    }

    return m_qtContainer->verticalScrollBar();
}


void wxWindowQt::SetScrollbar( int orientation, int pos, int thumbvisible, int range, bool WXUNUSED(refresh) )
{
    wxCHECK_RET(GetHandle(), "Window has not been created");

    // may return nullptr if the window is not scrollable in that orientation
    // or if it's not scrollable at all.
    QScrollBar *scrollBar = QtGetScrollBar( orientation );

    // Configure the scrollbar if it exists. If range is zero we can get here with
    // scrollBar == nullptr and it is not a problem
    if ( scrollBar )
    {
        scrollBar->setRange( 0, range - thumbvisible );
        scrollBar->setPageStep( thumbvisible );
        {
            wxQtEnsureSignalsBlocked blocker(scrollBar);
            scrollBar->setValue(pos);
        }
        scrollBar->show();

        if ( HasFlag(wxALWAYS_SHOW_SB) && (range == 0) )
        {
            // Disable instead of hide
            scrollBar->setEnabled( false );
        }
        else
            scrollBar->setEnabled( true );
    }

}

void wxWindowQt::SetScrollPos( int orientation, int pos, bool WXUNUSED( refresh ))
{
    QScrollBar *scrollBar = QtGetScrollBar( orientation );
    if ( scrollBar )
        scrollBar->setValue( pos );
}

int wxWindowQt::GetScrollPos( int orientation ) const
{
    QScrollBar *scrollBar = QtGetScrollBar( orientation );
    wxCHECK_MSG( scrollBar, 0, "Invalid scrollbar" );

    return scrollBar->value();
}

int wxWindowQt::GetScrollThumb( int orientation ) const
{
    QScrollBar *scrollBar = QtGetScrollBar( orientation );
    wxCHECK_MSG( scrollBar, 0, "Invalid scrollbar" );

    return scrollBar->pageStep();
}

int wxWindowQt::GetScrollRange( int orientation ) const
{
    QScrollBar *scrollBar = QtGetScrollBar( orientation );
    wxCHECK_MSG( scrollBar, 0, "Invalid scrollbar" );

    return scrollBar->maximum();
}

// scroll window to the specified position
void wxWindowQt::ScrollWindow( int dx, int dy, const wxRect *rect )
{
    // check if this is a scroll area (scroll only inner viewport)
    QWidget* const widget = wxQtGetDrawingWidget(m_qtContainer, GetHandle());

    if ( GetLayoutDirection() == wxLayout_RightToLeft )
        dx = -dx;

    // scroll the widget or the specified rect (not children)
    if ( rect != nullptr )
        widget->scroll( dx, dy, wxQtConvertRect( *rect ));
    else
        widget->scroll( dx, dy );
}

void wxWindowQt::SetLayoutDirection(wxLayoutDirection dir)
{
    QWidget* const qtWidget = GetHandle();
    wxCHECK_RET( qtWidget, "window must be created" );

    if ( dir == wxLayout_Default )
    {
        const wxWindow* const parent = GetParent();
        dir = parent ? parent->GetLayoutDirection()
                     : wxTheApp->GetLayoutDirection();
    }

    const Qt::LayoutDirection qtDir = dir == wxLayout_RightToLeft
                                        ? Qt::RightToLeft
                                        : Qt::LeftToRight;

    if ( qtWidget->layoutDirection() == qtDir )
        return;

    qtWidget->setLayoutDirection(qtDir);

    // Existing children were placed in coordinates mirrored (or not) for
    // the old direction; flip them so they keep their logical position.
    QtPlaceChildren();
}

wxLayoutDirection wxWindowQt::GetLayoutDirection() const
{
    return GetHandle()->layoutDirection() == Qt::RightToLeft
            ? wxLayout_RightToLeft
            : wxLayout_LeftToRight;
}

wxCoord wxWindowQt::AdjustForLayoutDirection(wxCoord x,
                                             wxCoord WXUNUSED(width),
                                             wxCoord WXUNUSED(widthTotal)) const
{
    // wxQt mirrors the coordinates of RTL windows automatically, so don't
    // redo it ourselves
    return x;
}

#if wxUSE_DRAG_AND_DROP
void wxWindowQt::SetDropTarget( wxDropTarget *dropTarget )
{
    if ( m_dropTarget == dropTarget )
        return;

    if ( m_dropTarget != nullptr )
    {
        m_dropTarget->Disconnect();
        delete m_dropTarget;
    }

    m_dropTarget = dropTarget;

    if ( m_dropTarget != nullptr )
    {
        m_dropTarget->ConnectTo(m_qtWindow);
    }
}
#endif

void wxWindowQt::SetWindowStyleFlag( long style )
{
    wxWindowBase::SetWindowStyleFlag( style );

//    wxMISSING_IMPLEMENTATION( "wxWANTS_CHARS, wxTAB_TRAVERSAL" );
//    // wxFULL_REPAINT_ON_RESIZE: Qt::WResizeNoErase (marked obsolete)
//    // wxCLIP_CHILDREN: Used in window for
//    //   performance, apparently not needed.
//
//    // wxWANTS_CHARS: Need to reimplement event()
//    //   See: http://doc.qt.nokia.com/latest/qwidget.html#events
//    // wxTAB_TRAVERSAL: reimplement focusNextPrevChild()
//

    QtApplyFrameBorder();
}

wxSize wxWindowQt::GetWindowBorderSize() const
{
    wxCoord border;
    switch ( GetBorder() )
    {
        case wxBORDER_STATIC:
        case wxBORDER_SIMPLE:
        case wxBORDER_SUNKEN:
        case wxBORDER_RAISED:
        case wxBORDER_THEME:
            border = 1;
            break;

        default:
            wxFAIL_MSG( wxT("unknown border style") );
            wxFALLTHROUGH;

        case wxBORDER_NONE:
            border = 0;
    }

    return 2 * wxSize(border, border);
}

void wxWindowQt::SetExtraStyle( long exStyle )
{
    long exStyleOld = GetExtraStyle();
    if ( exStyle == exStyleOld )
        return;

    // update the internal variable
    wxWindowBase::SetExtraStyle(exStyle);

    if (!GetHandle())
        return;

    // Turns on/off Qt::WindowContextHelpButtonHint flag.
    GetHandle()->setWindowFlag(Qt::WindowContextHelpButtonHint, (exStyle & wxWS_EX_CONTEXTHELP));
}



void wxWindowQt::DoClientToScreen( int *x, int *y ) const
{
    // The client origin must be the origin of the widget we paint on and
    // which receives the mouse events, i.e. the viewport for the scroll areas
    // (so that neither their frame nor scrollbars are included, and this is
    // where their children are placed) and the main widget otherwise.
    //
    // Notice that this is different from QtGetClientWidget(): for wxFrame
    // the latter returns the central widget, which is below the menu bar and
    // the tool bars, but wxFrame is painted and gets its mouse events in the
    // QMainWindow coordinates, so using it here would make the positions
    // used by e.g. wxAuiManager for drawing and hit testing inconsistent.
    QWidget* const qtWidget = wxQtGetDrawingWidget(m_qtContainer, GetHandle());

    if ( GetLayoutDirection() == wxLayout_RightToLeft )
    {
        int width;
        DoGetClientSize(&width, nullptr);
        *x = width - *x;
    }

    QPoint screenPosition = qtWidget->mapToGlobal( QPoint( *x, *y ));
    *x = screenPosition.x();
    *y = screenPosition.y();
}


void wxWindowQt::DoScreenToClient( int *x, int *y ) const
{
    // See DoClientToScreen() for the choice of the widget.
    QWidget* const qtWidget = wxQtGetDrawingWidget(m_qtContainer, GetHandle());

    QPoint clientPosition = qtWidget->mapFromGlobal( QPoint( *x, *y ));

    if ( GetLayoutDirection() == wxLayout_RightToLeft )
    {
        int width;
        DoGetClientSize(&width, nullptr);
        clientPosition.setX(width - clientPosition.x());
    }

    *x = clientPosition.x();
    *y = clientPosition.y();
}


void wxWindowQt::DoCaptureMouse()
{
    wxCHECK_RET( GetHandle() != nullptr, wxT("invalid window") );
    s_capturedWindow = this;
}


void wxWindowQt::DoReleaseMouse()
{
    wxCHECK_RET( GetHandle() != nullptr, wxT("invalid window") );
    s_capturedWindow = nullptr;
}

void wxWindowQt::QtReleaseMouseAndNotify()
{
    s_capturedWindow = nullptr;

    while ( auto qtWidget = QWidget::mouseGrabber() )
    {
        qtWidget->releaseMouse();
    }

    NotifyCaptureLost();
}

wxWindowQt *wxWindowBase::GetCapture()
{
    return s_capturedWindow;
}

void wxWindowQt::DoFreeze()
{
    GetHandle()->setUpdatesEnabled(false);
}

void wxWindowQt::DoThaw()
{
    GetHandle()->setUpdatesEnabled(true);
}

void wxWindowQt::DoGetPosition(int *x, int *y) const
{
    QWidget *qtWidget = GetHandle();

    // The Qt position is stale until the parent gets its resize event,
    // so use the logical one if it's mirrored (in RTL layout).
    *x = wxQtIsMirroredInParent(this) ? m_qtLogicalX : qtWidget->x();
    *y = qtWidget->y();
}

namespace
{
inline wxSize wxQtSetClientSize(QWidget* qtWidget, int width, int height)
{
    // There doesn't seem to be any way to change Qt frame size directly, so
    // change the widget size, but take into account the extra margins
    // corresponding to the frame decorations.
    const QSize frameSize = qtWidget->frameSize();
    const QSize innerSize = qtWidget->geometry().size();
    const QSize frameSizeDiff = frameSize - innerSize;

    int clientWidth = std::max(width - frameSizeDiff.width(), 0);
    int clientHeight = std::max(height - frameSizeDiff.height(), 0);

    qtWidget->resize(clientWidth, clientHeight);

    return wxSize(clientWidth, clientHeight);
}
}

void wxWindowQt::DoGetSize(int *width, int *height) const
{
    const QSize size =  GetHandle()->frameSize();

    if (width)  *width = size.width();
    if (height) *height = size.height();
}



void wxWindowQt::DoSetSize(int x, int y, int width, int height, int sizeFlags )
{
    int currentX, currentY;
    GetPosition( &currentX, &currentY );
    if ( x == wxDefaultCoord && !( sizeFlags & wxSIZE_ALLOW_MINUS_ONE ))
        x = currentX;
    if ( y == wxDefaultCoord && !( sizeFlags & wxSIZE_ALLOW_MINUS_ONE ))
        y = currentY;

    // Should we use the best size:

    if (( width == wxDefaultCoord && ( sizeFlags & wxSIZE_AUTO_WIDTH )) ||
        ( height == wxDefaultCoord && ( sizeFlags & wxSIZE_AUTO_HEIGHT )))
    {
        const wxSize BEST_SIZE = GetBestSize();
        if ( width == wxDefaultCoord && ( sizeFlags & wxSIZE_AUTO_WIDTH ))
            width = BEST_SIZE.x;
        if ( height == wxDefaultCoord && ( sizeFlags & wxSIZE_AUTO_HEIGHT ))
            height = BEST_SIZE.y;
    }

    int w, h;
    GetSize(&w, &h);
    if (width == -1)
        width = w;
    if (height == -1)
        height = h;

    DoMoveWindow( x, y, width, height );

    // An annoying feature of Qt
    // if a control is created with size of zero, it is set as hidden by qt
    // if it is then resized, in some cases it remains hidden, so it
    // needs to be shown here
    if (m_qtWindow && !m_qtWindow->isVisible() && IsShown())
        m_qtWindow->show();
}


void wxWindowQt::DoGetClientSize(int *width, int *height) const
{
    QWidget *qtWidget = QtGetClientWidget();
    wxCHECK_RET(qtWidget, "window must be created");

    const QSize size = (m_pendingClientSize != wxDefaultSize)
        ? wxQtConvertSize(m_pendingClientSize)
        : qtWidget->geometry().size();

    if (width)  *width = size.width();
    if (height) *height = size.height();
}


void wxWindowQt::DoSetClientSize(int width, int height)
{
    QWidget *qtWidget = QtGetClientWidget();
    wxCHECK_RET( qtWidget, "window must be created" );

    int x, y;
    DoGetPosition(&x, &y);
    DoMoveWindow(x, y, width, height);

    // Ensure that this window is correctly positioned in RTL layout.

    QRect geometry = qtWidget->geometry();
    const int dx = width - geometry.width();
    geometry.setWidth( width );
    geometry.setHeight( height );
    qtWidget->setGeometry( geometry );

    if ( GetLayoutDirection() == wxLayout_RightToLeft )
    {
        for ( const auto child : GetChildren() )
        {
            if ( child->IsTopLevel() )
                continue;

            wxPoint pos = child->GetPosition();
            pos.x -= dx;
            child->SetPosition(pos);
        }
    }
}

void wxWindowQt::DoMoveWindow(int x, int y, int width, int height)
{
    QWidget *qtWidget = GetHandle();

    m_qtLogicalX = x;

    const auto clientSize = wxQtSetClientSize(qtWidget, width, height);

    if ( qtWidget->testAttribute(Qt::WA_PendingResizeEvent) )
    {
        m_pendingClientSize = clientSize;
    }

    if ( wxQtIsMirroredInParent(this) )
    {
        int w;
        GetParent()->GetClientSize(&w, nullptr);
        x = w - (x + width);
    }

    qtWidget->move( x, y );
}

#if wxUSE_TOOLTIPS
void wxWindowQt::QtApplyToolTip(const wxString& text)
{
    GetHandle()->setToolTip(wxQtConvertString(text));
}

void wxWindowQt::DoSetToolTip( wxToolTip *tip )
{
    if ( m_tooltip == tip )
        return;

    wxWindowBase::DoSetToolTip( tip );

    if ( m_tooltip )
        m_tooltip->SetWindow(this);
    else
        QtApplyToolTip(wxString());
}
#endif // wxUSE_TOOLTIPS


#if wxUSE_MENUS
bool wxWindowQt::DoPopupMenu(wxMenu *menu, int x, int y)
{
    menu->UpdateUI();

    QPoint pt;
    if (x == wxDefaultCoord && y == wxDefaultCoord)
        pt = QCursor::pos();
    else
    {
        if ( GetLayoutDirection() == wxLayout_RightToLeft )
        {
            menu->GetHandle()->setLayoutDirection(Qt::RightToLeft);
            int width;
            DoGetClientSize(&width, nullptr);

            x = width - (x + menu->GetHandle()->sizeHint().width());
        }

        pt = GetHandle()->mapToGlobal(QPoint(x, y));
    }

    menu->GetHandle()->exec(pt);

    return true;
}
#endif // wxUSE_MENUS

#if wxUSE_ACCEL
void wxWindowQt::SetAcceleratorTable( const wxAcceleratorTable& accel )
{
    wxCHECK_RET(GetHandle(), "Window has not been created");

    wxWindowBase::SetAcceleratorTable( accel );

    // Disable previously set accelerators
    for ( wxVector<QShortcut*>::const_iterator it = m_qtShortcuts.begin();
          it != m_qtShortcuts.end(); ++it )
    {
        delete *it;
    }

    m_qtShortcuts = accel.ConvertShortcutTable(GetHandle());

    // Connect shortcuts to window
    for ( wxVector<QShortcut*>::const_iterator it = m_qtShortcuts.begin();
          it != m_qtShortcuts.end(); ++it )
    {
        QObject::connect( *it, &QShortcut::activated, m_qtShortcutHandler.get(), &wxQtShortcutHandler::activated );
        QObject::connect( *it, &QShortcut::activatedAmbiguously, m_qtShortcutHandler.get(), &wxQtShortcutHandler::activated );
    }
}
#endif // wxUSE_ACCEL

void wxWindowQt::QtApplyFrameBorder()
{
    // wxBORDER_XXX styles can only be applied if GetHandle() is a QFrame object.
    if ( auto qtFrame = qobject_cast<QFrame*>(GetHandle()) )
    {
        if ( HasFlag(wxBORDER_NONE) )
        {
            qtFrame->setFrameStyle(QFrame::NoFrame);
        }
        else if ( HasFlag(wxBORDER_SIMPLE) )
        {
            qtFrame->setFrameStyle(QFrame::Box | QFrame::Plain);
        }
        else if ( HasFlag(wxBORDER_THEME) )
        {
            qtFrame->setFrameStyle(QFrame::StyledPanel | QFrame::Plain);
        }
        else if ( HasFlag(wxBORDER_RAISED) )
        {
            qtFrame->setFrameStyle(QFrame::Panel | QFrame::Raised);
        }
        else if ( HasFlag(wxBORDER_SUNKEN) )
        {
            qtFrame->setFrameStyle(QFrame::Panel | QFrame::Sunken);
        }
    }
}

bool wxWindowQt::SetBackgroundStyle(wxBackgroundStyle style)
{
    if (!wxWindowBase::SetBackgroundStyle(style))
        return false;
    // NOTE this could be called before creation, so it will be delayed:
    return QtSetBackgroundStyle();
}

bool wxWindowQt::QtSetBackgroundStyle()
{
    // if it is a scroll area, don't make transparent (invisible) scroll bars:
    QWidget* const widget = wxQtGetDrawingWidget(m_qtContainer, GetHandle());

    // check if the control is created (wxGTK requires calling it before):
    if ( widget != nullptr )
    {
        if (m_backgroundStyle == wxBG_STYLE_PAINT)
        {
            // wx paint handler will draw the invalidated region completely:
            widget->setAttribute(Qt::WA_OpaquePaintEvent);
        }
        else if (m_backgroundStyle == wxBG_STYLE_TRANSPARENT)
        {
            widget->setAttribute(Qt::WA_TranslucentBackground);
            // avoid a default background color (usually black):
            widget->setStyleSheet("background:transparent;");
        }
        else if (m_backgroundStyle == wxBG_STYLE_SYSTEM)
        {
            // let Qt erase the background by default
            // (note that wxClientDC will not work)
            //widget->setAutoFillBackground(true);
            // use system colors for background (default in Qt)
            widget->setAttribute(Qt::WA_NoSystemBackground, false);
        }
        else if (m_backgroundStyle == wxBG_STYLE_ERASE)
        {
            // erase events will be fired, if not handled, wx will clear the DC
            widget->setAttribute(Qt::WA_OpaquePaintEvent);
            // Qt should not clear the background (default):
            widget->setAutoFillBackground(false);
        }
    }
    return true;
}


bool wxWindowQt::IsTransparentBackgroundSupported(wxString* WXUNUSED(reason)) const
{
    return true;
}

bool wxWindowQt::SetTransparent(wxByte alpha)
{
    // For Qt, range is between 1 (opaque) and 0 (transparent)
    GetHandle()->setWindowOpacity(alpha/255.0);
    return true;
}


bool wxWindowQt::SetBackgroundColour(const wxColour& colour)
{
    if ( !wxWindowBase::SetBackgroundColour(colour) )
        return false;

    // Note that this function may be called before the window is created.
    QWidget *widget = QtGetParentWidget();
    if ( widget && colour.IsOk() )
        wxQtChangeRoleColour(widget->backgroundRole(), widget, colour);

    return true;
}

bool wxWindowQt::SetForegroundColour(const wxColour& colour)
{
    if (!wxWindowBase::SetForegroundColour(colour))
        return false;

    // Note that this function may be called before the window is created.
    QWidget *widget = QtGetParentWidget();
    if ( widget )
        wxQtChangeRoleColour(widget->foregroundRole(), widget, colour);

    return true;
}

wxVisualAttributes wxWindowQt::GetDefaultAttributes() const
{
    wxVisualAttributes attrs = wxWindowBase::GetDefaultAttributes();

    // Use the colours of the native widget, if it already exists.
    if ( const QWidget* const widget = GetHandle() )
    {
        const QPalette& palette = widget->palette();
        attrs.colFg = wxColour(palette.windowText().color());
        attrs.colBg = wxColour(palette.window().color());
    }

    return attrs;
}

void wxWindowQt::SetDoubleBuffered(bool on)
{
    wxCHECK_RET( GetHandle(), "invalid window" );

    // Quoting from the Qt docs:
    // ---------------------------
    // Indicates that the widget wants to draw directly onto the screen. Widgets
    // with this attribute set do not participate in composition management, i.e.
    // they cannot be semi-transparent or shine through semi-transparent overlapping
    // widgets. Note: This flag is only supported on X11 and it disables double buffering.
    // On Qt for Embedded Linux, the flag only works when set on a top-level widget and it
    // relies on support from the active screen driver. This flag is set or cleared by the
    // widget's author. To render outside of Qt's paint system, e.g., if you require native
    // painting primitives, you need to reimplement QWidget::paintEngine() to return 0 and
    // set this flag.

    GetHandle()->setAttribute(Qt::WA_PaintOnScreen, !on);
}

bool wxWindowQt::IsDoubleBuffered() const
{
    return !GetHandle()->testAttribute(Qt::WA_PaintOnScreen);
}

bool wxWindowQt::QtHandlePaintEvent ( QWidget *handler, QPaintEvent *event )
{
    /* If this window has scrollbars, only let wx handle the event if it is
     * for the client area (the scrolled part). Events for the whole window
     * (including scrollbars and maybe status or menu bars are handled by Qt */

    if ( (m_qtContainer &&
          m_qtContainer != handler) || handler != GetHandle() )
    {
        return false;
    }

    // Prepare the Qt painter:
    QWidget* const widget = wxQtGetDrawingWidget(m_qtContainer, GetHandle());

    // Start the paint in the viewport if _widget_ is a scroll area, because
    // QAbstractScrollArea can only draw in it. Start the paint in the widget
    // itself otherwise.
    const bool ok = m_qtPainter->begin( widget );

    if (m_qtPainter->device()->depth() > 1)
    {
        m_qtPainter->setRenderHints(QPainter::Antialiasing,
                                    true);
    }

    if ( ok )
    {
        bool handled;

        auto qtRegion = event->region();

        if ( GetLayoutDirection() == wxLayout_RightToLeft )
        {
            int w;
            GetClientSize(&w, nullptr);
            QTransform matrix;
            matrix.translate(w, 0);
            matrix.scale(-1, 1);

            m_qtPainter->setWorldTransform(matrix);

            qtRegion = matrix.map(qtRegion);
        }

        // use the Qt event region:
        m_updateRegion.QtSetRegion( qtRegion );

        if ( !m_qtPicture )
        {
            // Real paint event (not for wxClientDC), prepare the background
            switch ( GetBackgroundStyle() )
            {
                case wxBG_STYLE_TRANSPARENT:
                    if (IsTransparentBackgroundSupported())
                    {
                        // Set a transparent background, so that overlaying in parent
                        // might indeed let see through where this child did not
                        // explicitly paint. See wxBG_STYLE_SYSTEM for more comment
                    }
                    break;
                case wxBG_STYLE_ERASE:
                    {
                        // the background should be cleared by qt auto fill
                        // send the erase event (properly creating a DC for it)
                        wxPaintDC dc( this );
                        dc.SetDeviceClippingRegion( m_updateRegion );

                        wxEraseEvent erase( GetId(), &dc );
                        erase.SetEventObject(this);
                        if ( ProcessWindowEvent(erase) )
                        {
                            // background erased, don't do it again
                            break;
                        }
                        // Ensure DC is cleared if handler didn't and Qt will not do it
                        if ( !GetHandle()->autoFillBackground() )
                        {
                            wxLogTrace(TRACE_QT_WINDOW, wxT("wxWindow::QtHandlePaintEvent %s clearing DC to %s"),
                                       GetName(), GetBackgroundColour().GetAsString()
                                       );
                            dc.SetBackground(GetBackgroundColour());
                            dc.Clear();
                        }
                    }
                    wxFALLTHROUGH;
                case wxBG_STYLE_SYSTEM:
                    if ( GetThemeEnabled() )
                    {
                        // let qt render the background:
                        // commented out as this will cause recursive painting
                        // this should be done outside using setBackgroundRole
                        // setAutoFillBackground or setAttribute
                        //wxWindowDC dc( (wxWindow*)this );
                        //widget->render(m_qtPainter);
                    }
                    break;
                case wxBG_STYLE_PAINT:
                    // nothing to do: window will be painted over in EVT_PAINT
                    break;

                case wxBG_STYLE_COLOUR:
                    wxFAIL_MSG( "unsupported background style" );
            }

            // send the paint event (wxWindowDC will draw directly):
            wxPaintEvent paint( this );
            handled = ProcessWindowEvent(paint);
            m_updateRegion.Clear();
        }
        else
        {
            // Data from wxClientDC, paint it
            m_qtPicture->play( m_qtPainter.get() );
            // Reset picture
            m_qtPicture.reset();
            handled = true;
        }

        // commit changes of the painter to the widget
        m_qtPainter->end();

        return handled;
    }
    else
    {
        // Painter didn't begun, not handled by wxWidgets:
        wxLogTrace(TRACE_QT_WINDOW, wxT("wxWindow::QtHandlePaintEvent %s Qt widget painter begin failed"), GetName() );
        return false;
    }
}

bool wxWindowQt::QtHandleResizeEvent ( QWidget *WXUNUSED( handler ), QResizeEvent *event )
{
    if ( GetLayoutDirection() == wxLayout_RightToLeft )
    {
        QtPlaceChildren();
    }

    m_pendingClientSize = wxDefaultSize;

    wxSizeEvent e( wxQtConvertSize( event->size() ) );
    e.SetEventObject(this);

    return ProcessWindowEvent( e );
}

bool wxWindowQt::QtHandleWheelEvent ( QWidget *WXUNUSED( handler ), QWheelEvent *event )
{
    wxMouseEvent e( wxEVT_MOUSEWHEEL );
#if (QT_VERSION >= QT_VERSION_CHECK(5, 15, 0))
    QPoint qPt = event->position().toPoint();

    // Note that angleDelta() uses the same units as wxMouseEvent, i.e. 1/8 of
    // degree, so we don't need to scale it, but positive horizontal values
    // mean scrolling to the left in Qt, while they mean scrolling to the right
    // in wx, so we do need to negate them.
    const QPoint angleDelta = event->angleDelta();
    wxMouseWheelAxis wheelAxis;
    int wheelRotation;
    if ( angleDelta.y() != 0 || angleDelta.x() == 0 )
    {
        wheelAxis = wxMOUSE_WHEEL_VERTICAL;
        wheelRotation = angleDelta.y();
    }
    else
    {
        wheelAxis = wxMOUSE_WHEEL_HORIZONTAL;
        wheelRotation = -angleDelta.x();
    }
#else
    QPoint qPt = event->pos();
    wxMouseWheelAxis wheelAxis = event->orientation() == Qt::Vertical
                               ? wxMOUSE_WHEEL_VERTICAL : wxMOUSE_WHEEL_HORIZONTAL;
    int wheelRotation = event->delta();
    if ( wheelAxis == wxMOUSE_WHEEL_HORIZONTAL )
        wheelRotation = -wheelRotation;
#endif
    e.m_synthesized = event->source() != Qt::MouseEventSource::MouseEventNotSynthesized;
    e.SetPosition( wxQtConvertPoint( qPt ) );
    e.SetEventObject(this);

    e.m_wheelAxis = wheelAxis;
    e.m_wheelRotation = wheelRotation;
    e.m_linesPerAction = 3;
    e.m_wheelDelta = 120;

    return ProcessWindowEvent( e );
}


void wxWindowQt::QtFillKeyEvent( wxKeyEvent& e, const QKeyEvent *event ) const
{
    e.SetEventObject(const_cast<wxWindowQt*>(this));
    // TODO: m_x, m_y
    e.m_keyCode = wxQtConvertKeyCode( event->key(), event->modifiers() );

    if ( event->text().isEmpty() )
        e.m_uniChar = 0;
    else
        e.m_uniChar = event->text().at( 0 ).unicode();

    e.m_rawCode = event->nativeVirtualKey();
    e.m_rawFlags = event->nativeModifiers();
    e.m_isRepeat = event->isAutoRepeat();

    // Modifiers
    wxQtFillKeyboardModifiers( event->modifiers(), &e );
}

#if wxUSE_ACCEL

wxWindowQt::AcceleratorVerdict
wxWindowQt::QtShouldUseAccelerator ( QKeyEvent *event )
{
    wxKeyEvent e( wxEVT_KEY_DOWN );
    QtFillKeyEvent( e, event );

    wxAcceleratorEntry entry;
    if ( !FindAcceleratorForKey(e, entry, nullptr) )
    {
        // This key is not used by any accelerator anyhow.
        return AcceleratorVerdict::Nothing;
    }

    if ( ShouldUseAcceleratorForKey(e, entry.GetCommand(), entry.GetMenuItem()) )
        return AcceleratorVerdict::Accel;

    return AcceleratorVerdict::Window;
}

#endif // wxUSE_ACCEL

bool wxWindowQt::QtHandleKeyEvent ( QWidget *WXUNUSED( handler ), QKeyEvent *event )
{
    // qt sends keyup and keydown events for autorepeat, but this is not
    // normal for wx which only sends repeated keydown events
    // discard repeated keyup events
    if ( event->isAutoRepeat() && event->type() == QEvent::KeyRelease )
        return true;

    bool handled = false;

    // Build the event
    wxKeyEvent e( event->type() == QEvent::KeyPress ? wxEVT_KEY_DOWN : wxEVT_KEY_UP );
    QtFillKeyEvent( e, event );

    handled = ProcessWindowEvent( e );

    // On key presses, send the EVT_CHAR event
    if ( !handled && event->type() == QEvent::KeyPress )
    {
        // For compatibility with wxMSW, don't generate wxEVT_CHAR event for
        // the following keys: SHIFT, CONTROL, MENU, CAPITAL, NUMLOCK and SCROLL.
        switch ( event->key() )
        {
            case Qt::Key_Shift:
            case Qt::Key_Control:
            case Qt::Key_Meta:
            case Qt::Key_Alt:
            case Qt::Key_AltGr:
            case Qt::Key_CapsLock:
            case Qt::Key_NumLock:
            case Qt::Key_ScrollLock:
                // Skip event generation.
                return handled;
        }

        e.SetEventType( wxEVT_CHAR );
        e.SetEventObject(this);

        // Translated key code (including control + letter -> 1-26)
        int translated = 0;
        if ( !event->text().isEmpty() )
            translated = event->text().at( 0 ).toLatin1();
        if ( translated )
            e.m_keyCode = translated;

        handled = ProcessWindowEvent( e );
    }

    return handled;
}

bool wxWindowQt::QtHandleMouseEvent ( QWidget *handler, QMouseEvent *event )
{
    // Convert event type
    wxEventType wxType = 0;
    switch ( event->type() )
    {
        case QEvent::MouseButtonDblClick:
            switch ( event->button() )
            {
                case Qt::LeftButton:
                    wxType = wxEVT_LEFT_DCLICK;
                    break;
                case Qt::RightButton:
                    wxType = wxEVT_RIGHT_DCLICK;
                    break;
                case Qt::MiddleButton:
                    wxType = wxEVT_MIDDLE_DCLICK;
                    break;
                case Qt::XButton1:
                    wxType = wxEVT_AUX1_DCLICK;
                    break;
                case Qt::XButton2:
                    wxType = wxEVT_AUX2_DCLICK;
                    break;
                case Qt::NoButton:
                case Qt::MouseButtonMask: // Not documented ?
                default:
                    return false;
            }
            break;
        case QEvent::MouseButtonPress:
            switch ( event->button() )
            {
                case Qt::LeftButton:
                    wxType = wxEVT_LEFT_DOWN;
                    break;
                case Qt::RightButton:
                    wxType = wxEVT_RIGHT_DOWN;
                    break;
                case Qt::MiddleButton:
                    wxType = wxEVT_MIDDLE_DOWN;
                    break;
                case Qt::XButton1:
                    wxType = wxEVT_AUX1_DOWN;
                    break;
                case Qt::XButton2:
                    wxType = wxEVT_AUX2_DOWN;
                    break;
                case Qt::NoButton:
                case Qt::MouseButtonMask: // Not documented ?
                default:
                    return false;
            }
            break;
        case QEvent::MouseButtonRelease:
            switch ( event->button() )
            {
                case Qt::LeftButton:
                    wxType = wxEVT_LEFT_UP;
                    break;
                case Qt::RightButton:
                    wxType = wxEVT_RIGHT_UP;
                    break;
                case Qt::MiddleButton:
                    wxType = wxEVT_MIDDLE_UP;
                    break;
                case Qt::XButton1:
                    wxType = wxEVT_AUX1_UP;
                    break;
                case Qt::XButton2:
                    wxType = wxEVT_AUX2_UP;
                    break;
                case Qt::NoButton:
                case Qt::MouseButtonMask: // Not documented ?
                default:
                    return false;
            }
            break;
        case QEvent::MouseMove:
            wxType = wxEVT_MOTION;
            break;
        default:
            // Unknown event type
            wxFAIL_MSG( "Unknown mouse event type" );
    }

    // Fill the event

    // Use screen position as the event might originate from a different
    // Qt window than this one.
#if QT_VERSION_MAJOR >= 6
    const wxPoint mousePos = ScreenToClient(wxQtConvertPoint(event->globalPosition().toPoint()));
#else
    const wxPoint mousePos = ScreenToClient(wxQtConvertPoint(event->globalPos()));
#endif

    wxMouseEvent e( wxType );
    e.SetEventObject(this);
    e.m_clickCount = -1;
    e.m_synthesized = event->source() != Qt::MouseEventSource::MouseEventNotSynthesized;
    e.SetPosition(mousePos);

    // Mouse buttons
    wxQtFillMouseButtons( event->buttons(), &e );

    // Keyboard modifiers
    wxQtFillKeyboardModifiers( event->modifiers(), &e );

    bool processed = ProcessWindowEvent( e );

    if ( wxType == wxEVT_MOTION && QtGetParentWidget() == handler )
    {
        /* Qt doesn't emit leave/enter events while the mouse is grabbed
        * and it automatically grabs the mouse while dragging. In that cases
        * we emulate the enter and leave events */

        static QWidget* s_targetHandler = nullptr;

        QtSendSetCursorEvent(this, mousePos);

        const auto qtMousePos = wxQtConvertPoint(mousePos);

        // Determine if mouse is inside the widget, see below...
        bool mouseInside = handler->rect().contains(qtMousePos);

        if ( !s_targetHandler && mouseInside )
        {
            s_targetHandler = handler;
        }

        if ( QApplication::mouseButtons() != Qt::NoButton )
        {
            if ( mouseInside )
            {
                // Quoting wx docs: the mouse is considered to be inside the window if
                // it is in the window client area and not inside one of its children.
                auto rgn = handler->childrenRegion();
                if ( rgn.rectCount() > 1 )
                {
                    rgn = QRegion(handler->rect()) - rgn;
                    mouseInside = rgn.contains(qtMousePos);
                }
            }

            // Generate mouse enter/leaves for target handler only
            if ( m_mouseInside != mouseInside && s_targetHandler == handler )
            {
                e.SetEventType(mouseInside ? wxEVT_ENTER_WINDOW : wxEVT_LEAVE_WINDOW);

                processed = ProcessWindowEvent( e ) && processed;

            }
        }
        else // No mouse button is pressed
        {
            s_targetHandler = nullptr; // reset
        }

        m_mouseInside = mouseInside;
    }

    return processed;
}

bool wxWindowQt::QtHandleEnterEvent ( QWidget *handler, QEvent *event )
{
    static QWidget* s_handlerParent = nullptr;

    const bool isEnterEvent = event->type() == QEvent::Enter;

    // Notice that Qt doesn't generate Enter/Leave events for parent widget when
    // the mouse enters/leaves a child widget. And for consistency with the wx
    // documentation, we should generate the events manually for s_handlerParent.
    if ( s_handlerParent != handler )
    {
        s_handlerParent = handler->parentWidget();

        if ( s_handlerParent )
        {
            QEvent qtEvent(isEnterEvent ? QEvent::Leave : QEvent::Enter);
            QApplication::sendEvent(s_handlerParent, &qtEvent);
        }
    }
    else // s_handlerParent == handler
    {
        if ( isEnterEvent && !s_handlerParent->underMouse() )
        {
            return false;
        }
    }

    s_handlerParent = nullptr;

    wxMouseEvent e( isEnterEvent ? wxEVT_ENTER_WINDOW : wxEVT_LEAVE_WINDOW );
    e.m_clickCount = 0;
    e.SetPosition( wxQtConvertPoint( handler->mapFromGlobal( QCursor::pos() ) ) );
    e.SetEventObject(this);

    // Mouse buttons
    wxQtFillMouseButtons( QApplication::mouseButtons(), &e );

    // Keyboard modifiers
    wxQtFillKeyboardModifiers( QApplication::keyboardModifiers(), &e );

    return ProcessWindowEvent( e );
}

bool wxWindowQt::QtHandleMoveEvent ( QWidget *handler, QMoveEvent *event )
{
    if ( GetHandle() != handler )
        return false;

    wxMoveEvent e( wxQtConvertPoint( event->pos() ), GetId() );
    e.SetEventObject(this);

    return ProcessWindowEvent( e );
}

bool wxWindowQt::QtHandleShowEvent ( QWidget *handler, QEvent *event )
{
    if ( GetHandle() != handler )
        return false;

    if ( handler != QtGetClientWidget() &&
         handler->testAttribute(Qt::WA_PendingResizeEvent) )
    {
        const auto frameSize = handler->geometry().size();
        wxQtSetClientSize(handler, frameSize.width(), frameSize.height());
    }

    wxShowEvent e(GetId(), event->type() == QEvent::Show);
    e.SetEventObject(this);

    return ProcessWindowEvent( e );
}

bool wxWindowQt::QtHandleChangeEvent ( QWidget *handler, QEvent *event )
{
    if ( GetHandle() != handler )
        return false;

    if ( event->type() == QEvent::ActivationChange )
    {
        wxActivateEvent e( wxEVT_ACTIVATE, handler->isActiveWindow(), GetId() );
        e.SetEventObject(this);

        return ProcessWindowEvent( e );
    }
    else
        return false;
}

// Returns true if the closing should be vetoed and false if the window should be closed.
bool wxWindowQt::QtHandleCloseEvent ( QWidget *handler, QCloseEvent *WXUNUSED( event ) )
{
    if ( GetHandle() != handler )
        return false;

    // This is required as Qt will still send out close events when the window is disabled.
    if ( !IsEnabled() )
        return true;

    return !Close();
}

bool wxWindowQt::QtHandleContextMenuEvent ( QWidget *WXUNUSED( handler ), QContextMenuEvent *event )
{
    const wxPoint pos =
        event->reason() == QContextMenuEvent::Keyboard
            ? wxDefaultPosition
            : wxQtConvertPoint( event->globalPos() );
    return WXSendContextMenuEvent(pos);
}

bool wxWindowQt::QtHandleFocusEvent ( QWidget *WXUNUSED( handler ), QFocusEvent *event )
{
    wxFocusEvent e( event->gotFocus() ? wxEVT_SET_FOCUS : wxEVT_KILL_FOCUS, GetId() );
    e.SetEventObject(this);
    e.SetWindow(event->gotFocus() ? this : FindFocus());

    bool handled = ProcessWindowEvent( e );

    wxWindowQt *parent = GetParent();
    if ( event->gotFocus() && parent )
    {
        wxChildFocusEvent childEvent( this );
        parent->ProcessWindowEvent( childEvent );
    }

    return handled;
}

#if wxUSE_ACCEL
void wxWindowQt::QtHandleShortcut ( int command )
{
    if (command != -1)
    {
        wxCommandEvent menu_event( wxEVT_COMMAND_MENU_SELECTED, command );
        bool ret = ProcessWindowEvent( menu_event );

        if ( !ret )
        {
            // if the accelerator wasn't handled as menu event, try
            // it as button click (for compatibility with other
            // platforms):
            wxCommandEvent button_event( wxEVT_COMMAND_BUTTON_CLICKED, command );
            button_event.SetEventObject(this);
            ProcessWindowEvent( button_event );
        }
    }
}
#endif // wxUSE_ACCEL

QWidget *wxWindowQt::GetHandle() const
{
    return m_qtWindow;
}

void wxWindowQt::QtSetPicture( QPicture* pict )
{
    m_qtPicture.reset(pict);
}

QPainter *wxWindowQt::QtGetPainter()
{
    return m_qtPainter.get();
}

bool wxWindowQt::QtCanPaintWithoutActivePainter() const
{
    return false;
}

bool wxWindowQt::EnableTouchEvents(int eventsMask)
{
    wxCHECK_MSG( GetHandle(), false, "can't be called before creating the window" );

    if ( eventsMask == wxTOUCH_NONE )
    {
        m_qtWindow->setAttribute(Qt::WA_AcceptTouchEvents, false);
        return true;
    }

    if ( eventsMask & wxTOUCH_RAW_EVENTS )
    {
        m_qtWindow->setAttribute(Qt::WA_AcceptTouchEvents, true);
    }
    if ( eventsMask & wxTOUCH_PRESS_GESTURES )
    {
        m_qtWindow->setAttribute(Qt::WA_AcceptTouchEvents, true);
        m_qtWindow->grabGesture(Qt::TapAndHoldGesture);
        QTapAndHoldGesture::setTimeout ( 1000 );
    }
    if ( eventsMask & wxTOUCH_PAN_GESTURES )
    {
        m_qtWindow->setAttribute(Qt::WA_AcceptTouchEvents, true);
        m_qtWindow->grabGesture(Qt::PanGesture);
    }
    if ( eventsMask & wxTOUCH_ZOOM_GESTURE )
    {
        m_qtWindow->setAttribute(Qt::WA_AcceptTouchEvents, true);
        m_qtWindow->grabGesture(Qt::PinchGesture);
    }

    return true;
}
