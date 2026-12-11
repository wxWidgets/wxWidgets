///////////////////////////////////////////////////////////////////////////////
// Name:        tests/controls/styledtextctrltest.cpp
// Purpose:     wxStyledTextCtrl unit test
// Author:      New Pagodi
// Created:     2019-03-10
// Copyright:   (c) 2019 wxWidgets development team
// Licence:     wxWindows licence
///////////////////////////////////////////////////////////////////////////////

#include "testprec.h"

#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#if wxUSE_STC

#ifndef WX_PRECOMP
    #include "wx/app.h"
#endif // WX_PRECOMP

#include "wx/platinfo.h"
#include "wx/stc/stc.h"
#include "wx/uiaction.h"

#include "wx/private/textinput.h"

#ifdef __WXOSX_COCOA__
    #include <objc/message.h>
    #include <objc/runtime.h>
#endif

#ifdef __WXMSW__
    #include "wx/msw/wrapwin.h"
    #include <richedit.h>
#endif

#include "testwindow.h"

TEST_CASE("wxStyledTextCtrl::GetCurLine", "[wxStyledTextCtrl]")
{
    const std::unique_ptr<wxStyledTextCtrl>
        stc(new wxStyledTextCtrl(wxTheApp->GetTopWindow(), wxID_ANY));

    int pos = -1;
    CHECK( stc->GetCurLine(&pos) == "" );
    CHECK( pos == 0 );

    pos = -1;
    CHECK( stc->GetCurLineRaw(&pos).length() == 0 );
    CHECK( pos == 0 );

    stc->SetText("First\nLast");

    stc->GotoPos(2);
    CHECK( stc->GetCurLine(&pos) == "First\n" );
    CHECK( pos == 2 );

    pos = -1;
    CHECK( std::string(stc->GetCurLineRaw(&pos)) == "First\n" );
    CHECK( pos == 2 );

    // The last line doesn't end with EOL, so check that the last character of
    // its text is not lost.
    stc->GotoPos(9);
    CHECK( stc->GetCurLine(&pos) == "Last" );
    CHECK( pos == 3 );

    pos = -1;
    CHECK( std::string(stc->GetCurLineRaw(&pos)) == "Last" );
    CHECK( pos == 3 );
}

#if defined(__WXOSX_COCOA__) || defined(__WXMSW__) || defined(__WXGTK__)

class StcPopupWindowsTestCase
{
public:
    StcPopupWindowsTestCase()
        : m_stc(new wxStyledTextCtrl(wxTheApp->GetTopWindow(), wxID_ANY))
    {
        m_focusAlwaysRetained=true;
        m_calltipClickReceived=false;

        m_stc->Bind(wxEVT_KILL_FOCUS,
                    &StcPopupWindowsTestCase::OnKillSTCFocus, this);
        m_stc->Bind(wxEVT_STC_CALLTIP_CLICK,
                    &StcPopupWindowsTestCase::OnCallTipClick, this);
    }


    void OnKillSTCFocus(wxFocusEvent& WXUNUSED(event))
    {
        m_focusAlwaysRetained=false;
    }

    void OnCallTipClick(wxStyledTextEvent& WXUNUSED(event))
    {
        m_calltipClickReceived=true;
    }

protected:
    const std::unique_ptr<wxStyledTextCtrl> m_stc;
    bool m_focusAlwaysRetained;
    bool m_calltipClickReceived;
};

// This set of tests is used to verify that an autocompletion popup does not
// take focus from its parent styled text control.
TEST_CASE_METHOD(StcPopupWindowsTestCase,
                 "wxStyledTextCtrl::AutoComp",
                 "[wxStyledTextCtrl][focus]")
{
    if ( !EnableUITests() )
        return;

    m_stc->SetFocus();
    m_focusAlwaysRetained = true;
    m_stc->AutoCompShow(0,"ability able about above abroad absence absent");

#if wxUSE_UIACTIONSIMULATOR
    // Pressing the tab key should cause the current entry in the list to be
    // entered into the styled text control. However with GTK+, characters sent
    // with the UI simulator seem to arrive too late, so select the current
    // entry with a double click instead.

    wxUIActionSimulator sim;

#ifdef __WXGTK__
    wxPoint zeroPosition = m_stc->PointFromPosition(0);
    int textHt = m_stc->TextHeight(0);
    int textWd = m_stc->TextWidth(0,"ability");
    wxPoint autoCompPoint(zeroPosition.x + textWd/2,
                            zeroPosition.y + textHt + textHt/2);
    wxPoint scrnPoint = m_stc->ClientToScreen(autoCompPoint);
    sim.MouseMove(scrnPoint);
    sim.MouseDblClick();
#else
    sim.Char(WXK_TAB);
#endif // __WXGTK__
    ::wxYield();
    CHECK( m_stc->GetText() == "ability" );
#endif //wxUSE_UIACTIONSIMULATOR

    if ( m_stc->AutoCompActive() )
        m_stc->AutoCompCancel();

    CHECK_FOCUS_IS( m_stc.get() );

    // Unfortunately under GTK we do get focus loss events, at least sometimes
    // (and actually more often than not, especially with GTK2, but this
    // happens with GTK3 too).
#ifndef __WXGTK__
    CHECK( m_focusAlwaysRetained );
#endif // !__WXGTK__
}

// This test is used to verify that a call tip receives mouse clicks. However
// the clicks do sent with the UI simulator do not seem to be received on
// cocoa for some reason, so skip the test there for now.
#if !defined(__WXOSX_COCOA__)
TEST_CASE_METHOD(StcPopupWindowsTestCase,
                 "wxStyledTextCtrl::Calltip",
                 "[wxStyledTextCtrl][focus]")
{
    if ( !EnableUITests() )
        return;

    m_stc->SetFocus();
    m_calltipClickReceived = false;
    m_focusAlwaysRetained = true;

    wxString calltipText = "This is a calltip.";
    m_stc->CallTipShow(0,calltipText);

#if wxUSE_UIACTIONSIMULATOR
    wxUIActionSimulator sim;
    wxPoint zeroPosition = m_stc->PointFromPosition(0);
    int textHt = m_stc->TextHeight(0);
    int textWd = m_stc->TextWidth(0,calltipText);

    // zeroPosition is the top left of position 0 and the call tip should have
    // roughly the same height as textHt (there seems to be some extra padding
    // that makes it a little taller, but it's roughly the same height),
    // so (zeroPosition.x+textWd/2,zeroPosition.y+textHt+textHt/2) should
    // be the middle of the calltip.
    wxPoint calltipMidPoint(zeroPosition.x + textWd/2,
                            zeroPosition.y + textHt + textHt/2);
    wxPoint scrnPoint = m_stc->ClientToScreen(calltipMidPoint);
    sim.MouseMove(scrnPoint);
    sim.MouseClick();
    ::wxYield();

    CHECK( m_calltipClickReceived );
#endif // wxUSE_UIACTIONSIMULATOR

    if ( m_stc->CallTipActive() )
        m_stc->CallTipCancel();

    // Verify that clicking the call tip did not take focus from the STC.
    //
    // Unfortunately this test fails for unknown reasons under Xvfb (but only
    // there).
    if ( !IsRunningUnderXVFB() )
        CHECK_FOCUS_IS( m_stc.get() );

    // With wxGTK there is the same problem here as in the test above.
#ifndef __WXGTK__
    CHECK( m_focusAlwaysRetained );
#endif // !__WXGTK__
}

#endif // !defined(__WXOSX_COCOA__)

#if defined(__WXMSW__) && wxUSE_GRAPHICS_DIRECT2D

TEST_CASE("wxStyledTextCtrl::Bidirectional", "[wxStyledTextCtrl][rtl]")
{
    const std::unique_ptr<wxStyledTextCtrl>
        stc(new wxStyledTextCtrl(wxTheApp->GetTopWindow(), wxID_ANY));

    // Bidirectional mode is only available with DirectWrite.
    stc->SetBidirectional(wxSTC_BIDIRECTIONAL_L2R);
    CHECK( stc->GetBidirectional() == wxSTC_BIDIRECTIONAL_DISABLED );

    stc->SetTechnology(wxSTC_TECHNOLOGY_DIRECTWRITE);
    if ( stc->GetTechnology() != wxSTC_TECHNOLOGY_DIRECTWRITE )
    {
        WARN("Skipping test as DirectWrite is not available.");
        return;
    }

    stc->SetBidirectional(wxSTC_BIDIRECTIONAL_L2R);
    REQUIRE( stc->GetBidirectional() == wxSTC_BIDIRECTIONAL_L2R );

    // The right-to-left base direction is not implemented.
    stc->SetBidirectional(wxSTC_BIDIRECTIONAL_R2L);
    CHECK( stc->GetBidirectional() == wxSTC_BIDIRECTIONAL_L2R );

    // DirectWrite hit testing doesn't work under Wine, which returns the
    // same position for all characters.
    if ( wxIsRunningUnderWine() )
    {
        WARN("Skipping checking bidirectional layout under Wine.");
    }
    else
    {
        // "ab" followed by Hebrew letters alef, bet and gimel at positions
        // 2, 4 and 6: the latter are displayed from right to left, so the
        // caret positions before each of them go leftwards.
        stc->SetText(wxString::FromUTF8("ab\xd7\x90\xd7\x91\xd7\x92"));
        CHECK( stc->PointFromPosition(4).x < stc->PointFromPosition(2).x );
        CHECK( stc->PointFromPosition(6).x < stc->PointFromPosition(4).x );
    }

    stc->SetTechnology(wxSTC_TECHNOLOGY_DEFAULT);
    CHECK( stc->GetBidirectional() == wxSTC_BIDIRECTIONAL_DISABLED );
}

#endif // __WXMSW__ && wxUSE_GRAPHICS_DIRECT2D

#ifdef wxHAS_TEXT_INPUT_CLIENT

class StcTextInputTestCase
{
public:
    StcTextInputTestCase()
        : m_stc(new wxStyledTextCtrl(wxTheApp->GetTopWindow(), wxID_ANY))
    {
    }

    ~StcTextInputTestCase()
    {
        delete m_stc;
    }

protected:
    wxTextInputClient* GetTextInputClient() const
    {
        return wxFindTextInputClient(m_stc);
    }

    wxStyledTextCtrl* const m_stc;
};

#ifdef __WXGTK__

TEST_CASE_METHOD(StcTextInputTestCase,
                 "wxStyledTextCtrl::GTKTextInput",
                 "[wxStyledTextCtrl][ime]")
{
    wxTextInputClient* const client = GetTextInputClient();
    REQUIRE( client );
    CHECK( client->IsTextInputEnabled() );

    const wxString hiragana =
        wxString::FromUTF8("\xe3\x81\xab");
    const wxString kanji =
        wxString::FromUTF8("\xe6\x97\xa5\xe6\x9c\xac");

    m_stc->SetText("AB");
    m_stc->EmptyUndoBuffer();

    m_stc->SetSelection(0, 2);
    REQUIRE( client->UpdateComposition("", 0) );
    CHECK( m_stc->GetText() == "AB" );
    CHECK( m_stc->GetSelectionStart() == 0 );
    CHECK( m_stc->GetSelectionEnd() == 2 );
    CHECK_FALSE( client->HasActiveComposition() );
    CHECK_FALSE( client->CommitComposition(kanji) );

    m_stc->SetEmptySelection(1);

    REQUIRE( client->UpdateComposition(hiragana, 1) );
    CHECK( m_stc->GetText() == "A" + hiragana + "B" );

    client->CancelComposition();
    CHECK( m_stc->GetText() == "AB" );

    REQUIRE( client->UpdateComposition(hiragana, 1) );
    REQUIRE( client->CommitComposition(kanji) );
    CHECK( m_stc->GetText() == "A" + kanji + "B" );
    CHECK_FALSE( client->CommitComposition(kanji) );

    m_stc->Undo();
    CHECK( m_stc->GetText() == "AB" );

    m_stc->SetEmptySelection(1);
    REQUIRE( client->UpdateComposition(hiragana, 1) );
    m_stc->SetIMEInteraction(wxSTC_IME_WINDOWED);
    CHECK( m_stc->GetText() == "AB" );
    CHECK_FALSE( client->IsTextInputEnabled() );
    m_stc->SetIMEInteraction(wxSTC_IME_INLINE);
    CHECK( client->IsTextInputEnabled() );

    // Rolling the pre-edit text back relies on undo collection.
    m_stc->SetUndoCollection(false);
    CHECK_FALSE( client->IsTextInputEnabled() );
    CHECK_FALSE( client->UpdateComposition(hiragana, 1) );
    CHECK( m_stc->GetText() == "AB" );
    m_stc->SetUndoCollection(true);
    CHECK( client->IsTextInputEnabled() );

    // Disabling it mid-composition must roll the pre-edit text back while
    // its undo actions are still available.
    m_stc->SetEmptySelection(1);
    REQUIRE( client->UpdateComposition(hiragana, 1) );
    m_stc->SetUndoCollection(false);
    CHECK_FALSE( client->HasActiveComposition() );
    CHECK( m_stc->GetText() == "AB" );
    m_stc->SetUndoCollection(true);

    // Composing in virtual space first realizes it as actual whitespace and
    // the composition starts after it.
    m_stc->SetText("A");
    m_stc->EmptyUndoBuffer();
    m_stc->SetVirtualSpaceOptions(wxSTC_VS_USERACCESSIBLE);
    m_stc->SetEmptySelection(1);
    m_stc->SetSelectionNCaretVirtualSpace(0, 3);
    m_stc->SetSelectionNAnchorVirtualSpace(0, 3);
    REQUIRE( client->UpdateComposition(hiragana, 1) );
    CHECK( m_stc->GetText() == "A   " + hiragana );
    REQUIRE( client->CommitComposition(kanji) );
    CHECK( m_stc->GetText() == "A   " + kanji );

    // Modifications which would invalidate the tentative rollback end the
    // composition first instead of corrupting the document later.
    m_stc->SetText("AB");
    m_stc->SetEmptySelection(1);
    REQUIRE( client->UpdateComposition(hiragana, 1) );
    m_stc->SetText("XY");
    CHECK( m_stc->GetText() == "XY" );
    CHECK_FALSE( client->HasActiveComposition() );
    REQUIRE( client->UpdateComposition(hiragana, 1) );
    CHECK( m_stc->GetText() == hiragana + "XY" );
    client->CancelComposition();
    CHECK( m_stc->GetText() == "XY" );

    m_stc->SetEmptySelection(1);
    REQUIRE( client->UpdateComposition(hiragana, 1) );
    m_stc->EmptyUndoBuffer();
    CHECK( m_stc->GetText() == "XY" );
    CHECK_FALSE( client->HasActiveComposition() );

    m_stc->SetEmptySelection(1);
    REQUIRE( client->UpdateComposition(hiragana, 1) );
    m_stc->ClearAll();
    CHECK( m_stc->GetText().empty() );
    CHECK_FALSE( client->HasActiveComposition() );

    m_stc->SetText("AB");
    m_stc->SetEmptySelection(1);
    REQUIRE( client->UpdateComposition(hiragana, 1) );
    m_stc->AppendText("C");
    CHECK( m_stc->GetText() == "ABC" );
    CHECK_FALSE( client->HasActiveComposition() );

    // The whole composition is reported as a single action, even though
    // each update replaces the previous pre-edit text.
    m_stc->SetText("AB");
    m_stc->EmptyUndoBuffer();
    m_stc->SetEmptySelection(2);
    auto actionsStarted = std::make_shared<int>(0);
    m_stc->Bind(wxEVT_STC_MODIFIED,
                [actionsStarted](wxStyledTextEvent& event)
                {
                    if ( event.GetModificationType() & wxSTC_STARTACTION )
                        ++*actionsStarted;
                    event.Skip();
                });
    REQUIRE( client->UpdateComposition(hiragana, 1) );
    REQUIRE( client->UpdateComposition(hiragana + hiragana, 2) );
    REQUIRE( client->UpdateComposition(hiragana + hiragana + hiragana, 3) );
    REQUIRE( client->CommitComposition(kanji) );
    CHECK( m_stc->GetText() == "AB" + kanji );
    CHECK( *actionsStarted == 1 );

    REQUIRE( client->UpdateComposition(hiragana, 1) );
    CHECK( *actionsStarted == 2 );
    client->CancelComposition();
    CHECK( m_stc->GetText() == "AB" + kanji );

    // The result of the composition, but not the text being composed, is
    // inserted using wxEVT_CHAR events which can be used to filter it.
    m_stc->SetText("AB");
    m_stc->EmptyUndoBuffer();
    m_stc->SetEmptySelection(2);
    auto chars = std::make_shared<wxString>();
    const wxUniChar vetoed = kanji[1];
    m_stc->Bind(wxEVT_CHAR,
                [chars, vetoed](wxKeyEvent& event)
                {
                    *chars += event.GetUnicodeKey();
                    if ( event.GetUnicodeKey() != vetoed )
                        event.Skip();
                });
    // Only the characters actually inserted are notified about.
    auto added = std::make_shared<wxString>();
    m_stc->Bind(wxEVT_STC_CHARADDED,
                [added](wxStyledTextEvent& event)
                {
                    *added += wxUniChar(event.GetKey());
                    event.Skip();
                });
    REQUIRE( client->UpdateComposition(hiragana, 1) );
    REQUIRE( client->UpdateComposition(hiragana + hiragana, 2) );
    CHECK( chars->empty() );
    CHECK( added->empty() );
    REQUIRE( client->CommitComposition(kanji) );
    CHECK( *chars == kanji );
    CHECK( *added == kanji.Left(1) );
    CHECK( m_stc->GetText() == "AB" + kanji.Left(1) );
}

#endif // __WXGTK__

#ifdef __WXOSX_COCOA__

TEST_CASE_METHOD(StcTextInputTestCase,
                 "wxStyledTextCtrl::CocoaTextInput",
                 "[wxStyledTextCtrl][ime]")
{
    wxTextInputClient* const client = GetTextInputClient();
    REQUIRE( client );
    CHECK( client->IsTextInputEnabled() );

    const wxString hiragana =
        wxString::FromUTF8("\xe3\x81\xab");
    const wxString kanji =
        wxString::FromUTF8("\xe6\x97\xa5\xe6\x9c\xac");
    const wxString original =
        wxString::FromUTF8("A\xf0\x9f\x98\x80" "B");

    m_stc->SetText(original);
    m_stc->EmptyUndoBuffer();
    m_stc->SetSelection(1, 5);

    REQUIRE( client->SetMarkedText(
        hiragana, 1, 0, wxTextInputClient::NoPosition, 0) );
    CHECK( m_stc->GetText() == "A" + hiragana + "B" );
    CHECK( client->HasMarkedText() );

    long start, length;
    REQUIRE( client->GetMarkedTextRange(&start, &length) );
    CHECK( start == 1 );
    CHECK( length == 1 );
    REQUIRE( client->GetSelectedTextRange(&start, &length) );
    CHECK( start == 2 );
    CHECK( length == 0 );

    REQUIRE( client->SetMarkedText(
        kanji, 2, 0, wxTextInputClient::NoPosition, 0) );
    CHECK( m_stc->GetText() == "A" + kanji + "B" );
    REQUIRE( client->InsertText(
        kanji, wxTextInputClient::NoPosition, 0) );
    CHECK_FALSE( client->HasMarkedText() );
    CHECK( m_stc->GetText() == "A" + kanji + "B" );

    m_stc->Undo();
    CHECK( m_stc->GetText() == "AB" );
    m_stc->Undo();
    CHECK( m_stc->GetText() == original );

    // After choosing a candidate, some input methods send insertNewline: to
    // accept it instead of calling insertText:. It must commit the marked
    // text without inserting a newline.
    m_stc->SetSelection(1, 5);
    REQUIRE( client->SetMarkedText(
        kanji, 2, 0, wxTextInputClient::NoPosition, 0) );
    using SendSelector = void (*)(void*, SEL, SEL);
    reinterpret_cast<SendSelector>(objc_msgSend)(
        m_stc->GetHandle(),
        sel_registerName("doCommandBySelector:"),
        sel_registerName("insertNewline:"));
    CHECK_FALSE( client->HasMarkedText() );
    CHECK( m_stc->GetText() == "A" + kanji + "B" );

    m_stc->Undo();
    CHECK( m_stc->GetText() == "AB" );
    m_stc->Undo();
    CHECK( m_stc->GetText() == original );

    wxString text;
    long actualStart, actualLength;
    REQUIRE( client->GetTextInRange(0, 4, &text,
                                    &actualStart, &actualLength) );
    CHECK( text == original );
    CHECK( actualStart == 0 );
    CHECK( actualLength == 4 );

    REQUIRE( client->InsertText("X", 1, 2) );
    CHECK( m_stc->GetText() == "AXB" );
    REQUIRE( client->InsertText(
        "ignored", wxTextInputClient::InvalidPosition, 0) );
    CHECK( m_stc->GetText() == "AXB" );

    m_stc->SetEmptySelection(m_stc->GetTextLength());
    REQUIRE( client->SetMarkedText(
        hiragana, 1, 0, wxTextInputClient::NoPosition, 0) );
    CHECK( client->HasMarkedText() );
    m_stc->SetIMEInteraction(wxSTC_IME_WINDOWED);
    CHECK( m_stc->GetText() == "AXB" );
    CHECK_FALSE( client->HasMarkedText() );
    CHECK_FALSE( client->IsTextInputEnabled() );
    m_stc->SetIMEInteraction(wxSTC_IME_INLINE);
    CHECK( client->IsTextInputEnabled() );

    // Rolling the pre-edit text back relies on undo collection.
    m_stc->SetUndoCollection(false);
    CHECK_FALSE( client->IsTextInputEnabled() );
    CHECK_FALSE( client->SetMarkedText(
        hiragana, 1, 0, wxTextInputClient::NoPosition, 0) );
    CHECK( m_stc->GetText() == "AXB" );
    m_stc->SetUndoCollection(true);
    CHECK( client->IsTextInputEnabled() );

    // Disabling it mid-composition must roll the pre-edit text back while
    // its undo actions are still available.
    m_stc->SetEmptySelection(1);
    REQUIRE( client->SetMarkedText(
        hiragana, 1, 0, wxTextInputClient::NoPosition, 0) );
    CHECK( client->HasMarkedText() );
    m_stc->SetUndoCollection(false);
    CHECK_FALSE( client->HasMarkedText() );
    CHECK( m_stc->GetText() == "AXB" );
    m_stc->SetUndoCollection(true);

    // Ranges splitting a surrogate pair are extended to the boundaries of
    // the character containing them.
    m_stc->SetText(original);
    m_stc->EmptyUndoBuffer();
    REQUIRE( client->GetTextInRange(1, 1, &text,
                                    &actualStart, &actualLength) );
    CHECK( text == wxString::FromUTF8("\xf0\x9f\x98\x80") );
    CHECK( actualStart == 1 );
    CHECK( actualLength == 2 );

    REQUIRE( client->GetTextInRange(2, 1, &text,
                                    &actualStart, &actualLength) );
    CHECK( text == "B" );
    CHECK( actualStart == 3 );
    CHECK( actualLength == 1 );

    REQUIRE( client->InsertText("X", 1, 1) );
    CHECK( m_stc->GetText() == "AXB" );

    // Composing in virtual space first realizes it as actual whitespace and
    // the composition starts after it.
    m_stc->SetText("A");
    m_stc->EmptyUndoBuffer();
    m_stc->SetVirtualSpaceOptions(wxSTC_VS_USERACCESSIBLE);
    m_stc->SetEmptySelection(1);
    m_stc->SetSelectionNCaretVirtualSpace(0, 3);
    m_stc->SetSelectionNAnchorVirtualSpace(0, 3);
    REQUIRE( client->SetMarkedText(
        hiragana, 1, 0, wxTextInputClient::NoPosition, 0) );
    CHECK( m_stc->GetText() == "A   " + hiragana );
    REQUIRE( client->InsertText(
        kanji, wxTextInputClient::NoPosition, 0) );
    CHECK( m_stc->GetText() == "A   " + kanji );

    // Modifications which would invalidate the tentative rollback end the
    // composition first instead of corrupting the document later.
    m_stc->SetText("AB");
    m_stc->SetEmptySelection(1);
    REQUIRE( client->SetMarkedText(
        hiragana, 1, 0, wxTextInputClient::NoPosition, 0) );
    m_stc->SetText("XY");
    CHECK( m_stc->GetText() == "XY" );
    CHECK_FALSE( client->HasMarkedText() );
    REQUIRE( client->SetMarkedText(
        hiragana, 1, 0, wxTextInputClient::NoPosition, 0) );
    CHECK( m_stc->GetText() == hiragana + "XY" );
    client->CancelComposition();
    CHECK( m_stc->GetText() == "XY" );

    m_stc->SetEmptySelection(1);
    REQUIRE( client->SetMarkedText(
        hiragana, 1, 0, wxTextInputClient::NoPosition, 0) );
    m_stc->EmptyUndoBuffer();
    CHECK( m_stc->GetText() == "XY" );
    CHECK_FALSE( client->HasMarkedText() );

    m_stc->SetEmptySelection(1);
    REQUIRE( client->SetMarkedText(
        hiragana, 1, 0, wxTextInputClient::NoPosition, 0) );
    m_stc->ClearAll();
    CHECK( m_stc->GetText().empty() );
    CHECK_FALSE( client->HasMarkedText() );

    m_stc->SetText("AB");
    m_stc->SetEmptySelection(1);
    REQUIRE( client->SetMarkedText(
        hiragana, 1, 0, wxTextInputClient::NoPosition, 0) );
    m_stc->AppendText("C");
    CHECK( m_stc->GetText() == "ABC" );
    CHECK_FALSE( client->HasMarkedText() );

    // The whole composition is reported as a single action, even though
    // each update replaces the previous marked text.
    m_stc->SetText("AB");
    m_stc->EmptyUndoBuffer();
    m_stc->SetEmptySelection(2);
    auto actionsStarted = std::make_shared<int>(0);
    m_stc->Bind(wxEVT_STC_MODIFIED,
                [actionsStarted](wxStyledTextEvent& event)
                {
                    if ( event.GetModificationType() & wxSTC_STARTACTION )
                        ++*actionsStarted;
                    event.Skip();
                });
    REQUIRE( client->SetMarkedText(
        hiragana, 1, 0, wxTextInputClient::NoPosition, 0) );
    REQUIRE( client->SetMarkedText(
        hiragana + hiragana, 2, 0, wxTextInputClient::NoPosition, 0) );
    REQUIRE( client->SetMarkedText(
        hiragana + hiragana + hiragana, 3, 0,
        wxTextInputClient::NoPosition, 0) );
    REQUIRE( client->InsertText(
        kanji, wxTextInputClient::NoPosition, 0) );
    CHECK( m_stc->GetText() == "AB" + kanji );
    CHECK( *actionsStarted == 1 );

    REQUIRE( client->SetMarkedText(
        hiragana, 1, 0, wxTextInputClient::NoPosition, 0) );
    CHECK( *actionsStarted == 2 );
    client->CancelComposition();
    CHECK( m_stc->GetText() == "AB" + kanji );

    // The result of the composition, but not the text being composed, is
    // inserted using wxEVT_CHAR events which can be used to filter it.
    m_stc->SetText("AB");
    m_stc->EmptyUndoBuffer();
    m_stc->SetEmptySelection(2);
    auto chars = std::make_shared<wxString>();
    const wxUniChar vetoed = kanji[1];
    m_stc->Bind(wxEVT_CHAR,
                [chars, vetoed](wxKeyEvent& event)
                {
                    *chars += event.GetUnicodeKey();
                    if ( event.GetUnicodeKey() != vetoed )
                        event.Skip();
                });
    // Only the characters actually inserted are notified about.
    auto added = std::make_shared<wxString>();
    m_stc->Bind(wxEVT_STC_CHARADDED,
                [added](wxStyledTextEvent& event)
                {
                    *added += wxUniChar(event.GetKey());
                    event.Skip();
                });
    REQUIRE( client->SetMarkedText(
        hiragana, 1, 0, wxTextInputClient::NoPosition, 0) );
    REQUIRE( client->SetMarkedText(
        hiragana + hiragana, 2, 0, wxTextInputClient::NoPosition, 0) );
    CHECK( chars->empty() );
    CHECK( added->empty() );
    REQUIRE( client->InsertText(
        kanji, wxTextInputClient::NoPosition, 0) );
    CHECK( *chars == kanji );
    CHECK( *added == kanji.Left(1) );
    CHECK( m_stc->GetText() == "AB" + kanji.Left(1) );

    // The same applies to the marked text accepted without InsertText().
    chars->clear();
    added->clear();
    REQUIRE( client->SetMarkedText(
        hiragana, 1, 0, wxTextInputClient::NoPosition, 0) );
    CHECK( added->empty() );
    client->UnmarkText();
    CHECK( *chars == hiragana );
    CHECK( *added == hiragana );
    CHECK( m_stc->GetText() == "AB" + kanji.Left(1) + hiragana );
}

#endif // __WXOSX_COCOA__

#endif // wxHAS_TEXT_INPUT_CLIENT

#endif // defined(__WXOSX_COCOA__) || defined(__WXMSW__) || defined(__WXGTK__)

// Check PositionToXY() and XYToPosition() using the expected coordinates of all
// positions, including the one after the last character.
static void CheckPositionsAndXY(const wxStyledTextCtrl& stc,
                                const std::vector<std::pair<long, long>>& coords)
{
    const long last = stc.GetLastPosition();
    REQUIRE( last == static_cast<long>(coords.size()) - 1 );

    // The first of the positions with the given coordinates is returned if
    // there is more than one of them.
    std::map<std::pair<long, long>, long> positions;
    long maxX = 0;
    for ( long pos = 0; pos <= last; ++pos )
    {
        INFO("pos=" << pos);

        long x = -1, y = -1;
        CHECK( stc.PositionToXY(pos, &x, &y) );
        CHECK( x == coords[pos].first );
        CHECK( y == coords[pos].second );

        positions.emplace(coords[pos], pos);
        maxX = wxMax(maxX, coords[pos].first);
    }

    CHECK_FALSE( stc.PositionToXY(-1, nullptr, nullptr) );
    CHECK_FALSE( stc.PositionToXY(last + 1, nullptr, nullptr) );

    const long numLines = stc.GetNumberOfLines();
    for ( long y = -1; y <= numLines; ++y )
    {
        for ( long x = -1; x <= maxX + 2; ++x )
        {
            INFO("x=" << x << ", y=" << y);

            const auto it = positions.find({x, y});
            CHECK( stc.XYToPosition(x, y) ==
                        (it == positions.end() ? -1 : it->second) );
        }
    }
}

TEST_CASE("wxStyledTextCtrl::PositionToXY", "[wxStyledTextCtrl]")
{
    const std::unique_ptr<wxStyledTextCtrl>
        stc(new wxStyledTextCtrl(wxTheApp->GetTopWindow(), wxID_ANY));

    SECTION("Empty")
    {
        CheckPositionsAndXY(*stc, { {0, 0} });
    }

    SECTION("One line")
    {
        stc->SetText("1234");
        CheckPositionsAndXY(*stc, { {0, 0}, {1, 0}, {2, 0}, {3, 0}, {4, 0} });
    }

    SECTION("Few lines")
    {
        stc->SetText("123\nab\nX");
        CheckPositionsAndXY(*stc,
            { {0, 0}, {1, 0}, {2, 0}, {3, 0},
              {0, 1}, {1, 1}, {2, 1},
              {0, 2}, {1, 2} });
    }

    SECTION("Empty lines")
    {
        stc->SetText("\n\n\n");
        CheckPositionsAndXY(*stc, { {0, 0}, {0, 1}, {0, 2}, {0, 3} });
    }

    SECTION("Mixed lines")
    {
        stc->SetText("123\na\n\nX\n\n");
        CheckPositionsAndXY(*stc,
            { {0, 0}, {1, 0}, {2, 0}, {3, 0},
              {0, 1}, {1, 1},
              {0, 2},
              {0, 3}, {1, 3},
              {0, 4},
              {0, 5} });
    }

    // As in wxTextCtrl, positions before both characters of the line end have
    // the same coordinates.
    SECTION("CR LF")
    {
        stc->SetText("123\r\na\r\n\r\nX\r\n\r\n");
        CheckPositionsAndXY(*stc,
            { {0, 0}, {1, 0}, {2, 0}, {3, 0}, {3, 0},
              {0, 1}, {1, 1}, {1, 1},
              {0, 2}, {0, 2},
              {0, 3}, {1, 3}, {1, 3},
              {0, 4}, {0, 4},
              {0, 5} });
    }
}

#ifdef __WXMSW__

// Screen readers read the windows of "Scintilla" class, which is used by
// wxStyledTextCtrl under MSW, using the standard edit control messages, so
// check that they are answered as native Scintilla does.
TEST_CASE("wxStyledTextCtrl::EditMessages", "[wxStyledTextCtrl][msw]")
{
    const std::unique_ptr<wxStyledTextCtrl>
        stc(new wxStyledTextCtrl(wxTheApp->GetTopWindow(), wxID_ANY));
    const HWND hwnd = stc->GetHWND();

    // The second line contains a character taking 2 bytes in UTF-8 and the
    // third one a character outside of the BMP taking 4 bytes in UTF-8 and 2
    // UTF-16 code units: positions are in bytes, but the text is in UTF-16.
    const wxString text =
        wxString::FromUTF8("abc\nd\xc3\xa9" "f\n\xf0\x9f\x98\x80z");
    stc->SetText(text);
    const std::wstring textW = text.ToStdWstring();
    REQUIRE( textW.length() == 11 );

    CHECK( ::SendMessage(hwnd, WM_GETTEXTLENGTH, 0, 0) == 11 );

    wchar_t buf[64];
    CHECK( ::SendMessage(hwnd, WM_GETTEXT, WXSIZEOF(buf), (LPARAM)buf) == 11 );
    CHECK( std::wstring(buf) == textW );

    // The text is truncated to fit the buffer, even in the middle of a
    // surrogate pair.
    CHECK( ::SendMessage(hwnd, WM_GETTEXT, 7, (LPARAM)buf) == 6 );
    CHECK( std::wstring(buf) == textW.substr(0, 6) );
    CHECK( ::SendMessage(hwnd, WM_GETTEXT, 10, (LPARAM)buf) == 9 );
    CHECK( std::wstring(buf) == textW.substr(0, 9) );
    CHECK( ::SendMessage(hwnd, WM_GETTEXT, 0, (LPARAM)buf) == 0 );

    CHECK( ::SendMessage(hwnd, EM_GETLINECOUNT, 0, 0) == 3 );
    CHECK( ::SendMessage(hwnd, EM_LINEINDEX, 0, 0) == 0 );
    CHECK( ::SendMessage(hwnd, EM_LINEINDEX, 1, 0) == 4 );
    CHECK( ::SendMessage(hwnd, EM_LINEINDEX, 2, 0) == 9 );
    CHECK( ::SendMessage(hwnd, EM_LINEFROMCHAR, 7, 0) == 1 );
    CHECK( ::SendMessage(hwnd, EM_LINEFROMCHAR, 9, 0) == 2 );
    CHECK( ::SendMessage(hwnd, EM_EXLINEFROMCHAR, 0, 13) == 2 );

    stc->SetSelection(5, 7);

    DWORD start = 0,
          end = 0;
    CHECK( ::SendMessage(hwnd, EM_GETSEL, (WPARAM)&start, (LPARAM)&end)
            == MAKELRESULT(5, 7) );
    CHECK( start == 5 );
    CHECK( end == 7 );

    CHARRANGE cr = { 0, 0 };
    ::SendMessage(hwnd, EM_EXGETSEL, 0, (LPARAM)&cr);
    CHECK( cr.cpMin == 5 );
    CHECK( cr.cpMax == 7 );

    // The line containing the start of the selection is used by default.
    CHECK( ::SendMessage(hwnd, EM_LINEFROMCHAR, (WPARAM)-1, 0) == 1 );
    CHECK( ::SendMessage(hwnd, EM_LINEINDEX, (WPARAM)-1, 0) == 4 );

    char textA[64];
    ::SendMessage(hwnd, EM_GETSELTEXT, 0, (LPARAM)textA);
    CHECK( std::string(textA) == "\xc3\xa9" );

    TEXTRANGEA tr;
    tr.chrg.cpMin = 9;
    tr.chrg.cpMax = 14;
    tr.lpstrText = textA;
    CHECK( ::SendMessage(hwnd, EM_GETTEXTRANGE, 0, (LPARAM)&tr) == 5 );
    CHECK( std::string(textA) == "\xf0\x9f\x98\x80z" );

    ::SendMessage(hwnd, EM_SETSEL, 0, 3);
    CHECK( stc->GetSelectionStart() == 0 );
    CHECK( stc->GetSelectionEnd() == 3 );

    ::SendMessage(hwnd, EM_SETSEL, 0, -1);
    CHECK( stc->GetSelectionStart() == 0 );
    CHECK( stc->GetSelectionEnd() == 14 );

    ::SendMessage(hwnd, EM_SETSEL, (WPARAM)-1, 2);
    CHECK( stc->GetSelectionStart() == 2 );
    CHECK( stc->GetSelectionEnd() == 2 );

    cr.cpMin = 4;
    cr.cpMax = 8;
    CHECK( ::SendMessage(hwnd, EM_EXSETSEL, 0, (LPARAM)&cr) == 1 );
    CHECK( stc->GetSelectionStart() == 4 );
    CHECK( stc->GetSelectionEnd() == 8 );

    // WM_SETTEXT still sets the window title, which is used as the label.
    stc->SetLabel("label");
    CHECK( stc->GetLabel() == "label" );
    CHECK( stc->GetText() == text );
}

#endif // __WXMSW__

#endif // wxUSE_STC

