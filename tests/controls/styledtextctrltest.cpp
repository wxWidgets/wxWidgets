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
#include <utility>
#include <vector>

#if wxUSE_STC

#ifndef WX_PRECOMP
    #include "wx/app.h"
    #include "wx/platinfo.h"
#endif // WX_PRECOMP

#include "wx/stc/stc.h"
#include "wx/uiaction.h"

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

    stc->SetBidirectional(wxSTC_BIDIRECTIONAL_R2L);
    CHECK( stc->GetBidirectional() == wxSTC_BIDIRECTIONAL_R2L);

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

#endif // wxUSE_STC
