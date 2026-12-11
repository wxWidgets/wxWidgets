////////////////////////////////////////////////////////////////////////////
// Name:        src/stc/ScintillaWX.cpp
// Purpose:     A wxWidgets implementation of Scintilla.  A class derived
//              from ScintillaBase that uses the "wx platform" defined in
//              PlatformWX.cxx  This class is one end of a bridge between
//              the wx world and the Scintilla world.  It needs a peer
//              object of type wxStyledTextCtrl to function.
//
// Author:      Robin Dunn
//
// Created:     13-Jan-2000
// Copyright:   (c) 2000 by Total Control Software
// Licence:     wxWindows licence
/////////////////////////////////////////////////////////////////////////////

// For compilers that support precompilation, includes "wx.h".
#include "wx/wxprec.h"


#if wxUSE_STC

#ifndef WX_PRECOMP
    #include "wx/scrolbar.h"
    #include "wx/math.h"
    #include "wx/menu.h"
    #include "wx/timer.h"
#endif // WX_PRECOMP

#include "wx/textbuf.h"
#include "wx/dataobj.h"
#include "wx/clipbrd.h"
#include "wx/dnd.h"
#include "wx/image.h"
#include "wx/scopedarray.h"
#include "wx/dcbuffer.h"

#include "ScintillaWX.h"
#include "wx/stc/stc.h"
#include "PlatWX.h"

#include "Lexilla.h"
#include "LexillaAccess.h"

#ifdef __WXMSW__
    #include "wx/msw/private.h" // GetHwndOf()
    #include "wx/msw/private/imm.h"

    #include <richedit.h> // EM_EXGETSEL, CHARRANGE
#endif
#ifdef __WXGTK__
    #include <gdk/gdk.h>
#endif

//----------------------------------------------------------------------
// Helper classes

class wxSTCTimer : public wxTimer {
public:
    wxSTCTimer(ScintillaWX* swx, ScintillaWX::TickReason reason) {
        m_swx = swx;
        m_reason = reason;
    }

    void Notify() override {
        m_swx->TickFor(m_reason);
    }

private:
    ScintillaWX* m_swx;
    ScintillaWX::TickReason m_reason;
};


#if wxUSE_DRAG_AND_DROP
bool wxSTCDropTarget::OnDropText(wxCoord x, wxCoord y, const wxString& data) {
    return m_swx->DoDropText(x, y, data);
}

wxDragResult  wxSTCDropTarget::OnEnter(wxCoord x, wxCoord y, wxDragResult def) {
    return m_swx->DoDragEnter(x, y, def);
}

wxDragResult  wxSTCDropTarget::OnDragOver(wxCoord x, wxCoord y, wxDragResult def) {
    return m_swx->DoDragOver(x, y, def);
}

void  wxSTCDropTarget::OnLeave() {
    m_swx->DoDragLeave();
}
#endif // wxUSE_DRAG_AND_DROP


class wxSTCCallTip : public wxSTCPopupWindow {
public:
    wxSTCCallTip(wxWindow* parent, CallTip* ct, ScintillaWX* swx) :
        wxSTCPopupWindow(parent), m_ct(ct), m_swx(swx)
    {
        Bind(wxEVT_LEFT_DOWN, &wxSTCCallTip::OnLeftDown, this);
        Bind(wxEVT_SIZE, &wxSTCCallTip::OnSize, this);
        Bind(wxEVT_PAINT, &wxSTCCallTip::OnPaint, this);

#ifdef __WXMSW__
        Bind(wxEVT_ERASE_BACKGROUND, &wxSTCCallTip::OnEraseBackground, this);
        SetBackgroundStyle(wxBG_STYLE_ERASE);
#else
        SetBackgroundStyle(wxBG_STYLE_PAINT);
#endif

        SetName("wxSTCCallTip");
    }

    void DrawBack(const wxSize& size)
    {
        m_back.CreateWithLogicalSize(size, GetDPIScaleFactor());
        wxMemoryDC mem(m_back);
        Surface* surfaceWindow = Surface::Allocate(m_swx->technology);
        surfaceWindow->Init(&mem, m_ct->wDraw.GetID());
        m_ct->PaintCT(surfaceWindow);
        surfaceWindow->Release();
        delete surfaceWindow;
    }

    virtual void Refresh(bool eraseBg=true, const wxRect *rect=nullptr) override
    {
        if ( rect == nullptr )
            DrawBack(GetSize());

        wxSTCPopupWindow::Refresh(eraseBg, rect);
    }

    void OnLeftDown(wxMouseEvent& event)
    {
        wxPoint pt = event.GetPosition();
        Point p(pt.x, pt.y);
        m_ct->MouseClick(p);
        m_swx->CallTipClick();
    }

    void OnSize(wxSizeEvent& event)
    {
        DrawBack(event.GetSize());
        event.Skip();
    }

#ifdef __WXMSW__

    void OnPaint(wxPaintEvent& WXUNUSED(evt))
    {
        wxRect upd = GetUpdateClientRect();
        wxMemoryDC mem(m_back);
        wxPaintDC dc(this);

        dc.Blit(upd.GetX(), upd.GetY(), upd.GetWidth(), upd.GetHeight(), &mem,
                upd.GetX(), upd.GetY());
    }

    void OnEraseBackground(wxEraseEvent& event)
    {
        event.GetDC()->DrawBitmap(m_back, 0, 0);
    }

#else

    void OnPaint(wxPaintEvent& WXUNUSED(evt))
    {
        wxAutoBufferedPaintDC dc(this);
        dc.DrawBitmap(m_back, 0, 0);
    }

#endif // __WXMSW__

private:
    CallTip*      m_ct;
    ScintillaWX*  m_swx;
    wxBitmap      m_back;
};


//----------------------------------------------------------------------

#if wxUSE_DATAOBJ
static wxTextFileType wxConvertEOLMode(int scintillaMode)
{
    wxTextFileType type;

    switch (scintillaMode) {
        case wxSTC_EOL_CRLF:
            type = wxTextFileType_Dos;
            break;

        case wxSTC_EOL_CR:
            type = wxTextFileType_Mac;
            break;

        case wxSTC_EOL_LF:
            type = wxTextFileType_Unix;
            break;

        default:
            type = wxTextBuffer::typeDefault;
            break;
    }
    return type;
}
#endif // wxUSE_DATAOBJ


//----------------------------------------------------------------------
// Constructor/Destructor


ScintillaWX::ScintillaWX(wxStyledTextCtrl* win) {
    capturedMouse = false;
    focusEvent = false;
    wMain = win;
    stc   = win;
    wheelVRotation = 0;
    wheelHRotation = 0;
    Initialise();
#ifdef wxHAS_TEXT_INPUT_CLIENT
    wxAssociateTextInputClient(stc, this);
#endif
#ifdef __WXMSW__
    sysCaretBitmap = 0;
    sysCaretWidth = 0;
    sysCaretHeight = 0;
#endif

#ifdef wxHAVE_STC_RECT_FORMAT
#if defined(__WXMSW__)
    m_clipRectTextFormat = wxDataFormat(wxT("MSDEVColumnSelect"));
#elif defined(__WXGTK__)
    m_clipRectTextFormat = wxDataFormat(wxT("SECONDARY"));
#else
    #error "Must define rectangular text selection clipboard format."
#endif
#endif // wxHAVE_STC_RECT_FORMAT

    //A timer is needed for each member of TickReason enum except tickPlatform
    timers[tickCaret] = new wxSTCTimer(this,tickCaret);
    timers[tickScroll] = new wxSTCTimer(this,tickScroll);
    timers[tickWiden] = new wxSTCTimer(this,tickWiden);
    timers[tickDwell] = new wxSTCTimer(this,tickDwell);

    m_surfaceData = nullptr;
}


ScintillaWX::~ScintillaWX() {
    m_destroying = true;

#ifdef wxHAS_TEXT_INPUT_CLIENT
    wxAssociateTextInputClient(stc, nullptr);
    // Still roll any composition back, as the document may be shared with
    // another control and outlive this one, but with m_destroying set the
    // modifications this makes won't be notified to the application.
    CancelComposition();
#endif

    for ( auto& entry : timers ) {
        delete entry.second;
    }
    timers.clear();

    if ( m_surfaceData != nullptr ) {
        delete m_surfaceData;
    }

    Finalise();
}

//----------------------------------------------------------------------
// base class virtuals


void ScintillaWX::Initialise() {
    //ScintillaBase::Initialise();
#if wxUSE_DRAG_AND_DROP
    dropTarget = new wxSTCDropTarget;
    dropTarget->SetScintilla(this);
    stc->SetDropTarget(dropTarget);
#endif // wxUSE_DRAG_AND_DROP

    // Set up default OS X key mappings. Remember that SCI_CTRL stands for
    // "Cmd" key here, as elsewhere in wx API, while SCI_ALT is the "Option"
    // key (and "Ctrl" key, if we ever need it, should be represented by
    // SCI_META).
#ifdef __WXMAC__
    kmap.AssignCmdKey(SCK_LEFT, SCI_CTRL, SCI_VCHOME);
    kmap.AssignCmdKey(SCK_RIGHT, SCI_CTRL, SCI_LINEEND);
    kmap.AssignCmdKey(SCK_LEFT, SCI_ALT, SCI_WORDLEFT);
    kmap.AssignCmdKey(SCK_RIGHT, SCI_ALT, SCI_WORDRIGHT);
    kmap.AssignCmdKey(SCK_LEFT, SCI_ALT | SCI_SHIFT, SCI_WORDLEFTEXTEND);
    kmap.AssignCmdKey(SCK_RIGHT, SCI_ALT | SCI_SHIFT, SCI_WORDRIGHTEXTEND);
    kmap.AssignCmdKey(SCK_LEFT, SCI_CTRL | SCI_SHIFT, SCI_VCHOMEEXTEND);
    kmap.AssignCmdKey(SCK_RIGHT, SCI_CTRL | SCI_SHIFT, SCI_LINEENDEXTEND);
    kmap.AssignCmdKey(SCK_UP, SCI_CTRL | SCI_SHIFT, SCI_DOCUMENTSTARTEXTEND);
    kmap.AssignCmdKey(SCK_DOWN, SCI_CTRL | SCI_SHIFT, SCI_DOCUMENTENDEXTEND);
    kmap.AssignCmdKey(SCK_UP, SCI_CTRL, SCI_DOCUMENTSTART);
    kmap.AssignCmdKey(SCK_DOWN, SCI_CTRL, SCI_DOCUMENTEND);
#endif // __WXMAC__
}


void ScintillaWX::Finalise() {
    ScintillaBase::Finalise();
    SetIdle(false);
    DestroySystemCaret();
}


void ScintillaWX::StartDrag() {
#if wxUSE_DRAG_AND_DROP
    wxString dragText = wxString::FromUTF8(drag.Data(), drag.Length());

    // Send an event to allow the drag text to be changed
    wxStyledTextEvent evt(wxEVT_STC_START_DRAG, stc->GetId());
    evt.SetEventObject(stc);
    evt.SetString(dragText);
    evt.SetDragFlags(wxDrag_DefaultMove);
    evt.SetPosition(wxMin(stc->GetSelectionStart(),
                          stc->GetSelectionEnd()));
    stc->GetEventHandler()->ProcessEvent(evt);
    dragText = evt.GetString();

    if ( !dragText.empty() ) {
        wxDropSource        source(stc);
        wxTextDataObject    data(dragText);
        wxDragResult        result;

        source.SetData(data);
        dropWentOutside = true;
        inDragDrop = ddDragging;
        result = source.DoDragDrop(evt.GetDragFlags());
        if (result == wxDragMove && dropWentOutside)
            ClearSelection();
        inDragDrop = ddNone;
        SetDragPosition(SelectionPosition(Sci::invalidPosition));
    }
#endif // wxUSE_DRAG_AND_DROP
}


bool ScintillaWX::SetIdle(bool on) {
    if (idler.state != on) {
        // connect or disconnect the EVT_IDLE handler
        if (on)
            stc->Bind(wxEVT_IDLE, &wxStyledTextCtrl::OnIdle, stc);
        else
            stc->Unbind(wxEVT_IDLE, &wxStyledTextCtrl::OnIdle, stc);
        idler.state = on;
    }
    return idler.state;
}


void ScintillaWX::SetMouseCapture(bool on) {
    if (mouseDownCaptures) {
        if (on && !capturedMouse)
            stc->CaptureMouse();
        else if (!on && capturedMouse && stc->HasCapture())
            stc->ReleaseMouse();
        capturedMouse = on;
    }
}


bool ScintillaWX::HaveMouseCapture() {
    return capturedMouse;
}


void ScintillaWX::ScrollText(Sci::Line linesToMove) {
    if (stc->m_isCustomDrawn) {
        // We can't scroll the window as this would scroll custom-drawn content
        // too corrupting the display, so we have to always do a full redraw in
        // this case. It doesn't make any visible difference due to the use of
        // double buffering anyhow.
        Redraw();
        return;
    }

    int dy = vs.lineHeight * (linesToMove);
    stc->ScrollWindow(0, dy);
}

void ScintillaWX::SetVerticalScrollPos() {
    if (stc->m_vScrollBar == nullptr) {  // Use built-in scrollbar
        stc->SetScrollPos(wxVERTICAL, topLine);
    }
    else { // otherwise use the one that's been given to us
        stc->m_vScrollBar->SetThumbPosition(topLine);
    }
}

void ScintillaWX::SetHorizontalScrollPos() {
    if (stc->m_hScrollBar == nullptr) {  // Use built-in scrollbar
        stc->SetScrollPos(wxHORIZONTAL, xOffset);
    }
    else { // otherwise use the one that's been given to us
        stc->m_hScrollBar->SetThumbPosition(xOffset);
    }
}


const int H_SCROLL_STEP = 20;

bool ScintillaWX::ModifyScrollBars(Sci::Line nMax, Sci::Line nPage) {
    bool modified = false;

    int vertEnd = nMax+1;
    if (!verticalScrollBarVisible)
        nPage = vertEnd + 1;

    // Check the vertical scrollbar
    if (stc->m_vScrollBar == nullptr) {  // Use built-in scrollbar
        int  sbMax    = stc->GetScrollRange(wxVERTICAL);
        int  sbThumb  = stc->GetScrollThumb(wxVERTICAL);
        int  sbPos    = stc->GetScrollPos(wxVERTICAL);
        if (sbMax != vertEnd || sbThumb != nPage) {
            stc->SetScrollbar(wxVERTICAL, sbPos, nPage, vertEnd);
            modified = true;
        }
    }
    else { // otherwise use the one that's been given to us
        int  sbMax    = stc->m_vScrollBar->GetRange();
        int  sbPage   = stc->m_vScrollBar->GetPageSize();
        int  sbPos    = stc->m_vScrollBar->GetThumbPosition();
        if (sbMax != vertEnd || sbPage != nPage) {
            stc->m_vScrollBar->SetScrollbar(sbPos, nPage, vertEnd, nPage);
            modified = true;
        }
    }


    // Check the horizontal scrollbar
    PRectangle rcText = GetTextRectangle();
    int horizEnd = scrollWidth;
    if (horizEnd < 0)
        horizEnd = 0;
    int pageWidth = static_cast<int>(rcText.Width());
    if (!horizontalScrollBarVisible || Wrapping())
        pageWidth = horizEnd + 1;

    if (stc->m_hScrollBar == nullptr) {  // Use built-in scrollbar
        int sbMax    = stc->GetScrollRange(wxHORIZONTAL);
        int sbThumb  = stc->GetScrollThumb(wxHORIZONTAL);
        int sbPos    = stc->GetScrollPos(wxHORIZONTAL);
        if ((sbMax != horizEnd) || (sbThumb != pageWidth)) {
            stc->SetScrollbar(wxHORIZONTAL, sbPos, pageWidth, horizEnd);
            modified = true;
            if (scrollWidth < pageWidth) {
                HorizontalScrollTo(0);
            }
        }
    }
    else { // otherwise use the one that's been given to us
        int sbMax    = stc->m_hScrollBar->GetRange();
        int sbThumb  = stc->m_hScrollBar->GetPageSize();
        int sbPos    = stc->m_hScrollBar->GetThumbPosition();
        if ((sbMax != horizEnd) || (sbThumb != pageWidth)) {
            stc->m_hScrollBar->SetScrollbar(sbPos, pageWidth, horizEnd, pageWidth);
            modified = true;
            if (scrollWidth < pageWidth) {
                HorizontalScrollTo(0);
            }
        }
    }

    return modified;
}


void ScintillaWX::NotifyChange() {
    // Don't send events from a control which is being destroyed.
    if (m_destroying)
        return;

    stc->NotifyChange();
}


void ScintillaWX::NotifyParent(SCNotification scn) {
    if (m_destroying)
        return;

#ifdef wxHAS_TEXT_INPUT_CLIENT
    // Each composition update rolls back the previous pre-edit text and
    // inserts the new one, which Scintilla reports as starting a new action
    // every time. From the application point of view the whole composition,
    // including the insertion of its result, is a single user action, so
    // only report the start of the first one.
    if ( scn.nmhdr.code == SCN_MODIFIED &&
         (m_compositionActive || m_committingComposition) )
    {
        if ( m_compositionActionStarted )
            scn.modificationType &= ~SC_STARTACTION;
        else if ( scn.modificationType & SC_STARTACTION )
            m_compositionActionStarted = true;
    }

    // Scintilla notifies about each character of the text being composed
    // too, and does it again whenever it's updated. Applications can't
    // distinguish these notifications from the normal ones, as the character
    // source isn't available in wxStyledTextEvent, so don't send them: the
    // result of the composition is notified about once it's confirmed.
    if ( scn.nmhdr.code == SCN_CHARADDED &&
         scn.characterSource == SC_CHARACTERSOURCE_TENTATIVE_INPUT )
    {
        return;
    }
#endif // wxHAS_TEXT_INPUT_CLIENT

    stc->NotifyParent(&scn);
}


// This method is overloaded from ScintillaBase in order to prevent the
// AutoComplete window from being destroyed when it gets the focus.  There is
// a side effect that the AutoComp will also not be destroyed when switching
// to another window, but I think that is okay.
void ScintillaWX::CancelModes() {
    if (! focusEvent) {
        AutoCompleteCancel();
        ct.CallTipCancel();
    }
    Editor::CancelModes();
}



void ScintillaWX::Copy() {
    if (!sel.Empty()) {
        SelectionText st;
        CopySelectionRange(&st);
        CopyToClipboard(st);
    }
}


void ScintillaWX::Paste() {
    pdoc->BeginUndoAction();
    ClearSelection(multiPasteMode == SC_MULTIPASTE_EACH);

#if wxUSE_CLIPBOARD
    wxTextDataObject data;
    bool gotData = false;
    bool isRectangularClipboard = false;

    wxTheClipboard->UsePrimarySelection(false);
    if (wxTheClipboard->Open()) {
#ifdef wxHAVE_STC_RECT_FORMAT
        isRectangularClipboard = wxTheClipboard->IsSupported(m_clipRectTextFormat);
#endif
        gotData = wxTheClipboard->GetData(data);
        wxTheClipboard->Close();
    }
    if (gotData) {
        wxString   text = wxTextBuffer::Translate(data.GetText(),
                                                  wxConvertEOLMode(pdoc->eolMode));

        // Send an event to allow the pasted text to be changed
        wxStyledTextEvent evt(wxEVT_STC_CLIPBOARD_PASTE, stc->GetId());
        evt.SetEventObject(stc);
        evt.SetPosition(sel.MainCaret());
        evt.SetString(text);
        stc->GetEventHandler()->ProcessEvent(evt);

        const wxCharBuffer buf = evt.GetString().utf8_str();

        // free up the old character buffer in case the text is real big
        text.clear();
        data.SetText(text);

        const size_t len = buf.length();
        SelectionPosition selStart = sel.IsRectangular() ?
            sel.Rectangular().Start() :
            sel.Range(sel.Main()).Start();

        // call the appropriate scintilla paste method if the
        // depending on whether the text was copied FROM a rectangular selection
        // or not.
        if (isRectangularClipboard)
        {
            PasteRectangular(selStart, buf, len);
        }
        else
        {
            InsertPaste(buf, len);
        }
    }
#endif // wxUSE_CLIPBOARD

    pdoc->EndUndoAction();
    NotifyChange();
    Redraw();
}


void ScintillaWX::CopyToClipboard(const SelectionText& st) {
#if wxUSE_CLIPBOARD
    if ( !st.LengthWithTerminator() )
        return;

    // Send an event to allow the copied text to be changed
    wxStyledTextEvent evt(wxEVT_STC_CLIPBOARD_COPY, stc->GetId());
    evt.SetEventObject(stc);
    evt.SetString(wxTextBuffer::Translate(wxString::FromUTF8(st.Data(), st.Length())));
    stc->GetEventHandler()->ProcessEvent(evt);

    wxTheClipboard->UsePrimarySelection(false);
    if (wxTheClipboard->Open()) {
        wxString text = evt.GetString();

#ifdef wxHAVE_STC_RECT_FORMAT
        if (st.rectangular)
        {
            // when copying the text to the clipboard, add extra meta-data that
            // tells the Paste() method that the user copied a rectangular
            // block of text, as opposed to a stream of text.
            wxDataObjectComposite* composite = new wxDataObjectComposite();
            composite->Add(new wxTextDataObject(text), true);
            composite->Add(new wxCustomDataObject(m_clipRectTextFormat));
            wxTheClipboard->SetData(composite);
        }
        else
#endif // wxHAVE_STC_RECT_FORMAT
            wxTheClipboard->SetData(new wxTextDataObject(text));
        wxTheClipboard->Close();
    }
#else
    wxUnusedVar(st);
#endif // wxUSE_CLIPBOARD
}


bool ScintillaWX::CanPaste() {
#if wxUSE_CLIPBOARD
    bool canPaste = false;
    bool didOpen;

    if (Editor::CanPaste()) {
        wxTheClipboard->UsePrimarySelection(false);
        didOpen = !wxTheClipboard->IsOpened();
        if ( didOpen )
            wxTheClipboard->Open();

        if (wxTheClipboard->IsOpened()) {
            canPaste = wxTheClipboard->IsSupported(wxDF_UNICODETEXT);
            if (didOpen)
                wxTheClipboard->Close();
        }
    }
    return canPaste;
#else
    return false;
#endif // wxUSE_CLIPBOARD
}

void ScintillaWX::CreateCallTipWindow(PRectangle) {
    if (! ct.wCallTip.Created() ) {
        ct.wCallTip = new wxSTCCallTip(stc, &ct, this);
        ct.wDraw = ct.wCallTip.GetID();
    }
}


void ScintillaWX::AddToPopUp(const char *label, int cmd, bool enabled) {
    if (!label[0])
        ((wxMenu*)popup.GetID())->AppendSeparator();
    else
        ((wxMenu*)popup.GetID())->Append(cmd, wxGetTranslation(wxString::FromUTF8(label)));

    if (!enabled)
        ((wxMenu*)popup.GetID())->Enable(cmd, enabled);
}


// This is called by the Editor base class whenever something is selected.
// For wxGTK we can put this text in the primary selection and then other apps
// can paste with the middle button.
void ScintillaWX::ClaimSelection() {
#ifdef __WXGTK__
#if wxUSE_CLIPBOARD
    // Put the selected text in the PRIMARY selection
    if (!sel.Empty()) {
        SelectionText st;
        CopySelectionRange(&st);
        wxTheClipboard->UsePrimarySelection(true);
        if (wxTheClipboard->Open()) {
            wxString text = wxString::FromUTF8(st.Data(), st.Length());
            wxTheClipboard->SetData(new wxTextDataObject(text));
            wxTheClipboard->Close();
        }
        wxTheClipboard->UsePrimarySelection(false);
    }
#endif // wxUSE_CLIPBOARD
#endif
}


void ScintillaWX::UpdateSystemCaret() {
#ifdef __WXMSW__
    if (hasFocus) {
        if (HasCaretSizeChanged()) {
            DestroySystemCaret();
            CreateSystemCaret();
        }
        Point pos = PointMainCaret();
        ::SetCaretPos(wxRound(pos.x), wxRound(pos.y));
    }
#endif
#ifdef __WXGTK__
    // Let the input method know where its windows should appear, so that
    // their position is correct from the very start of a composition.
    // During one, the pre-edit update callback positions them itself,
    // using the caret position it computes after applying the update.
    if ( hasFocus && IsTextInputEnabled() && !HasActiveComposition() )
        stc->UpdateInputMethodCursorRect(GetIMEContextRect());
#endif
}


bool ScintillaWX::HasCaretSizeChanged() {
#ifdef __WXMSW__
    if ( (vs.caretWidth && (sysCaretWidth != vs.caretWidth))
        || (vs.lineHeight && (sysCaretHeight != vs.lineHeight)) ) {
        return true;
    }
#endif
    return false;
}

bool ScintillaWX::CreateSystemCaret() {
#ifdef __WXMSW__
    sysCaretWidth = vs.caretWidth;
    if (0 == sysCaretWidth) {
        sysCaretWidth = 1;
    }
    sysCaretHeight = vs.lineHeight;
    int bitmapSize = (((sysCaretWidth + 15) & ~15) >> 3) * sysCaretHeight;
    char *bits = new char[bitmapSize];
    memset(bits, 0, bitmapSize);
    sysCaretBitmap = ::CreateBitmap(sysCaretWidth, sysCaretHeight, 1,
                                    1, reinterpret_cast<BYTE *>(bits));
    delete [] bits;
    BOOL retval = ::CreateCaret(GetHwndOf(stc), sysCaretBitmap,
                                sysCaretWidth, sysCaretHeight);
    ::ShowCaret(GetHwndOf(stc));
    return retval != 0;
#else
    return false;
#endif
}

bool ScintillaWX::DestroySystemCaret() {
#ifdef __WXMSW__
    if (sysCaretBitmap)
    {
        ::HideCaret(GetHwndOf(stc));
        BOOL retval = ::DestroyCaret();
        if (sysCaretBitmap) {
            ::DeleteObject(sysCaretBitmap);
            sysCaretBitmap = 0;
        }
        return retval != 0;
    }
    else
        return false;
#else
    return false;
#endif
}

bool ScintillaWX::FineTickerRunning(TickReason reason) {
    bool running = false;
    TimersHash::iterator i = timers.find(reason);
    wxASSERT_MSG( i != timers.end(), "At least one TickReason is missing a timer.");
    if ( i != timers.end() ) {
        running = i->second->IsRunning();
    }
    return running;
}

void ScintillaWX::FineTickerStart(TickReason reason, int millis,
                                  int WXUNUSED(tolerance)) {
    TimersHash::iterator i = timers.find(reason);
    wxASSERT_MSG( i != timers.end(), "At least one TickReason is missing a timer." );
    if ( i != timers.end() ) {
        i->second->Start(millis);
    }
}

void ScintillaWX::FineTickerCancel(TickReason reason) {
    TimersHash::iterator i = timers.find(reason);
    wxASSERT_MSG( i != timers.end(), "At least one TickReason is missing a timer." );
    if ( i != timers.end() ) {
        i->second->Stop();
    }
}

//----------------------------------------------------------------------

#ifdef __WXMSW__

namespace {

// Translate message IDs from WM_* and EM_* to SCI_* to partly emulate the
// Windows edit control, as native Scintilla does.
//
// This is copied from SciMessageFromEM() in ScintillaWin.cxx, which is not
// used by wxSTC, except for:
//  - WM_SETTEXT, which wxWindow::SetLabel() uses to set the window title and
//    whose text is UTF-16 and not the UTF-8 expected by SCI_SETTEXT.
//  - EM_FORMATRANGE, as SCI_FORMATRANGE takes a wxDC and not a HDC in wxSTC.
unsigned int SciMessageFromEM(unsigned int iMessage) noexcept {
    switch (iMessage) {
    case EM_CANPASTE: return SCI_CANPASTE;
    case EM_CANUNDO: return SCI_CANUNDO;
    case EM_EMPTYUNDOBUFFER: return SCI_EMPTYUNDOBUFFER;
    case EM_FINDTEXTEX: return SCI_FINDTEXT;
    case EM_GETFIRSTVISIBLELINE: return SCI_GETFIRSTVISIBLELINE;
    case EM_GETLINECOUNT: return SCI_GETLINECOUNT;
    case EM_GETSELTEXT: return SCI_GETSELTEXT;
    case EM_GETTEXTRANGE: return SCI_GETTEXTRANGE;
    case EM_HIDESELECTION: return SCI_HIDESELECTION;
    case EM_LINEINDEX: return SCI_POSITIONFROMLINE;
    case EM_LINESCROLL: return SCI_LINESCROLL;
    case EM_REPLACESEL: return SCI_REPLACESEL;
    case EM_SCROLLCARET: return SCI_SCROLLCARET;
    case EM_SETREADONLY: return SCI_SETREADONLY;
    case WM_CLEAR: return SCI_CLEAR;
    case WM_COPY: return SCI_COPY;
    case WM_CUT: return SCI_CUT;
    case WM_PASTE: return SCI_PASTE;
    case WM_UNDO: return SCI_UNDO;
    }
    return iMessage;
}

}

#endif // __WXMSW__

sptr_t ScintillaWX::DefWndProc(unsigned int iMessage, uptr_t wParam, sptr_t lParam) {
#ifdef __WXMSW__
    return stc->wxControl::MSWWindowProc(iMessage, wParam, lParam);
#else
    wxUnusedVar(iMessage);
    wxUnusedVar(wParam);
    wxUnusedVar(lParam);
    return 0;
#endif
}

sptr_t ScintillaWX::WndProc(unsigned int iMessage, uptr_t wParam, sptr_t lParam) {
#ifdef __WXMSW__
    iMessage = SciMessageFromEM(iMessage);
#endif

    switch (iMessage) {
#if defined(__WXMSW__) && wxUSE_GRAPHICS_DIRECT2D
        case SCI_SETTECHNOLOGY:
            if ((wParam == SC_TECHNOLOGY_DEFAULT) || (wParam == SC_TECHNOLOGY_DIRECTWRITE)) {
                if (technology != static_cast<int>(wParam)) {
                    SurfaceDataD2D* newSurfaceData(nullptr);

                    if (static_cast<int>(wParam) > SC_TECHNOLOGY_DEFAULT) {
                        newSurfaceData =  new SurfaceDataD2D(this);

                        if (!newSurfaceData->Initialised()) {
                            // Failed to load Direct2D or DirectWrite so no effect
                            delete newSurfaceData;
                            return 0;
                        }
                    }
                    else {
                        // Only the DirectWrite surface implements Layout()
                        bidirectional = EditModel::Bidirectional::bidiDisabled;
                    }

                    technology = static_cast<int>(wParam);
                    if ( m_surfaceData ) {
                        delete m_surfaceData;
                    }
                    m_surfaceData = newSurfaceData;

                    // Invalidate all cached information including layout.
                    DropGraphics(true);
                    InvalidateStyleRedraw();
                }
            }
            return 0;

        case SCI_SETBIDIRECTIONAL:
            if (technology == SC_TECHNOLOGY_DEFAULT) {
                bidirectional = EditModel::Bidirectional::bidiDisabled;
            }
            // The right-to-left base direction is not implemented, so refuse
            // it instead of reporting it as set.
            else if (wParam <= SC_BIDIRECTIONAL_L2R) {
                bidirectional = static_cast<EditModel::Bidirectional>(wParam);
            }
            // Invalidate all cached information including layout.
            DropGraphics(true);
            InvalidateStyleRedraw();
            return 0;
#endif

        case SCI_GETDIRECTFUNCTION:
            return reinterpret_cast<sptr_t>(DirectFunction);

        case SCI_GETDIRECTPOINTER:
            return reinterpret_cast<sptr_t>(this);

#ifdef wxHAS_TEXT_INPUT_CLIENT
        case SCI_SETTEXT:
        case SCI_CLEARALL:
            // Unlike after the local modifications below, nothing remains
            // for the pending composition to apply to after replacing the
            // entire contents, so also make the input method drop it instead
            // of letting it reappear in the new contents.
            CancelComposition();
            if ( hasFocus )
                wxResetTextInput(stc);
            break;

        case SCI_ADDTEXT:
        case SCI_ADDSTYLEDTEXT:
        case SCI_INSERTTEXT:
        case SCI_APPENDTEXT:
        case SCI_DELETERANGE:
        case SCI_REPLACESEL:
        case SCI_REPLACETARGET:
        case SCI_REPLACETARGETRE:
        case SCI_UNDO:
        case SCI_REDO:
            // Undo history is linear, so rolling the pre-edit text back
            // after any other modification would undo that modification
            // together with it. End composition before the modification
            // instead, while the tentative actions are still the last ones.
            CancelComposition();
            break;

        case SCI_EMPTYUNDOBUFFER:
            // Doesn't modify the contents, but drops the tentative actions
            // needed to roll the pre-edit text back, so roll back while
            // they still exist.
            CancelComposition();
            break;

        case SCI_SETDOCPOINTER:
        case SCI_SETUNDOCOLLECTION:
        {
            // Tentative input belongs to the current document and its
            // recorded undo actions, so roll back while both are still
            // attached. Turning undo collection on invalidates nothing and
            // needs no rollback.
            if ( iMessage != SCI_SETUNDOCOLLECTION || !wParam )
                CancelComposition();

            // As with SCI_SETTEXT above, the new document has nothing to do
            // with the pending composition.
            if ( iMessage == SCI_SETDOCPOINTER && hasFocus )
                wxResetTextInput(stc);

            const sptr_t result =
                ScintillaBase::WndProc(iMessage, wParam, lParam);

            // Both messages can change IsTextInputEnabled(), so apply the
            // new mode to the native IM context.
            wxUpdateTextInputClient(stc);

            return result;
        }
#endif

#ifdef __WXMSW__
        // ScintillaWin
        case WM_IME_STARTCOMPOSITION:
            // Always use windowed IME in ScintillaWX for now. Inline IME not implemented yet
            ImeStartComposition();
            break;

        case WM_IME_ENDCOMPOSITION:
            ImeEndComposition();
            break;

        case WM_IME_KEYDOWN:
        case WM_IME_REQUEST:
        case WM_IME_COMPOSITION:
        case WM_IME_SETCONTEXT:
            // These events are forwarded here for future inline IME implementation
            break;

        // Answer the standard edit control messages as native Scintilla
        // does, as screen readers use them to read the window with the
        // "Scintilla" class.
        case WM_GETTEXTLENGTH:
            return GetTextLength();

        case WM_GETTEXT:
            return GetText(wParam, lParam);

        case EM_LINEFROMCHAR:
        case EM_EXLINEFROMCHAR:
        case EM_GETSEL:
        case EM_EXGETSEL:
        case EM_SETSEL:
        case EM_EXSETSEL:
            return EditMessage(iMessage, wParam, lParam);
#endif

        case SCI_SETLEXER:
        {
            int lexLanguage = static_cast<int>(wParam);
            const char* name = LexerNameFromID(lexLanguage);
            ILexer5* pLexer = name ? CreateLexer(name) : nullptr;
            stc->SetILexer(pLexer);
            return 0;
        }

        case SCI_SETLEXERLANGUAGE:
        {
            const char* name = ConstCharPtrFromSPtr(lParam);
            ILexer5* pLexer = name ? CreateLexer(name) : nullptr;
            stc->SetILexer(pLexer);
            return 0;
        }

        case SCI_LOADLEXERLIBRARY:
        {
            Lexilla::Load(ConstCharPtrFromSPtr(lParam));
            return 0;
        }

        default:
            break;
    }

    return ScintillaBase::WndProc(iMessage, wParam, lParam);
}



//----------------------------------------------------------------------
// Event delegates

void ScintillaWX::DoPaint(wxDC* dc, wxRect rect) {

    paintState = painting;
    AutoSurface surfaceWindow(dc, this);
    if (surfaceWindow) {
        rcPaint = PRectangleFromwxRect(rect);
        PRectangle rcClient = GetClientRectangle();
        paintingAllText = rcPaint.Contains(rcClient);

        ClipChildren(*dc, rcPaint);
        Paint(surfaceWindow, rcPaint);
        surfaceWindow->Release();
    }

    if (paintState == paintAbandoned) {
        // Painting area was insufficient to cover new styling or brace
        // highlight positions.  So trigger a new paint event that will
        // repaint the whole window.
        stc->Refresh(false);

        // We also need to finish the current paint to make sure that
        // everything is on the screen that needs to be there between now and
        // when the next paint event arrives.
        FullPaintDC(dc);
    }
    paintState = notPainting;
}


// Force the whole window to be repainted
void ScintillaWX::FullPaint() {
    stc->Refresh(false);
    stc->Update();
}


void ScintillaWX::FullPaintDC(wxDC* dc) {
    paintState = painting;
    rcPaint = GetClientRectangle();
    paintingAllText = true;
    AutoSurface surfaceWindow(dc, this);
    if (surfaceWindow) {
        Paint(surfaceWindow, rcPaint);
        surfaceWindow->Release();
    }
    paintState = notPainting;
}



void ScintillaWX::DoHScroll(int type, int pos) {
    int xPos = xOffset;
    PRectangle rcText = GetTextRectangle();
    int pageWidth = wxRound(rcText.Width() * 2 / 3);
    if (type == wxEVT_SCROLLWIN_LINEUP || type == wxEVT_SCROLL_LINEUP)
        xPos -= H_SCROLL_STEP;
    else if (type == wxEVT_SCROLLWIN_LINEDOWN || type == wxEVT_SCROLL_LINEDOWN)
        xPos += H_SCROLL_STEP;
    else if (type == wxEVT_SCROLLWIN_PAGEUP || type == wxEVT_SCROLL_PAGEUP)
        xPos -= pageWidth;
    else if (type == wxEVT_SCROLLWIN_PAGEDOWN || type == wxEVT_SCROLL_PAGEDOWN) {
        xPos += pageWidth;
        if (xPos > scrollWidth - rcText.Width()) {
            xPos = wxRound(scrollWidth - rcText.Width());
        }
    }
    else if (type == wxEVT_SCROLLWIN_TOP || type == wxEVT_SCROLL_TOP)
        xPos = 0;
    else if (type == wxEVT_SCROLLWIN_BOTTOM || type == wxEVT_SCROLL_BOTTOM)
        xPos = scrollWidth;
    else if (type == wxEVT_SCROLLWIN_THUMBTRACK || type == wxEVT_SCROLL_THUMBTRACK)
        xPos = pos;

    HorizontalScrollTo(xPos);
}

void ScintillaWX::DoVScroll(int type, int pos) {
    int topLineNew = topLine;
    if (type == wxEVT_SCROLLWIN_LINEUP || type == wxEVT_SCROLL_LINEUP)
        topLineNew -= 1;
    else if (type == wxEVT_SCROLLWIN_LINEDOWN || type == wxEVT_SCROLL_LINEDOWN)
        topLineNew += 1;
    else if (type ==  wxEVT_SCROLLWIN_PAGEUP || type == wxEVT_SCROLL_PAGEUP)
        topLineNew -= LinesToScroll();
    else if (type ==  wxEVT_SCROLLWIN_PAGEDOWN || type == wxEVT_SCROLL_PAGEDOWN)
        topLineNew += LinesToScroll();
    else if (type ==  wxEVT_SCROLLWIN_TOP || type == wxEVT_SCROLL_TOP)
        topLineNew = 0;
    else if (type ==  wxEVT_SCROLLWIN_BOTTOM || type == wxEVT_SCROLL_BOTTOM)
        topLineNew = MaxScrollPos();
    else if (type ==   wxEVT_SCROLLWIN_THUMBTRACK || type == wxEVT_SCROLL_THUMBTRACK)
        topLineNew = pos;

    ScrollTo(topLineNew);
}

void ScintillaWX::DoMouseWheel(wxMouseWheelAxis axis, int rotation, int delta,
                               int linesPerAction, int columnsPerAction,
                               bool ctrlDown, bool isPageScroll) {
    int topLineNew = topLine;
    int lines;
    int xPos = xOffset;
    int pixels;

    if (axis == wxMOUSE_WHEEL_HORIZONTAL) {
        wheelHRotation += wxRound(rotation * (columnsPerAction * vs.spaceWidth));
        pixels = wheelHRotation / delta;
        wheelHRotation -= pixels * delta;
        if (pixels != 0) {
            xPos += pixels;
            PRectangle rcText = GetTextRectangle();
            if (xPos > scrollWidth - rcText.Width()) {
                xPos = wxRound(scrollWidth - rcText.Width());
            }
            HorizontalScrollTo(xPos);
        }
    }
    else if (ctrlDown) {  // Zoom the fonts if Ctrl key down
        if (rotation > 0) {
            KeyCommand(SCI_ZOOMIN);
        }
        else {
            KeyCommand(SCI_ZOOMOUT);
        }
    }
    else { // otherwise just scroll the window
        if ( !delta )
            delta = 120;
        wheelVRotation += rotation;
        lines = wheelVRotation / delta;
        wheelVRotation -= lines * delta;
        if (lines != 0) {
            if (isPageScroll)
                lines = lines * LinesOnScreen();  // lines is either +1 or -1
            else
                lines *= linesPerAction;
            topLineNew -= lines;
            ScrollTo(topLineNew);
        }
    }
}


void ScintillaWX::DoSize(int WXUNUSED(width), int WXUNUSED(height)) {
    ChangeSize();
}

void ScintillaWX::DoLoseFocus(){
    focusEvent = true;
    SetFocusState(false);
    focusEvent = false;
    DestroySystemCaret();
}

void ScintillaWX::DoGainFocus(){
    focusEvent = true;
    SetFocusState(true);
    focusEvent = false;
    DestroySystemCaret();
    CreateSystemCaret();
}

void ScintillaWX::DoInvalidateStyleData() {
    InvalidateStyleData();
}

void ScintillaWX::DoLeftButtonDown(Point pt, unsigned int curTime, bool shift, bool ctrl, bool alt, bool meta) {
    ButtonDownWithModifiers(pt, curTime, ModifierFlags(shift, ctrl, alt, meta));
}

void ScintillaWX::DoRightButtonDown(Point pt, unsigned int curTime, bool shift, bool ctrl, bool alt, bool meta) {
    if (!PointInSelection(pt)) {
        CancelModes();
        SetEmptySelection(PositionFromLocation(pt));
    }

    RightButtonDownWithModifiers(pt, curTime, ModifierFlags(shift, ctrl, alt, meta));
}

void ScintillaWX::DoLeftButtonUp(Point pt, unsigned int curTime, bool shift, bool ctrl, bool alt, bool meta) {
    ButtonUpWithModifiers(pt, curTime, ModifierFlags(shift, ctrl, alt, meta));
}

void ScintillaWX::DoLeftButtonMove(Point pt, unsigned int curTime, bool shift, bool ctrl, bool alt, bool meta) {
    ButtonMoveWithModifiers(pt, curTime, ModifierFlags(shift, ctrl, alt, meta));
}

#ifdef __WXGTK__
void ScintillaWX::DoMiddleButtonUp(Point pt) {
    // Set the current position to the mouse click point and
    // then paste in the PRIMARY selection, if any.  wxGTK only.
    int newPos = PositionFromLocation(pt);
    MovePositionTo(newPos, Selection::noSel, true);

#if wxUSE_CLIPBOARD
    pdoc->BeginUndoAction();
    wxTextDataObject data;
    bool gotData = false;
    wxTheClipboard->UsePrimarySelection(true);
    if (wxTheClipboard->Open()) {
        gotData = wxTheClipboard->GetData(data);
        wxTheClipboard->Close();
    }
    wxTheClipboard->UsePrimarySelection(false);
    if (gotData) {
        wxString   text = wxTextBuffer::Translate(data.GetText(),
                                                  wxConvertEOLMode(pdoc->eolMode));
        const wxScopedCharBuffer buf = text.utf8_str();
        const size_t len = buf.length();
        int caretMain = sel.MainCaret();
        pdoc->InsertString(caretMain, buf, len);
        SetEmptySelection(caretMain + len);
    }
    pdoc->EndUndoAction();
    NotifyChange();
    Redraw();
#endif // wxUSE_CLIPBOARD

    ShowCaretAtCurrentPosition();
    EnsureCaretVisible();
}
#else
void ScintillaWX::DoMiddleButtonUp(Point WXUNUSED(pt)) {
}
#endif


void ScintillaWX::DoAddChar(wxUniChar key) {
    const wxCharBuffer buf = wxString(key).utf8_str();
    InsertCharacter(buf, buf.length(), CharacterSource::directInput);
}

#ifdef wxHAS_TEXT_INPUT_CLIENT

Sci::Position ScintillaWX::PositionFromUTF16(long position) const
{
    if ( position < 0 )
        return Sci::invalidPosition;

    return RelativePositionUTF16Clamped(0, position);
}

long ScintillaWX::PositionToUTF16(Sci::Position position) const
{
    position = std::max<Sci::Position>(0,
                std::min<Sci::Position>(position, pdoc->Length()));
    return static_cast<long>(pdoc->CountUTF16(0, position));
}

// Unlike Document::GetRelativePositionUTF16(), never fails: an offset falling
// inside a surrogate pair is extended to the end of that character and
// walking off the document end stops there. Native text input APIs may
// propose ranges with either problem and expect them to be adjusted to the
// nearest valid ones rather than rejected.
//
// If unitsShort is non-null, it's set to the number of UTF-16 code units by
// which the walk fell short of lengthUTF16 because the document ended.
Sci::Position
ScintillaWX::RelativePositionUTF16Clamped(Sci::Position position,
                                          long lengthUTF16,
                                          long* unitsShort) const
{
    long remaining = lengthUTF16;
    while ( remaining > 0 )
    {
        const Sci::Position next = pdoc->NextPosition(position, 1);
        if ( next == position )
            break;

        // Character of 4 UTF-8 bytes = 2 UTF-16 code units.
        remaining -= next - position > 3 ? 2 : 1;
        position = next;
    }

    if ( unitsShort )
        *unitsShort = std::max<long>(0, remaining);

    return position;
}

Sci::Position ScintillaWX::InsertCompositionText(const wxString& text,
                                                 CharacterSource source)
{
    const wxScopedCharBuffer utf8 = text.utf8_str();
    const char* const bytes = utf8.data();
    const size_t length = utf8.length();
    const Sci::Position start = CurrentPosition();

    for ( size_t offset = 0; offset < length; )
    {
        const unsigned char lead = static_cast<unsigned char>(bytes[offset]);
        size_t charLength = UTF8BytesOfLead[lead];
        if ( charLength == 0 || offset + charLength > length )
            charLength = 1;

        InsertCharacter(bytes + offset, static_cast<unsigned int>(charLength),
                        source);
        offset += charLength;
    }

    return CurrentPosition() - start;
}

void ScintillaWX::SendCompositionResult(const wxString& text)
{
    // Insert the result in the same way as text typed without composition,
    // via wxEVT_CHAR events, so that the application can filter it as usual.
    // Whether the key pressed before was consumed or not is irrelevant for
    // this text, so don't let OnChar() drop it because of that.
    stc->SetLastKeydownProcessed(false);
    wxSendTextInputAsChars(stc, text);
    ShowCaretAtCurrentPosition();
}

void ScintillaWX::ClearCompositionIndicator()
{
    pdoc->DecorationSetCurrentIndicator(INDICATOR_IME);
    pdoc->DecorationFillRange(0, 0, pdoc->Length());
}

void ScintillaWX::UndoCompositionText()
{
    if ( pdoc->TentativeActive() )
        pdoc->TentativeUndo();

    ClearCompositionIndicator();
    SetEmptySelection(m_compositionStart);
    m_compositionLength = 0;
}

bool ScintillaWX::StartComposition(long replacementStart,
                                   long replacementLength)
{
    if ( pdoc->IsReadOnly() )
        return false;

    if ( m_compositionActive )
    {
        UndoCompositionText();
        return true;
    }

    // Rolling the pre-edit text back relies on tentative undo actions being
    // recorded, so composition can't start while undo collection is disabled.
    if ( !pdoc->IsCollectingUndo() )
        return false;

    // Cocoa text input only supports a single selection. GTK composition is
    // also kept to the main selection to make the marked range unambiguous.
    sel.SetSelection(sel.RangeMain());

    if ( replacementStart >= 0 )
    {
        const Sci::Position start = PositionFromUTF16(replacementStart);
        const Sci::Position end = RelativePositionUTF16Clamped(
                                start, std::max<long>(0, replacementLength));

        if ( RangeContainsProtected(start, end) )
            return false;

        SetSelection(end, start);
    }
    else if ( SelectionContainsProtected() )
    {
        return false;
    }

    // Selection deletion and virtual-space realization must precede the
    // tentative transaction so undo restores the original text correctly.
    //
    // When the selection contains text, collapse explicitly at its original
    // start: document modification tracking can otherwise move an endpoint
    // to the end of the document when all selected text is deleted. An empty
    // selection may however still be in virtual space, which
    // ClearBeforeTentativeStart() realizes by inserting actual whitespace,
    // and its final position is only known from the tracked selection
    // afterwards.
    const bool selectionDeletesText = sel.RangeMain().Length() != 0;
    Sci::Position insertionPosition = sel.RangeMain().Start().Position();

    ClearBeforeTentativeStart();
    if ( !sel.Empty() )
        return false;

    if ( !selectionDeletesText )
        insertionPosition = sel.RangeMain().Start().Position();

    SetEmptySelection(insertionPosition);
    m_compositionStart = insertionPosition;
    m_compositionLength = 0;
    m_compositionActive = true;
    m_compositionActionStarted = false;
    return true;
}

#ifdef __WXGTK__

bool ScintillaWX::UpdateComposition(const wxString& text,
                                    int cursorCharacters)
{
    // GTK emits a final preedit-changed signal with an empty string when
    // composition ends. Don't start a new composition for this notification,
    // as doing so would leave a stale start position and could alter the
    // current selection.
    if ( text.empty() )
    {
        CancelComposition();
        return true;
    }

    if ( !StartComposition(wxTextInputClient::NoPosition, 0) )
        return false;

    pdoc->TentativeStart();
    m_compositionLength =
        InsertCompositionText(text, CharacterSource::tentativeInput);

    pdoc->DecorationSetCurrentIndicator(INDICATOR_IME);
    pdoc->DecorationFillRange(m_compositionStart, 1, m_compositionLength);

    Sci::Position caret = pdoc->GetRelativePosition(
                              m_compositionStart,
                              std::max(0, cursorCharacters));
    if ( caret == Sci::invalidPosition ||
         caret > m_compositionStart + m_compositionLength )
    {
        caret = m_compositionStart + m_compositionLength;
    }
    SetEmptySelection(caret);

    EnsureCaretVisible();
    ShowCaretAtCurrentPosition();
    return true;
}

bool ScintillaWX::CommitComposition(const wxString& text)
{
    if ( !m_compositionActive )
        return false;

    UndoCompositionText();
    m_compositionActive = false;
    m_compositionLength = 0;
    m_committingComposition = true;
    SendCompositionResult(text);
    m_committingComposition = false;
    return true;
}

#endif // __WXGTK__

void ScintillaWX::CancelComposition()
{
    if ( !m_compositionActive )
        return;

    UndoCompositionText();
    m_compositionActive = false;
    m_compositionLength = 0;
    ShowCaretAtCurrentPosition();
}

#ifdef __WXGTK__

wxRect ScintillaWX::GetIMEContextRect()
{
    const Point pt = PointMainCaret();
    // Keep the candidate window from overlapping the current line.
    return wxRect(static_cast<int>(pt.x),
                  static_cast<int>(pt.y + std::max(4, vs.lineHeight / 4)),
                  0, vs.lineHeight);
}

#endif // __WXGTK__

#ifdef __WXOSX_COCOA__

bool ScintillaWX::InsertText(const wxString& text,
                            long replacementStart,
                            long replacementLength)
{
    // The accent chooser can pass NSNotFound-1 to describe a range which
    // doesn't exist and must not be replaced.
    if ( replacementStart == wxTextInputClient::InvalidPosition )
    {
        CancelComposition();
        return true;
    }

    const bool wasComposing = m_compositionActive;

    // Let the normal wx key event path handle ordinary, non-composed input.
    if ( !wasComposing && replacementStart < 0 )
        return false;

    if ( wasComposing )
    {
        // AppKit normally passes either the marked range or NSNotFound here.
        // The stored composition range is authoritative and applying the
        // replacement range as well would replace it twice.
        UndoCompositionText();
    }
    else if ( !StartComposition(replacementStart, replacementLength) )
    {
        return true;
    }

    m_compositionActive = false;
    m_compositionLength = 0;
    m_committingComposition = wasComposing;
    SendCompositionResult(text);
    m_committingComposition = false;
    return true;
}

bool ScintillaWX::SetMarkedText(const wxString& text,
                               long selectedStart,
                               long selectedLength,
                               long replacementStart,
                               long replacementLength)
{
    // Once composition has started, the existing marked range is replaced.
    if ( m_compositionActive )
        replacementStart = wxTextInputClient::NoPosition;

    if ( !StartComposition(replacementStart, replacementLength) )
        return false;

    if ( text.empty() )
    {
        UnmarkText();
        return true;
    }

    pdoc->TentativeStart();
    m_compositionLength =
        InsertCompositionText(text, CharacterSource::tentativeInput);

    pdoc->DecorationSetCurrentIndicator(INDICATOR_IME);
    pdoc->DecorationFillRange(m_compositionStart, 1, m_compositionLength);

    const Sci::Position compositionEnd =
        m_compositionStart + m_compositionLength;
    const Sci::Position selectionStart = std::min(
        RelativePositionUTF16Clamped(m_compositionStart,
                                     std::max<long>(0, selectedStart)),
        compositionEnd);
    const Sci::Position selectionEnd = std::min(
        RelativePositionUTF16Clamped(selectionStart,
                                     std::max<long>(0, selectedLength)),
        compositionEnd);

    SetSelection(selectionEnd, selectionStart);
    EnsureCaretVisible();
    ShowCaretAtCurrentPosition();
    return true;
}

void ScintillaWX::UnmarkText()
{
    if ( !m_compositionActive )
        return;

    // Accept the marked text by delivering it in the same way as the result
    // passed to InsertText() instead of keeping the tentative text.
    const std::string marked =
        RangeText(m_compositionStart, m_compositionStart + m_compositionLength);

    UndoCompositionText();
    m_compositionActive = false;
    m_compositionLength = 0;

    if ( !marked.empty() )
    {
        m_committingComposition = true;
        SendCompositionResult(wxString::FromUTF8(marked.data(), marked.length()));
        m_committingComposition = false;
    }
}

bool ScintillaWX::GetMarkedTextRange(long* start, long* length) const
{
    if ( !m_compositionActive || m_compositionLength == 0 )
        return false;

    *start = PositionToUTF16(m_compositionStart);
    *length = static_cast<long>(
        pdoc->CountUTF16(m_compositionStart,
                         m_compositionStart + m_compositionLength));
    return true;
}

bool ScintillaWX::GetSelectedTextRange(long* start, long* length) const
{
    const Sci::Position positionStart = sel.RangeMain().Start().Position();
    const Sci::Position positionEnd = sel.RangeMain().End().Position();
    *start = PositionToUTF16(positionStart);
    *length = static_cast<long>(pdoc->CountUTF16(positionStart, positionEnd));
    return true;
}

bool ScintillaWX::GetTextInRange(long start, long length,
                                wxString* text,
                                long* actualStart,
                                long* actualLength) const
{
    if ( start < 0 )
        return false;

    // Convert the start position directly instead of comparing against the
    // total document length in UTF-16, which would need a walk over the
    // whole document to compute.
    long unitsShort = 0;
    const Sci::Position positionStart =
        RelativePositionUTF16Clamped(0, start, &unitsShort);
    if ( unitsShort > 0 )
    {
        // The start position lies beyond the end of the document.
        return false;
    }

    const Sci::Position positionEnd =
        RelativePositionUTF16Clamped(positionStart, std::max<long>(0, length));

    const std::string range = RangeText(positionStart, positionEnd);
    *text = wxString::FromUTF8(range.data(), range.length());
    // Report the range adjusted to character boundaries, which may differ
    // from the requested one if it split a surrogate pair.
    *actualStart = PositionToUTF16(positionStart);
    *actualLength = static_cast<long>(
        pdoc->CountUTF16(positionStart, positionEnd));
    return true;
}

bool ScintillaWX::GetTextRect(long start, long length,
                             wxRect* rect,
                             long* actualStart,
                             long* actualLength)
{
    wxString unused;
    if ( !GetTextInRange(start, length, &unused,
                         actualStart, actualLength) )
    {
        return false;
    }

    const Sci::Position positionStart = PositionFromUTF16(*actualStart);
    const Sci::Position positionEnd =
        RelativePositionUTF16Clamped(positionStart, *actualLength);

    const Point pointStart = LocationFromPosition(positionStart);
    const Point pointEnd = LocationFromPosition(positionEnd);
    const int width = pointStart.y == pointEnd.y
                    ? std::max(0, static_cast<int>(pointEnd.x - pointStart.x))
                    : 0;
    *rect = wxRect(static_cast<int>(pointStart.x),
                   static_cast<int>(pointStart.y),
                   width, vs.lineHeight);
    return true;
}

bool ScintillaWX::GetTextPosition(const wxPoint& point, long* position)
{
    const Sci::Position documentPosition =
        PositionFromLocation(Point::FromInts(point.x, point.y), true, true);
    if ( documentPosition == Sci::invalidPosition )
        return false;

    *position = PositionToUTF16(documentPosition);
    return true;
}

#endif // __WXOSX_COCOA__

#endif // wxHAS_TEXT_INPUT_CLIENT

int  ScintillaWX::DoKeyDown(const wxKeyEvent& evt, bool* consumed)
{
    int key = evt.GetKeyCode();

    if (evt.RawControlDown() && key >= 1 && key <= 26 && key != WXK_BACK)
        key += 'A' - 1;

    switch (key) {
    case WXK_DOWN:              key = SCK_DOWN;     break;
    case WXK_UP:                key = SCK_UP;       break;
    case WXK_LEFT:              key = SCK_LEFT;     break;
    case WXK_RIGHT:             key = SCK_RIGHT;    break;
    case WXK_HOME:              key = SCK_HOME;     break;
    case WXK_END:               key = SCK_END;      break;
    case WXK_PAGEUP:            key = SCK_PRIOR;    break;
    case WXK_PAGEDOWN:          key = SCK_NEXT;     break;
    case WXK_NUMPAD_DOWN:       key = SCK_DOWN;     break;
    case WXK_NUMPAD_UP:         key = SCK_UP;       break;
    case WXK_NUMPAD_LEFT:       key = SCK_LEFT;     break;
    case WXK_NUMPAD_RIGHT:      key = SCK_RIGHT;    break;
    case WXK_NUMPAD_HOME:       key = SCK_HOME;     break;
    case WXK_NUMPAD_END:        key = SCK_END;      break;
    case WXK_NUMPAD_PAGEUP:     key = SCK_PRIOR;    break;
    case WXK_NUMPAD_PAGEDOWN:   key = SCK_NEXT;     break;
    case WXK_NUMPAD_DELETE:     key = SCK_DELETE;   break;
    case WXK_NUMPAD_INSERT:     key = SCK_INSERT;   break;
    case WXK_DELETE:            key = SCK_DELETE;   break;
    case WXK_INSERT:            key = SCK_INSERT;   break;
    case WXK_ESCAPE:            key = SCK_ESCAPE;   break;
    case WXK_BACK:              key = SCK_BACK;     break;
    case WXK_TAB:               key = SCK_TAB;      break;
    case WXK_NUMPAD_ENTER:      wxFALLTHROUGH;
    case WXK_RETURN:            key = SCK_RETURN;   break;
    case WXK_ADD:               wxFALLTHROUGH;
    case WXK_NUMPAD_ADD:        key = SCK_ADD;      break;
    case WXK_SUBTRACT:          wxFALLTHROUGH;
    case WXK_NUMPAD_SUBTRACT:   key = SCK_SUBTRACT; break;
    case WXK_DIVIDE:            wxFALLTHROUGH;
    case WXK_NUMPAD_DIVIDE:     key = SCK_DIVIDE;   break;
    case WXK_CONTROL:           key = 0; break;
    case WXK_ALT:               key = 0; break;
    case WXK_SHIFT:             key = 0; break;
    case WXK_MENU:              key = SCK_MENU; break;
    case WXK_NONE:
#ifdef __WXGTK__
        if (evt.RawControlDown())
        {
            // To allow Ctrl-key shortcuts to work with non-Latin keyboard layouts,
            // look for any available layout that would produce an ASCII letter for
            // the given hardware keycode
            const unsigned keycode = evt.GetRawKeyFlags();
            GdkKeymap* keymap = gdk_keymap_get_for_display(gdk_display_get_default());
            GdkKeymapKey keymapKey = { keycode, 0, 1 };
            do {
                const unsigned keyval = gdk_keymap_lookup_key(keymap, &keymapKey);
                if (keyval >= 'A' && keyval <= 'Z')
                {
                    key = keyval;
                    break;
                }
                keymapKey.group++;
            } while (keymapKey.group < 4);
            if (key == WXK_NONE)
            {
                // There may be no keyboard layouts with Latin keys available,
                // fall back to a hard-coded mapping for the common pc105
                static const char keycodeToKeyval[] = {
                      0,   0,   0,   0,   0,   0,   0,   0,
                      0,   0,   0,   0,   0,   0,   0,   0,
                      0,   0,   0,   0,   0,   0,   0,   0,
                    'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I',
                    'O', 'P',   0,   0,   0,   0, 'A', 'S',
                    'D', 'F', 'G', 'H', 'J', 'K', 'L',   0,
                      0,   0,   0,   0, 'Z', 'X', 'C', 'V',
                    'B', 'N', 'M'
                };
                if (keycode < sizeof(keycodeToKeyval))
                    key = keycodeToKeyval[keycode];
            }
        }
        if (key == WXK_NONE)
#endif
        {
            // This is a Unicode character not representable in Latin-1 or some key
            // without key code at all (e.g. dead key or VK_PROCESSKEY under MSW).
            if (consumed)
                *consumed = false;
            return 0;
        }
    }

    int rv = KeyDownWithModifiers
             (
                key,
                ModifierFlags
                (
                    evt.ShiftDown(),
                    evt.ControlDown(),
                    evt.AltDown(),
                    // Under Mac, ControlDown() returns the status of Cmd key,
                    // so we sneak the status of the real Ctrl key via SCI_META
                    // but we shouldn't be doing this elsewhere.
#ifdef __WXMAC__
                    evt.RawControlDown()
#else
                    0
#endif
                ),
                consumed
             );

    if (key)
        return rv;
    else
        return 1;
}


void ScintillaWX::DoCommand(int ID) {
    Command(ID);
}


bool ScintillaWX::DoContextMenu(Point pt) {
    if (ShouldDisplayPopup(pt))
    {
        // To prevent generating EVT_MOUSE_CAPTURE_LOST.
        if ( HaveMouseCapture() ) {
            SetMouseCapture(false);
        }
        ContextMenu(pt);
        return true;
    }
    return false;
}

void ScintillaWX::DoOnListBox() {
    AutoCompleteCompleted(0, SC_AC_COMMAND);
}


void ScintillaWX::DoMouseCaptureLost()
{
    capturedMouse = false;
}


void ScintillaWX::DoOnIdle(wxIdleEvent& evt) {

    if ( Idle() )
        evt.RequestMore();
    else
        SetIdle(false);
}

//----------------------------------------------------------------------

#if wxUSE_DRAG_AND_DROP
bool ScintillaWX::DoDropText(long x, long y, const wxString& data) {
    SetDragPosition(SelectionPosition(Sci::invalidPosition));

    wxString text = wxTextBuffer::Translate(data,
                                            wxConvertEOLMode(pdoc->eolMode));

    // Send an event to allow the drag details to be changed
    wxStyledTextEvent evt(wxEVT_STC_DO_DROP, stc->GetId());
    evt.SetEventObject(stc);
    evt.SetDragResult(dragResult);
    evt.SetX(x);
    evt.SetY(y);
    evt.SetPosition(PositionFromLocation(Point(x,y)));
    evt.SetString(text);
    stc->GetEventHandler()->ProcessEvent(evt);

    dragResult = evt.GetDragResult();
    if (dragResult == wxDragMove || dragResult == wxDragCopy) {
        DropAt(SelectionPosition(evt.GetPosition()),
               evt.GetString().utf8_str(),
               dragResult == wxDragMove,
               false); // TODO: rectangular?
        return true;
    }
    return false;
}


wxDragResult ScintillaWX::DoDragEnter(wxCoord WXUNUSED(x), wxCoord WXUNUSED(y), wxDragResult def) {
    dragResult = def;
    return dragResult;
}


wxDragResult ScintillaWX::DoDragOver(wxCoord x, wxCoord y, wxDragResult def) {
    SetDragPosition(SelectionPosition(PositionFromLocation(Point(x, y))));

    // Send an event to allow the drag result to be changed
    wxStyledTextEvent evt(wxEVT_STC_DRAG_OVER, stc->GetId());
    evt.SetEventObject(stc);
    evt.SetDragResult(def);
    evt.SetX(x);
    evt.SetY(y);
    evt.SetPosition(PositionFromLocation(Point(x,y)));
    stc->GetEventHandler()->ProcessEvent(evt);

    dragResult = evt.GetDragResult();
    return dragResult;
}


void ScintillaWX::DoDragLeave() {
    SetDragPosition(SelectionPosition(Sci::invalidPosition));
}
#endif // wxUSE_DRAG_AND_DROP
//----------------------------------------------------------------------

void ScintillaWX::DoScrollToLine(int line) {
    ScrollTo(line);
}


void ScintillaWX::DoScrollToColumn(int column) {
    HorizontalScrollTo(wxRound(column * vs.spaceWidth));
}

// wxGTK doesn't appear to need this explicit clipping code any longer, but I
// will leave it here commented out for a while just in case...
void ScintillaWX::ClipChildren(wxDC& WXUNUSED(dc), PRectangle WXUNUSED(rect))
{
//     wxRegion rgn(wxRectFromPRectangle(rect));
//     if (ac.Active()) {
//         wxRect childRect = ((wxWindow*)ac.lb->GetID())->GetRect();
//         rgn.Subtract(childRect);
//     }
//     if (ct.inCallTipMode) {
//         wxSTCCallTip* tip = (wxSTCCallTip*)ct.wCallTip.GetID();
//         wxRect childRect = tip->GetRect();
// #if wxUSE_POPUPWIN
//         childRect.SetPosition(tip->GetMyPosition());
// #endif
//         rgn.Subtract(childRect);
//     }
//     dc.SetClippingRegion(rgn);
}


void ScintillaWX::DoMarkerDefineBitmap(int markerNumber, const wxBitmap& bmp) {
    if ( 0 <= markerNumber && markerNumber <= MARKER_MAX) {
        // Build an RGBA buffer from bmp.
        const int totalPixels = bmp.GetWidth() * bmp.GetHeight();
        wxScopedArray<unsigned char> rgba(4*bmp.GetWidth()*bmp.GetHeight());
        wxImage img = bmp.ConvertToImage();
        int curRGBALoc = 0, curDataLoc = 0, curAlphaLoc = 0;

        if ( img.HasMask() ) {
            for ( int y = 0; y < bmp.GetHeight(); ++y ) {
                for ( int x = 0 ; x < bmp.GetWidth(); ++x ) {
                    rgba[curRGBALoc++] = img.GetData()[curDataLoc++];
                    rgba[curRGBALoc++] = img.GetData()[curDataLoc++];
                    rgba[curRGBALoc++] = img.GetData()[curDataLoc++];
                    rgba[curRGBALoc++] = img.IsTransparent(x,y)
                        ? wxALPHA_TRANSPARENT : wxALPHA_OPAQUE ;
                }
            }
        }
        else if ( img.HasAlpha() ) {
            for ( int i = 0; i < totalPixels; ++i ) {
                rgba[curRGBALoc++] = img.GetData()[curDataLoc++];
                rgba[curRGBALoc++] = img.GetData()[curDataLoc++];
                rgba[curRGBALoc++] = img.GetData()[curDataLoc++];
                rgba[curRGBALoc++] = img.GetAlpha()[curAlphaLoc++];
            }
        }
        else {
            for ( int i = 0; i < totalPixels; ++i ) {
                rgba[curRGBALoc++] = img.GetData()[curDataLoc++];
                rgba[curRGBALoc++] = img.GetData()[curDataLoc++];
                rgba[curRGBALoc++] = img.GetData()[curDataLoc++];
                rgba[curRGBALoc++] = wxALPHA_OPAQUE ;
            }
        }

        // Now follow the same procedure used for handling the
        // SCI_MARKERDEFINERGBAIMAGE message, except use the bitmap's width and
        // height instead of the values stored in sizeRGBAImage.
        Point bitmapSize = Point::FromInts(bmp.GetWidth(), bmp.GetHeight());
        vs.markers[markerNumber].SetRGBAImage(bitmapSize, 1.0f, rgba.get());
        vs.CalcLargestMarkerHeight();
    }
    InvalidateStyleData();
    RedrawSelMargin();
}

void ScintillaWX::DoRegisterImage(int type, const wxBitmap& bmp) {
    static_cast<ListBoxImpl*>(ac.lb.get())->RegisterImageHelper(type, bmp);
}

sptr_t ScintillaWX::DirectFunction(
    ScintillaWX* swx, unsigned int iMessage, uptr_t wParam, sptr_t lParam) {
    return swx->WndProc(iMessage, wParam, lParam);
}

//----------------------------------------------------------------------
// ScintillaWin

#ifdef __WXMSW__

namespace {

POINT POINTFromPoint(Point pt) noexcept {
    POINT ret;
    ret.x = static_cast<LONG>(pt.x);
    ret.y = static_cast<LONG>(pt.y);
    return ret;
}

// Copied from ScintillaWin.cxx.
UINT CodePageFromCharSet(DWORD characterSet, UINT documentCodePage) noexcept {
    if (documentCodePage == SC_CP_UTF8) {
        return SC_CP_UTF8;
    }
    switch (characterSet) {
    case SC_CHARSET_ANSI: return 1252;
    case SC_CHARSET_DEFAULT: return documentCodePage ? documentCodePage : 1252;
    case SC_CHARSET_BALTIC: return 1257;
    case SC_CHARSET_CHINESEBIG5: return 950;
    case SC_CHARSET_EASTEUROPE: return 1250;
    case SC_CHARSET_GB2312: return 936;
    case SC_CHARSET_GREEK: return 1253;
    case SC_CHARSET_HANGUL: return 949;
    case SC_CHARSET_MAC: return 10000;
    case SC_CHARSET_OEM: return 437;
    case SC_CHARSET_RUSSIAN: return 1251;
    case SC_CHARSET_SHIFTJIS: return 932;
    case SC_CHARSET_TURKISH: return 1254;
    case SC_CHARSET_JOHAB: return 1361;
    case SC_CHARSET_HEBREW: return 1255;
    case SC_CHARSET_ARABIC: return 1256;
    case SC_CHARSET_VIETNAMESE: return 1258;
    case SC_CHARSET_THAI: return 874;
    case SC_CHARSET_8859_15: return 28605;
    // Not supported
    case SC_CHARSET_CYRILLIC: return documentCodePage;
    case SC_CHARSET_SYMBOL: return documentCodePage;
    }
    return documentCodePage;
}

}

HWND ScintillaWX::MainHWND() const noexcept {
    return static_cast<HWND>(wMain.GetID());
}

UINT ScintillaWX::CodePageOfDocument() const noexcept {
    return CodePageFromCharSet(vs.styles[STYLE_DEFAULT].characterSet, pdoc->dbcsCodePage);
}

// WM_GETTEXTLENGTH and WM_GETTEXT handlers, based on the functions with the
// same names in ScintillaWin.cxx: both count the text in UTF-16 code units,
// converting it from the document code page if it isn't UTF-8 (which, as in
// the later Scintilla versions, is also done when counting it).
//
// Unlike ScintillaWin, convert the text to a separate string and copy as much
// of it as fits into the caller's buffer, as converting it into the buffer
// directly fails if the buffer ends in the middle of a surrogate pair or of a
// DBCS character.
sptr_t ScintillaWX::GetTextLength() {
    if (pdoc->dbcsCodePage == 0 || IsUnicodeMode()) {
        return pdoc->CountUTF16(0, pdoc->Length());
    }
    const std::string docBytes = RangeText(0, pdoc->Length());
    return ::MultiByteToWideChar(CodePageOfDocument(), 0, docBytes.data(),
                                 static_cast<int>(docBytes.length()), nullptr, 0);
}

sptr_t ScintillaWX::GetText(uptr_t wParam, sptr_t lParam) {
    if (lParam == 0) {
        return GetTextLength();
    }
    if (wParam == 0) {
        return 0;
    }
    wchar_t *ptr = static_cast<wchar_t *>(PtrFromSPtr(lParam));
    const size_t lengthWanted = wParam - 1;
    std::wstring text;
    if (IsUnicodeMode()) {
        Sci::Position sizeRequestedRange =
            pdoc->GetRelativePositionUTF16(0, static_cast<Sci::Position>(lengthWanted));
        if (sizeRequestedRange < 0) {
            // Requested more text than there is in the document.
            sizeRequestedRange = pdoc->Length();
        }
        const std::string docBytes = RangeText(0, sizeRequestedRange);
        text.resize(UTF16Length(docBytes));
        text.resize(UTF16FromUTF8(docBytes, &text[0], text.length()));
    } else {
        // Convert to Unicode using the current Scintilla code page
        const std::string docBytes = RangeText(0, pdoc->Length());
        const UINT cpSrc = CodePageOfDocument();
        const int lengthDoc = static_cast<int>(docBytes.length());
        text.resize(::MultiByteToWideChar(cpSrc, 0, docBytes.data(), lengthDoc, nullptr, 0));
        if (!text.empty()) {
            ::MultiByteToWideChar(cpSrc, 0, docBytes.data(), lengthDoc,
                                  &text[0], static_cast<int>(text.length()));
        }
    }
    const size_t uLen = std::min(text.length(), lengthWanted);
    wmemcpy(ptr, text.data(), uLen);
    ptr[uLen] = L'\0';
    return uLen;
}

// Copied from ScintillaWin::EditMessage() in ScintillaWin.cxx: like there,
// all positions are byte positions in the document.
sptr_t ScintillaWX::EditMessage(unsigned int iMessage, uptr_t wParam, sptr_t lParam) {
    switch (iMessage) {

    case EM_LINEFROMCHAR:
        if (static_cast<Sci::Position>(wParam) < 0) {
            wParam = SelectionStart().Position();
        }
        return pdoc->LineFromPosition(wParam);

    case EM_EXLINEFROMCHAR:
        return pdoc->LineFromPosition(lParam);

    case EM_GETSEL:
        if (wParam) {
            *reinterpret_cast<DWORD *>(wParam) = static_cast<DWORD>(SelectionStart().Position());
        }
        if (lParam) {
            *reinterpret_cast<DWORD *>(lParam) = static_cast<DWORD>(SelectionEnd().Position());
        }
        return MAKELRESULT(SelectionStart().Position(), SelectionEnd().Position());

    case EM_EXGETSEL: {
            if (lParam == 0) {
                return 0;
            }
            CHARRANGE *pCR = reinterpret_cast<CHARRANGE *>(lParam);
            pCR->cpMin = static_cast<LONG>(SelectionStart().Position());
            pCR->cpMax = static_cast<LONG>(SelectionEnd().Position());
        }
        break;

    case EM_SETSEL: {
            Sci::Position nStart = wParam;
            Sci::Position nEnd = lParam;
            if (nStart == 0 && nEnd == -1) {
                nEnd = pdoc->Length();
            }
            if (nStart == -1) {
                nStart = nEnd;  // Remove selection
            }
            SetSelection(nEnd, nStart);
            EnsureCaretVisible();
        }
        break;

    case EM_EXSETSEL: {
            if (lParam == 0) {
                return 0;
            }
            const CHARRANGE *pCR = reinterpret_cast<const CHARRANGE *>(lParam);
            sel.selType = Selection::selStream;
            if (pCR->cpMin == 0 && pCR->cpMax == -1) {
                SetSelection(pCR->cpMin, pdoc->Length());
            } else {
                SetSelection(pCR->cpMin, pCR->cpMax);
            }
            EnsureCaretVisible();
            return pdoc->LineFromPosition(SelectionStart().Position());
        }
    }
    return 0;
}

/**
 * DBCS: support Input Method Editor (IME).
 * Called when IME Window opened.
 */
void ScintillaWX::ImeStartComposition() {
    if (caret.active) {
        // Move IME Window to current caret position
        wxIMCContext imc(stc->GetHandle());
        if (imc) {
            const wxIMMFunctions& imm = wxIMMFunctions::Get();

            const Point pos = PointMainCaret();
            COMPOSITIONFORM CompForm;
            CompForm.dwStyle = CFS_POINT;
            CompForm.ptCurrentPos = POINTFromPoint(pos);

            imm.SetCompositionWindow(imc, &CompForm);

            // Set font of IME window to same as surrounded text.
            if (stylesValid) {
                // Since the style creation code has been made platform independent,
                // The logfont for the IME is recreated here.
                const int styleHere = pdoc->StyleIndexAt(sel.MainCaret());
                LOGFONTW lf = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, L"" };
                int sizeZoomed = vs.styles[styleHere].size + vs.zoomLevel * SC_FONT_SIZE_MULTIPLIER;
                if (sizeZoomed <= 2 * SC_FONT_SIZE_MULTIPLIER) // Hangs if sizeZoomed <= 1
                    sizeZoomed = 2 * SC_FONT_SIZE_MULTIPLIER;
                // The negative is to allow for leading
                lf.lfHeight = -::MulDiv(sizeZoomed, stc->GetDPI().y, 72 * SC_FONT_SIZE_MULTIPLIER);
                lf.lfWeight = vs.styles[styleHere].weight;
                lf.lfItalic = static_cast<BYTE>(vs.styles[styleHere].italic ? 1 : 0);
                lf.lfCharSet = DEFAULT_CHARSET;
                lf.lfFaceName[0] = L'\0';
                if (vs.styles[styleHere].fontName) {
                    const char* fontName = vs.styles[styleHere].fontName;
                    UTF16FromUTF8(fontName, lf.lfFaceName, LF_FACESIZE);
                }

                imm.SetCompositionFontW(imc, &lf);
            }
        }
        // Caret is displayed in IME window. So, caret in Scintilla is useless.
        DropCaret();
    }
}

/** Called when IME Window closed. */
void ScintillaWX::ImeEndComposition() {
    ShowCaretAtCurrentPosition();
}
#endif // __WXMSW__

//----------------------------------------------------------------------
//----------------------------------------------------------------------

#endif // wxUSE_STC
