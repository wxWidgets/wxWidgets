///////////////////////////////////////////////////////////////////////////////
// Name:        tests/controls/textctrltest.cpp
// Purpose:     wxTextCtrl unit test
// Author:      Vadim Zeitlin
// Created:     2007-09-25
// Copyright:   (c) 2007 Vadim Zeitlin <vadim@wxwidgets.org>
///////////////////////////////////////////////////////////////////////////////

// ----------------------------------------------------------------------------
// headers
// ----------------------------------------------------------------------------

#include "testprec.h"

#if wxUSE_TEXTCTRL


#ifndef WX_PRECOMP
    #include "wx/app.h"
    #include "wx/textctrl.h"
#endif // WX_PRECOMP

#include "wx/platinfo.h"
#include "wx/uiaction.h"

#if wxUSE_CLIPBOARD
    #include "wx/clipbrd.h"
    #include "wx/dataobj.h"
#endif // wxUSE_CLIPBOARD

#include "waitfor.h"

#ifdef __WXQT__
#include <QtGlobal>
#endif

#include "wx/private/localeset.h"

#include "textentrytest.h"
#include "testableframe.h"
#include "asserthelper.h"

#include <algorithm>
#include <memory>

static const int TEXT_HEIGHT = 200;

#if defined(__WXMSW__) && !defined(__WXUNIVERSAL__)
    #define wxHAS_2CHAR_NEWLINES
    #if wxUSE_UIACTIONSIMULATOR && wxUSE_RICHEDIT
        #define wxHAS_TEXT_URL_TEST
    #endif
#endif

#if defined(__WXMSW__) && wxUSE_RICHEDIT && wxUSE_DRAG_AND_DROP
    #define wxHAS_TEXT_DROP_TEST

    #include "wx/dataobj.h"
    #include "wx/msw/private.h"
    #include "wx/msw/ole/oleutils.h"
#endif

// ----------------------------------------------------------------------------
// test class
// ----------------------------------------------------------------------------

class TextCtrlTestCase : public TextEntryTestCase
{
public:
    // The style is specified by the derived class below to run the same tests
    // for the multi-line controls too.
    explicit TextCtrlTestCase(long style = 0)
        : m_style(style)
    {
        CreateText(0);
    }


protected:
    virtual wxTextEntry *GetTestEntry() const override { return m_text.get(); }
    virtual wxWindow *GetTestWindow() const override { return m_text.get(); }

    // These tests are run for both single and multi-line controls.
    void ReadOnly();
    void MaxLength();
    void StreamInput();
    void Redirector();

    // And these ones only make sense for the multi-line ones.
    void MultiLineReplace();
    //void ProcessEnter();
#ifdef wxHAS_TEXT_URL_TEST
    void Url();
#endif
    void Style();
    void FontStyle();
    void Lines();
#if wxUSE_LOG
    void LogTextCtrl();
#endif // wxUSE_LOG
    void LongText();
    void PositionToCoords();
    void PositionToCoordsRich();
    void PositionToCoordsRich2();
    void PositionToXYMultiLine();
    void XYToPositionMultiLine();
#if wxUSE_RICHEDIT
    void PositionToXYMultiLineRich();
    void XYToPositionMultiLineRich();
    void PositionToXYMultiLineRich2();
    void XYToPositionMultiLineRich2();
#endif // wxUSE_RICHEDIT

    // While these ones are only for the single line controls.
    void HitTestSingleLine();
    void PositionToXYSingleLine();
    void XYToPositionSingleLine();

    void DoPositionToCoordsTestWithStyle(long style);
    void DoPositionToXYMultiLine(long style);
    void DoXYToPositionMultiLine(long style);

    // Create the control with the following styles added to m_style which may
    // (or not) already contain wxTE_MULTILINE.
    void CreateText(long extraStyles);

    // Return a string pattern of length _len_ used as text lines in multi-line control
    static wxString MakeLinePattern(int len = 100);

    std::unique_ptr<wxTextCtrl> m_text;

    std::unique_ptr<wxWindow> m_dummySibling;

    const long m_style;

    wxDECLARE_NO_COPY_CLASS(TextCtrlTestCase);
};

// Fixture used for running the same tests for the multi-line controls.
class MultiLineTextCtrlTestCase : public TextCtrlTestCase
{
public:
    MultiLineTextCtrlTestCase() : TextCtrlTestCase(wxTE_MULTILINE) { }

    wxDECLARE_NO_COPY_CLASS(MultiLineTextCtrlTestCase);
};

// All wxTextEntry tests are run for both single and multi-line controls.
wxTEXT_ENTRY_TESTS(TextCtrlTestCase, "wxTextCtrl",
                   "[wxTextCtrl][text-entry]");
wxTEXT_ENTRY_TESTS(MultiLineTextCtrlTestCase, "wxTextCtrl::MultiLine",
                   "[wxTextCtrl][multiline][text-entry]");

// And so are the tests defined using this macro.
#define wxTEXT_CTRL_TESTS(name)                                              \
    wxTEST_CASE_FOR_METHOD(TextCtrlTestCase, "wxTextCtrl", name,             \
                           "[wxTextCtrl]")                                   \
    wxTEST_CASE_FOR_METHOD(MultiLineTextCtrlTestCase, "wxTextCtrl::MultiLine",\
                           name, "[wxTextCtrl][multiline]")

#if wxUSE_UIACTIONSIMULATOR
    wxTEXT_CTRL_TESTS(ReadOnly)
    wxTEXT_CTRL_TESTS(MaxLength)
#endif // wxUSE_UIACTIONSIMULATOR

wxTEXT_CTRL_TESTS(StreamInput)
wxTEXT_CTRL_TESTS(Redirector)

// The remaining tests are only run for the controls of a single kind.
#define wxTEXT_CTRL_SINGLE_LINE_TEST(name)                                   \
    wxTEST_CASE_FOR_METHOD(TextCtrlTestCase, "wxTextCtrl", name,             \
                           "[wxTextCtrl]")

#define wxTEXT_CTRL_MULTI_LINE_TEST(name)                                    \
    wxTEST_CASE_FOR_METHOD(MultiLineTextCtrlTestCase, "wxTextCtrl::MultiLine",\
                           name, "[wxTextCtrl][multiline]")

wxTEXT_CTRL_SINGLE_LINE_TEST(HitTestSingleLine)
wxTEXT_CTRL_SINGLE_LINE_TEST(PositionToXYSingleLine)
wxTEXT_CTRL_SINGLE_LINE_TEST(XYToPositionSingleLine)

wxTEXT_CTRL_MULTI_LINE_TEST(MultiLineReplace)
#ifdef wxHAS_TEXT_URL_TEST
    wxTEXT_CTRL_MULTI_LINE_TEST(Url)
#endif
wxTEXT_CTRL_MULTI_LINE_TEST(Style)
wxTEXT_CTRL_MULTI_LINE_TEST(FontStyle)
wxTEXT_CTRL_MULTI_LINE_TEST(Lines)
#if wxUSE_LOG
    wxTEXT_CTRL_MULTI_LINE_TEST(LogTextCtrl)
#endif // wxUSE_LOG
wxTEXT_CTRL_MULTI_LINE_TEST(LongText)
wxTEXT_CTRL_MULTI_LINE_TEST(PositionToCoords)
wxTEXT_CTRL_MULTI_LINE_TEST(PositionToCoordsRich)
wxTEXT_CTRL_MULTI_LINE_TEST(PositionToCoordsRich2)
wxTEXT_CTRL_MULTI_LINE_TEST(PositionToXYMultiLine)
wxTEXT_CTRL_MULTI_LINE_TEST(XYToPositionMultiLine)
#if wxUSE_RICHEDIT
    wxTEXT_CTRL_MULTI_LINE_TEST(PositionToXYMultiLineRich)
    wxTEXT_CTRL_MULTI_LINE_TEST(XYToPositionMultiLineRich)
    wxTEXT_CTRL_MULTI_LINE_TEST(PositionToXYMultiLineRich2)
    wxTEXT_CTRL_MULTI_LINE_TEST(XYToPositionMultiLineRich2)
#endif // wxUSE_RICHEDIT

// ----------------------------------------------------------------------------
// test initialization
// ----------------------------------------------------------------------------

void TextCtrlTestCase::CreateText(long extraStyles)
{
    const long style = m_style | extraStyles;
    const int h = (style & wxTE_MULTILINE) ? TEXT_HEIGHT : -1;
    m_dummySibling = make_unique<wxWindow>(wxTheApp->GetTopWindow(), wxID_ANY);
    m_text = make_unique<wxTextCtrl>(wxTheApp->GetTopWindow(), wxID_ANY, "",
                                     wxDefaultPosition, wxSize(400, h),
                                     style);
}

wxString TextCtrlTestCase::MakeLinePattern(int len)
{
    wxString pattern;
    pattern.reserve(len);
    for ( int i = 0; i < len; i++ )
        pattern += '0' + i % 10;

    return pattern;
}

// ----------------------------------------------------------------------------
// tests themselves
// ----------------------------------------------------------------------------

void TextCtrlTestCase::MultiLineReplace()
{
    m_text->SetValue("Hello replace\n"
                    "0123456789012");
    m_text->SetInsertionPoint(0);

    m_text->Replace(6, 13, "changed");

    CHECK(m_text->GetValue() == "Hello changed\n"
                         "0123456789012");
    CHECK(m_text->GetInsertionPoint() == 13);

    m_text->Replace(13, -1, "");
    CHECK(m_text->GetValue() == "Hello changed");
    CHECK(m_text->GetInsertionPoint() == 13);
}

void TextCtrlTestCase::ReadOnly()
{
#if wxUSE_UIACTIONSIMULATOR
    if ( !EnableUITests() )
        return;

    // we need a read only control for this test so recreate it
    CreateText(wxTE_READONLY);

    EventCounter updated(m_text.get(), wxEVT_TEXT);

    m_text->SetFocus();

    wxUIActionSimulator sim;
    sim.Text("abcdef");
    wxYield();

    CHECK(m_text->GetValue() == "");
    CHECK(updated.GetCount() == 0);

    // SetEditable() is supposed to override wxTE_READONLY
    m_text->SetEditable(true);

#if defined(__WXOSX__) || defined(__WXUNIVERSAL__)
    // a ready only text field might not have been focusable at all
    m_text->SetFocus();
#endif

    // We get spurious update under wxQt. get rid of it before doing
    // the next simulation.
    updated.Clear();

    sim.Text("abcdef");
    wxYield();

    CHECK(m_text->GetValue() == "abcdef");
    CHECK(updated.GetCount() == 6);
#endif
}

void TextCtrlTestCase::MaxLength()
{
#if wxUSE_UIACTIONSIMULATOR
    if ( !EnableUITests() )
        return;

    wxUIActionSimulator sim;

    if ( m_style == wxTE_MULTILINE )
    {
#if wxUSE_CLIPBOARD && \
        (defined(__WXMSW__) || defined(__WXGTK3__) || defined(__WXQT__))
        CreateText(wxTE_DONTWRAP);
        EventCounter maxlen(m_text.get(), wxEVT_TEXT_MAXLEN);

        m_text->SetMaxLength(250);

        auto clipboardContainsText = [](const wxString &text)
        {
            wxClipboardLocker lock;

            if ( !lock )
                return false;

            wxTextDataObject data;
            return wxTheClipboard->GetData(data) && data.GetText() == text;
        };

        auto setClipboardText = [&clipboardContainsText](const wxString &text)
        {
            REQUIRE(WaitFor("wxTextCtrl clipboard setup",
                            [&]()
                            {
                                wxClipboardLocker lock;

                                if ( !lock )
                                    return false;

                                wxTheClipboard->Clear();
                                return wxTheClipboard->SetData(
                                    new wxTextDataObject(text));
                            }));
            REQUIRE(WaitFor("wxTextCtrl clipboard update",
                            [&]() { return clipboardContainsText(text); }));
        };

        auto waitForPaste =
            [this](const char *what, const std::function<bool()> &pred)
        {
            const wxString valueBeforePaste = m_text->GetValue();
            REQUIRE(WaitFor(what,
                            [&]()
                            {
                                if ( pred() )
                                    return true;

                                if ( m_text->GetValue() == valueBeforePaste )
                                    m_text->Paste();

                                return pred();
                            }));
        };

        const wxString linePattern = MakeLinePattern();

        m_text->AppendText(linePattern);
        setClipboardText(linePattern);

        m_text->SetInsertionPointEnd();

        // Use Paste() directly instead of simulating Ctrl+V: this still uses
        // the native paste path, but avoids focus-dependent key delivery.
        m_text->WriteText("\n");
        waitForPaste("wxTextCtrl first paste",
                     [&]()
                     {
                         return m_text->GetNumberOfLines() == 2 &&
                                m_text->GetLineText(1) == linePattern;
                     });

        CHECK(maxlen.GetCount() == 0);

        m_text->SetInsertionPointEnd();

        m_text->WriteText("\n");
        wxYield();

        waitForPaste("wxTextCtrl max length update",
                     [&]()
                     {
                         if ( maxlen.GetCount() == 0 ||
                              m_text->GetNumberOfLines() != 3 )
                             return false;

                         const int lineLength = m_text->GetLineText(2).length();
                         return lineLength == 46 || lineLength == 48;
                     });

        CHECK(maxlen.GetCount() == 1); // Maximum length reached.
        maxlen.Clear();

        setClipboardText("7");
        const wxString valueBeforeRejectedPaste = m_text->GetValue();
        waitForPaste("wxTextCtrl rejected paste update",
                     [&]()
                     {
                         return maxlen.GetCount() != 0 &&
                                m_text->GetValue() == valueBeforeRejectedPaste;
                     });

        CHECK(maxlen.GetCount() == 1);
        maxlen.Clear();

        // Depending on the underlying system, the new line (NL) could be
        // LF, CR or CRLF, and as a consequence the length of the last line
        // should be 50 - 2*NL.

        CHECK(m_text->GetNumberOfLines() == 3);

        int lineLength = m_text->GetLineText(0).length(); // 1st line
        CHECK(lineLength == 100);

        lineLength = m_text->GetLineText(1).length(); // 2nd line
        CHECK(lineLength == 100);

        lineLength = m_text->GetLineText(2).length(); // 3rd line
        CHECK( (lineLength == 46 || lineLength == 48) );

        // Try to paste a long string into a shorter selection:

        // This test is about paste handling, so avoid depending on Copy().
        setClipboardText(linePattern.Left(20));
        m_text->SetSelection(15, 21); // selection is: 567890
        waitForPaste("wxTextCtrl selection paste update",
                     [&]()
                     {
                         if ( maxlen.GetCount() == 0 )
                             return false;

                         const auto line = m_text->GetLineText(0);
                         return line[15].GetValue() == '0' &&
                                line[20].GetValue() == '5' &&
                                line[21].GetValue() == '1';
                     });
        const auto line = m_text->GetLineText(0);
        CHECK( (line[15].GetValue() == '0' &&
                         line[20].GetValue() == '5' &&
                         line[21].GetValue() == '1') );
        CHECK(maxlen.GetCount() == 1);
        maxlen.Clear();

        // Now, despite the maximum length of 250 set above, adding additional
        // content to the control programmatically is still possible/allowed:
        m_text->AppendText(wxString::Format("\n%s", linePattern));
        CHECK(m_text->GetNumberOfLines() == 4);
        CHECK(maxlen.GetCount() == 0);
#endif // wxUSE_CLIPBOARD && (__WXMSW__ || __WXGTK3__ || __WXQT__)
    }
    else // !wxTE_MULTILINE
    {
#ifdef __WXQT__
    #if (QT_VERSION < QT_VERSION_CHECK(5, 12, 0))
        WARN("wxEVT_TEXT_MAXLEN event is only generated if Qt version is 5.12 or greater");
        return;
    #endif
#endif

        EventCounter updated(m_text.get(), wxEVT_TEXT);
        EventCounter maxlen(m_text.get(), wxEVT_TEXT_MAXLEN);

        m_text->SetMaxLength(10);
        m_text->SetFocus();
        wxYield();

        sim.Text("abcdef");
        wxYield();

        CHECK(maxlen.GetCount() == 0);

        sim.Text("ghij");
        wxYield();

        CHECK(maxlen.GetCount() == 0);
        CHECK(updated.GetCount() == 10);

        maxlen.Clear();
        updated.Clear();

        sim.Text("k");
        wxYield();

        CHECK(maxlen.GetCount() == 1);
        CHECK(updated.GetCount() == 0);

        maxlen.Clear();
        updated.Clear();

        m_text->SetMaxLength(0);

        sim.Text("k");
        wxYield();

        CHECK(maxlen.GetCount() == 0);
        CHECK(updated.GetCount() == 1);
    }
#endif
}

void TextCtrlTestCase::StreamInput()
{
#ifndef __WXOSX__
    {
        // Ensure we use decimal point and not a comma.
        wxCLocaleSetter setCLocale;

        *m_text.get() << "stringinput"
                << 10
                << 1000L
                << 3.14f
                << 2.71
                << 'a'
                << L'b';
    }

    CHECK(m_text->GetValue() == "stringinput1010003.142.71ab");

    m_text->SetValue("");

#if wxHAS_TEXT_WINDOW_STREAM

    std::ostream stream(m_text.get());

    // We don't test a wide character as this is not a wide stream
    stream << "stringinput"
           << 10
           << 1000L
           << 3.14f
           << 2.71
           << 'a';

    stream.flush();

    CHECK(m_text->GetValue() == "stringinput1010003.142.71a");

#endif // wxHAS_TEXT_WINDOW_STREAM
#endif // !__WXOSX__
}

void TextCtrlTestCase::Redirector()
{
#if wxHAS_TEXT_WINDOW_STREAM

    wxStreamToTextRedirector redirect(m_text.get());

    std::cout << "stringinput"
              << 10
              << 1000L
              << 3.14f
              << 2.71
              << 'a';

    CHECK(m_text->GetValue() == "stringinput1010003.142.71a");

#endif
}

void TextCtrlTestCase::HitTestSingleLine()
{
    m_text->ChangeValue("Hit me");

    // We don't know the size of the text borders, so we can't really do any
    // exact tests, just try to verify that the results are roughly as
    // expected.
    const wxSize sizeChar = m_text->GetTextExtent("X");
    const int yMid = sizeChar.y / 2;

    long pos = -1;

#ifdef __WXQT__
    // Although it works fine interactively, testing HitTest() is not
    // straightforward under wxQt: We have to call SetInsertionPoint()
    // explicitly with the position returned by HitTest() before we call
    // it a second time (in the test below) to get the correct result.
    auto SetCursorPositionHack = [&](int n)
    {
        m_text->HitTest(wxPoint(n*sizeChar.x, yMid), &pos);
        m_text->SetInsertionPoint(pos);
        wxYield();
    };
#else
    #define SetCursorPositionHack(n) // do nothing under the other ports
#endif

#ifdef __WXGTK__
    wxYield();
#endif

    // Hitting a point near the left side of the control should find one of the
    // first few characters under it.
    SECTION("Normal")
    {
        SetCursorPositionHack(2);
        REQUIRE( m_text->HitTest(wxPoint(2*sizeChar.x, yMid), &pos) == wxTE_HT_ON_TEXT );
        CHECK( pos >= 0 );
        CHECK( pos < 3 );
    }

    // Hitting a point well beyond the end of the text shouldn't find any valid
    // character.
    SECTION("Beyond")
    {
        SetCursorPositionHack(20);
        REQUIRE( m_text->HitTest(wxPoint(20*sizeChar.x, yMid), &pos) == wxTE_HT_BEYOND );
        CHECK( pos == m_text->GetLastPosition() );
    }

    // Making the control scroll, by ensuring that its contents is too long to
    // show inside its window, should change the hit test result for the same
    // position as used above.
    SECTION("Scrolled")
    {
        m_text->ChangeValue(wxString(200, 'X'));
        m_text->SetInsertionPointEnd();

    #if defined(__WXGTK__) || defined(__WXQT__)
        // wxGTK and wxQt must be given an opportunity to lay the text out.
        YieldForAWhile();
    #endif

        REQUIRE( m_text->HitTest(wxPoint(2*sizeChar.x, yMid), &pos) == wxTE_HT_ON_TEXT );
        CHECK( pos > 3 );

        // Using negative coordinates works even under Xvfb, so test at least
        // for this -- however this only works in wxGTK and wxQt, not wxMSW.
#if defined(__WXGTK__) || defined(__WXQT__)
        REQUIRE( m_text->HitTest(wxPoint(-2*sizeChar.x, yMid), &pos) == wxTE_HT_ON_TEXT );
        CHECK( pos > 3 );
#endif // __WXGTK__ || __WXQT__
    }
}

#if 0
void TextCtrlTestCase::ProcessEnter()
{
#if wxUSE_UIACTIONSIMULATOR
    wxTestableFrame* frame = wxStaticCast(wxTheApp->GetTopWindow(),
                                          wxTestableFrame);

    EventCounter count(m_text.get(), wxEVT_TEXT_ENTER);

    m_text->SetFocus();

    wxUIActionSimulator sim;
    sim.Char(WXK_RETURN);
    wxYield();

    CHECK(frame->GetEventCount(wxEVT_TEXT_ENTER) == 0);

    // we need a text control with wxTE_PROCESS_ENTER for this test
    CreateText(wxTE_PROCESS_ENTER);

    m_text->SetFocus();

    sim.Char(WXK_RETURN);
    wxYield();

    CHECK(frame->GetEventCount(wxEVT_TEXT_ENTER) == 1);
#endif
}
#endif

#ifdef wxHAS_TEXT_URL_TEST
void TextCtrlTestCase::Url()
{
    CreateText(wxTE_RICH | wxTE_AUTO_URL);

    m_text->AppendText("http://www.wxwidgets.org");

    YieldForAWhile();

    const long urlStart = 0;
    const long urlEnd = m_text->GetLastPosition();

    const wxPoint posStart = m_text->PositionToCoords(urlStart);
    const wxPoint posEnd = m_text->PositionToCoords(urlEnd);
    REQUIRE(posStart != wxDefaultPosition);
    REQUIRE(posEnd != wxDefaultPosition);

    const wxPoint urlPoint((posStart.x + posEnd.x) / 2,
                           posStart.y +
                               std::max(1, m_text->GetCharHeight() / 2));

    long hitPos = wxNOT_FOUND;
    REQUIRE(m_text->HitTest(urlPoint, &hitPos) == wxTE_HT_ON_TEXT);
    REQUIRE(hitPos >= urlStart);
    REQUIRE(hitPos < urlEnd);

    EventCounter url(m_text.get(), wxEVT_TEXT_URL);

    wxUIActionSimulator sim;
    REQUIRE(sim.MouseMove(m_text->ClientToScreen(urlPoint)));
    REQUIRE(sim.MouseClick());

    wxYield();

    CHECK(url.GetCount() >= 1);
}
#endif // wxHAS_TEXT_URL_TEST

void TextCtrlTestCase::Style()
{
#if !defined(__WXOSX__) && !defined(__WXQT__)
    // We need wxTE_RICH under windows for style support
    CreateText(wxTE_MULTILINE|wxTE_RICH);

    // Red text on a white background
    m_text->SetDefaultStyle(wxTextAttr(*wxRED, *wxWHITE));

    CHECK(*wxRED == m_text->GetDefaultStyle().GetTextColour());
    CHECK(*wxWHITE == m_text->GetDefaultStyle().GetBackgroundColour());

    m_text->AppendText("red on white ");

    // Red text on a grey background
    m_text->SetDefaultStyle(wxTextAttr(wxNullColour, *wxLIGHT_GREY));

    CHECK(*wxRED == m_text->GetDefaultStyle().GetTextColour());
    CHECK(*wxLIGHT_GREY == m_text->GetDefaultStyle().GetBackgroundColour());

    m_text->AppendText("red on grey ");

    // Blue text on a grey background
    m_text->SetDefaultStyle(wxTextAttr(*wxBLUE));


    CHECK(*wxBLUE == m_text->GetDefaultStyle().GetTextColour());
    CHECK(*wxLIGHT_GREY == m_text->GetDefaultStyle().GetBackgroundColour());

    m_text->AppendText("blue on grey");

    // Get getting the style at a specific location
    wxTextAttr style;

    // We have to check that styles are supported
    if ( !m_text->GetStyle(3, style) )
    {
        WARN("Retrieving text style not supported, skipping test.");
        return;
    }

    CHECK( style.GetTextColour() == *wxRED );
    CHECK( style.GetBackgroundColour() == *wxWHITE );

    // And then setting the style
    REQUIRE( m_text->SetStyle(15, 18, style) );

    REQUIRE( m_text->GetStyle(17, style) );
    CHECK( style.GetTextColour() == *wxRED );
    CHECK( style.GetBackgroundColour() == *wxWHITE );
#else
    WARN("Does not work under WxQt or OSX");
#endif
}

void TextCtrlTestCase::FontStyle()
{
    // We need wxTE_RICH under MSW and wxTE_MULTILINE under GTK for style
    // support so recreate the control with these styles.
    CreateText(wxTE_RICH);

    // Check that we get back the same font from GetStyle() after setting it
    // with SetDefaultStyle().
    wxFont fontIn(14,
                  wxFONTFAMILY_DEFAULT,
                  wxFONTSTYLE_NORMAL,
                  wxFONTWEIGHT_NORMAL);
    wxTextAttr attrIn;
    attrIn.SetFont(fontIn);
    if ( !m_text->SetDefaultStyle(attrIn) )
    {
        // Skip the test if the styles are not supported.
        return;
    }

    m_text->AppendText("Default font size 14");

    wxTextAttr attrOut;
    if ( !m_text->GetStyle(5, attrOut) )
    {
        WARN("Retrieving text style not supported, skipping test.");
        return;
    }

    CHECK( attrOut.HasFont() );

    wxFont fontOut = attrOut.GetFont();
#ifdef __WXMSW__
    // Under MSW we get back an encoding in the font even though we hadn't
    // specified it originally. It's not really a problem but we need this hack
    // to prevent the assert below from failing because of it.
    fontOut.SetEncoding(fontIn.GetEncoding());
#endif
    CHECK( fontOut == fontIn );


    // Also check the same for SetStyle().
    fontIn.SetPointSize(10);
    fontIn.SetWeight(wxFONTWEIGHT_BOLD);
    attrIn.SetFont(fontIn);
    m_text->SetStyle(0, 6, attrIn);

    m_text->GetStyle(4, attrOut);
    CHECK( attrOut.HasFont() );

    fontOut = attrOut.GetFont();
#ifdef __WXMSW__
    fontOut.SetEncoding(fontIn.GetEncoding());
#endif
    CHECK( fontOut == fontIn );
}

void TextCtrlTestCase::Lines()
{
    m_text->SetValue("line1\nline2\nlong long line 3");
    m_text->Refresh();
    m_text->Update();

    CHECK(m_text->GetNumberOfLines() == 3);
    CHECK(m_text->GetLineLength(0) == 5);
    CHECK(m_text->GetLineText(1) == "line2");
    CHECK(m_text->GetLineLength(2) == 16);

    m_text->AppendText("\n\nMore text on line 5");

    CHECK(m_text->GetNumberOfLines() == 5);
    CHECK(m_text->GetLineLength(3) == 0);
    CHECK(m_text->GetLineText(3) == "");

    // Verify that wrapped lines count as (at least) lines (but it can be more
    // if it's wrapped more than once).
    //
    // This currently works neither in wxGTK, wxUniv, nor wxOSX/Cocoa, see
    // #12366, where GetNumberOfLines() always returns the number of logical,
    // not physical, lines.
    m_text->AppendText("\n" + wxString(50, '1') + ' ' + wxString(50, '2'));
#if defined(__WXGTK__) || defined(__WXOSX_COCOA__) || defined(__WXUNIVERSAL__) || defined(__WXQT__)
    CHECK(m_text->GetNumberOfLines() == 6);
#else
    CHECK(m_text->GetNumberOfLines() > 6);
#endif
}

#if wxUSE_LOG
void TextCtrlTestCase::LogTextCtrl()
{
    CHECK(m_text->IsEmpty());

    wxLogTextCtrl* logtext = new wxLogTextCtrl(m_text.get());

    wxLog* old = wxLog::SetActiveTarget(logtext);

    logtext->LogText("text");

    delete wxLog::SetActiveTarget(old);

    CHECK(!m_text->IsEmpty());
}
#endif // wxUSE_LOG

void TextCtrlTestCase::LongText()
{
    CreateText(wxTE_MULTILINE|wxTE_DONTWRAP);

    const int numLines = 1000;
    int i;

    // Pattern for the line.
    const wxString linePattern = MakeLinePattern();

    wxString content;
    for (i = 0; i < numLines; i++)
    {
        content << wxString::Format(wxT("[%3d] %s\n"), i, linePattern);
    }

    // Fill the control.
    m_text->AppendText(content);

    // Check the content.
    for (i = 0; i < numLines; i++)
    {
        wxString pattern = wxString::Format(wxT("[%3d] %s"), i, linePattern);
        wxString line = m_text->GetLineText(i);
        CHECK( pattern == line );
    }
}

void TextCtrlTestCase::PositionToCoords()
{
    DoPositionToCoordsTestWithStyle(0);
}

void TextCtrlTestCase::PositionToCoordsRich()
{
    DoPositionToCoordsTestWithStyle(wxTE_RICH);
}

void TextCtrlTestCase::PositionToCoordsRich2()
{
    DoPositionToCoordsTestWithStyle(wxTE_RICH2);
}

void TextCtrlTestCase::DoPositionToCoordsTestWithStyle(long style)
{
    CreateText(style|wxTE_MULTILINE);

    // Asking for invalid index should fail.
    WX_ASSERT_FAILS_WITH_ASSERT( m_text->PositionToCoords(1) );

    // Getting position shouldn't return wxDefaultPosition except if the method
    // is not implemented at all in the current port.
    const wxPoint pos0 = m_text->PositionToCoords(0);
    if ( pos0 == wxDefaultPosition )
    {
#if defined(wxHAS_2CHAR_NEWLINES) || defined(__WXGTK__)
        FAIL( "PositionToCoords() unexpectedly failed." );
#endif
        return;
    }

    CHECK(pos0.x >= 0);
    CHECK(pos0.y >= 0);


    m_text->SetValue("Hello");
    wxYield(); // Let GTK layout the control correctly.

    // Position of non-first character should be positive.
    const long posHello4 = m_text->PositionToCoords(4).x;
    CHECK( posHello4 > 0 );

    // Asking for position beyond the last character should succeed and return
    // reasonable result.
    CHECK( m_text->PositionToCoords(5).x > posHello4 );

    // But asking for the next position should fail.
    WX_ASSERT_FAILS_WITH_ASSERT( m_text->PositionToCoords(6) );

    // Test getting the coordinates of the last character when it is in the
    // beginning of a new line to exercise MSW code which has specific logic
    // for it.
    m_text->AppendText("\n");
    const wxPoint posLast = m_text->PositionToCoords(m_text->GetLastPosition());
    CHECK( posLast.x == pos0.x );
    CHECK( posLast.y > 0 );


    // Add enough contents to the control to make sure it has a scrollbar.
    m_text->SetValue("First line" + wxString(50, '\n') + "Last line");
    m_text->SetInsertionPoint(0);
    wxYield(); // Let GTK layout the control correctly.

    // This shouldn't change anything for the first position coordinates.
    CHECK( m_text->PositionToCoords(0) == pos0 );

    // And the last one must be beyond the window boundary and so not be
    // visible -- but getting its coordinate should still work.
    CHECK(m_text->PositionToCoords(m_text->GetLastPosition()).y > TEXT_HEIGHT );


    // Now make it scroll to the end and check that the first position now has
    // negative offset as its above the visible part of the window while the
    // last position is in its bounds.
    m_text->SetInsertionPointEnd();

    const int pos = m_text->GetInsertionPoint();

    // wxGTK needs to yield here to update the text control.
#ifdef __WXGTK__
    WaitFor("wxTextCtrl update", [this, pos]() {
        return m_text->PositionToCoords(0).y != 0 &&
                m_text->PositionToCoords(pos).y <= TEXT_HEIGHT;
    }, 1000);
#endif // __WXGTK__

    wxPoint coords = m_text->PositionToCoords(0);
    INFO("First position coords = " << coords);
    CHECK( coords.y < 0 );

    coords = m_text->PositionToCoords(pos);
    INFO("Position is " << pos << ", coords = " << coords);
    CHECK( coords.y <= TEXT_HEIGHT );
}

void TextCtrlTestCase::PositionToXYMultiLine()
{
    DoPositionToXYMultiLine(0);
}

#if wxUSE_RICHEDIT
void TextCtrlTestCase::PositionToXYMultiLineRich()
{
    DoPositionToXYMultiLine(wxTE_RICH);
}

void TextCtrlTestCase::PositionToXYMultiLineRich2()
{
    DoPositionToXYMultiLine(wxTE_RICH2);
}
#endif // wxUSE_RICHEDIT

void TextCtrlTestCase::DoPositionToXYMultiLine(long style)
{
    CreateText(style|wxTE_MULTILINE|wxTE_DONTWRAP);

#ifdef wxHAS_2CHAR_NEWLINES
    const bool isRichEdit = (style & (wxTE_RICH | wxTE_RICH2)) != 0;
#endif

    typedef struct { long x, y; } XYPos;
    bool ok;
    wxString text;

    // empty field
    m_text->Clear();
    const long numChars_0 = 0;
    wxASSERT(numChars_0 == text.length());
    XYPos coords_0[numChars_0+1] =
        { { 0, 0 } };

    CHECK( m_text->GetLastPosition() == numChars_0 );
    for ( long i = 0; i < (long)WXSIZEOF(coords_0); i++ )
    {
        long x, y;
        ok = m_text->PositionToXY(i, &x, &y);
        CHECK( ok == true );
        CHECK( x == coords_0[i].x );
        CHECK( y == coords_0[i].y );
    }
    ok = m_text->PositionToXY(WXSIZEOF(coords_0), nullptr, nullptr);
    CHECK( ok == false );

    // one line
    text = wxS("1234");
    m_text->SetValue(text);
    const long numChars_1 = 4;
    wxASSERT( numChars_1 == text.length() );
    XYPos coords_1[numChars_1+1] =
        { { 0, 0 }, { 1, 0 }, { 2, 0}, { 3, 0 }, { 4, 0 } };

    CHECK( m_text->GetLastPosition() == numChars_1 );
    for ( long i = 0; i < (long)WXSIZEOF(coords_1); i++ )
    {
        long x, y;
        ok = m_text->PositionToXY(i, &x, &y);
        CHECK( ok == true );
        CHECK( x == coords_1[i].x );
        CHECK( y == coords_1[i].y );
    }
    ok = m_text->PositionToXY(WXSIZEOF(coords_1), nullptr, nullptr);
    CHECK( ok == false );

    // few lines
    text = wxS("123\nab\nX");
    m_text->SetValue(text);

#ifdef wxHAS_2CHAR_NEWLINES
    // Take into account that every new line mark occupies
    // two characters, not one.
    const long numChars_msw_2 = 8 + 2;
    // Note: Two new line characters refer to the same X-Y position.
    XYPos coords_2_msw[numChars_msw_2 + 1] =
        { { 0, 0 },{ 1, 0 },{ 2, 0 },{ 3, 0 },{ 3, 0 },
          { 0, 1 },{ 1, 1 },{ 2, 1 },{ 2, 1 },
          { 0, 2 },{ 1, 2 } };
#endif // WXMSW

    const long numChars_2 = 8;
    wxASSERT(numChars_2 == text.length());
    XYPos coords_2[numChars_2 + 1] =
        { { 0, 0 }, { 1, 0 }, { 2, 0 }, { 3, 0 },
          { 0, 1 }, { 1, 1 }, { 2, 1 },
          { 0, 2 }, { 1, 2 } };

    const long &ref_numChars_2 =
#ifdef wxHAS_2CHAR_NEWLINES
        isRichEdit ? numChars_2 : numChars_msw_2;
#else
        numChars_2;
#endif

    XYPos *ref_coords_2 =
#ifdef wxHAS_2CHAR_NEWLINES
        isRichEdit ? coords_2 : coords_2_msw;
#else
        coords_2;
#endif

    CHECK( m_text->GetLastPosition() == ref_numChars_2 );
    for ( long i = 0; i < ref_numChars_2+1; i++ )
    {
        long x, y;
        ok = m_text->PositionToXY(i, &x, &y);
        CHECK( ok == true );
        CHECK( x == ref_coords_2[i].x );
        CHECK( y == ref_coords_2[i].y );
    }
    ok = m_text->PositionToXY(ref_numChars_2 + 1, nullptr, nullptr);
    CHECK( ok == false );

    // only empty lines
    text = wxS("\n\n\n");
    m_text->SetValue(text);

#ifdef wxHAS_2CHAR_NEWLINES
    // Take into account that every new line mark occupies
    // two characters, not one.
    const long numChars_msw_3 = 3 + 3;
    // Note: Two new line characters refer to the same X-Y position.
    XYPos coords_3_msw[numChars_msw_3 + 1] =
        { { 0, 0 },{ 0, 0 },
          { 0, 1 },{ 0, 1 },
          { 0, 2 },{ 0, 2 },
          { 0, 3 } };
#endif // WXMSW

    const long numChars_3 = 3;
    wxASSERT(numChars_3 == text.length());
    XYPos coords_3[numChars_3+1] =
        { { 0, 0 },
          { 0, 1 },
          { 0, 2 },
          { 0, 3 } };

    const long &ref_numChars_3 =
#ifdef wxHAS_2CHAR_NEWLINES
        isRichEdit ? numChars_3 : numChars_msw_3;
#else
        numChars_3;
#endif

    XYPos *ref_coords_3 =
#ifdef wxHAS_2CHAR_NEWLINES
        isRichEdit ? coords_3 : coords_3_msw;
#else
        coords_3;
#endif

    CHECK( m_text->GetLastPosition() == ref_numChars_3 );
    for ( long i = 0; i < ref_numChars_3+1; i++ )
    {
        long x, y;
        ok = m_text->PositionToXY(i, &x, &y);
        CHECK( ok == true );
        CHECK( x == ref_coords_3[i].x );
        CHECK( y == ref_coords_3[i].y );
    }
    ok = m_text->PositionToXY(ref_numChars_3 + 1, nullptr, nullptr);
    CHECK( ok == false );

    // mixed empty/non-empty lines
    text = wxS("123\na\n\nX\n\n");
    m_text->SetValue(text);

#ifdef wxHAS_2CHAR_NEWLINES
    // Take into account that every new line mark occupies
    // two characters, not one.
    const long numChars_msw_4 = 10 + 5;
    // Note: Two new line characters refer to the same X-Y position.
    XYPos coords_4_msw[numChars_msw_4 + 1] =
        { { 0, 0 },{ 1, 0 },{ 2, 0 },{ 3, 0 },{ 3, 0 },
          { 0, 1 },{ 1, 1 },{ 1, 1 },
          { 0, 2 },{ 0, 2 },
          { 0, 3 },{ 1, 3 },{ 1, 3 },
          { 0, 4 },{ 0, 4 },
          { 0, 5 } };
#endif // WXMSW

    const long numChars_4 = 10;
    wxASSERT(numChars_4 == text.length());
    XYPos coords_4[numChars_4+1] =
        { { 0, 0 }, { 1, 0 }, { 2, 0 }, { 3, 0 },
          { 0, 1 }, { 1, 1 },
          { 0, 2 },
          { 0, 3 }, { 1, 3 },
          { 0, 4 },
          { 0, 5 } };

    const long &ref_numChars_4 =
#ifdef wxHAS_2CHAR_NEWLINES
        isRichEdit ? numChars_4 : numChars_msw_4;
#else
        numChars_4;
#endif

    XYPos *ref_coords_4 =
#ifdef wxHAS_2CHAR_NEWLINES
        isRichEdit ? coords_4 : coords_4_msw;
#else
        coords_4;
#endif

    CHECK( m_text->GetLastPosition() == ref_numChars_4 );
    for ( long i = 0; i < ref_numChars_4+1; i++ )
    {
        long x, y;
        ok = m_text->PositionToXY(i, &x, &y);
        CHECK( ok == true );
        CHECK( x == ref_coords_4[i].x );
        CHECK( y == ref_coords_4[i].y );
    }
    ok = m_text->PositionToXY(ref_numChars_4 + 1, nullptr, nullptr);
    CHECK( ok == false );
}

void TextCtrlTestCase::XYToPositionMultiLine()
{
    DoXYToPositionMultiLine(0);
}

#if wxUSE_RICHEDIT
void TextCtrlTestCase::XYToPositionMultiLineRich()
{
    DoXYToPositionMultiLine(wxTE_RICH);
}

void TextCtrlTestCase::XYToPositionMultiLineRich2()
{
    DoXYToPositionMultiLine(wxTE_RICH2);
}
#endif // wxUSE_RICHEDIT

void TextCtrlTestCase::DoXYToPositionMultiLine(long style)
{
    CreateText(style|wxTE_MULTILINE|wxTE_DONTWRAP);

#ifdef wxHAS_2CHAR_NEWLINES
    const bool isRichEdit = (style & (wxTE_RICH | wxTE_RICH2)) != 0;
#endif

    wxString text;
    // empty field
    m_text->Clear();
    const long maxLineLength_0 = 0+1;
    const long numLines_0 = 1;
    CHECK( m_text->GetNumberOfLines() == numLines_0 );
    long pos_0[numLines_0+1][maxLineLength_0+1] =
        { {  0, -1 },
          { -1, -1 } };
    for ( long y = 0; y < numLines_0+1; y++ )
        for( long x = 0; x < maxLineLength_0+1; x++ )
        {
            long p = m_text->XYToPosition(x, y);
            INFO("x=" << x << ", y=" << y);
            CHECK( p == pos_0[y][x] );
        }

    // one line
    text = wxS("1234");
    m_text->SetValue(text);
    const long maxLineLength_1 = 4+1;
    const long numLines_1 = 1;
    CHECK( m_text->GetNumberOfLines() == numLines_1 );
    long pos_1[numLines_1+1][maxLineLength_1+1] =
        { {  0,  1,  2,  3,  4, -1 },
          { -1, -1, -1, -1, -1, -1 } };
    for ( long y = 0; y < numLines_1+1; y++ )
        for( long x = 0; x < maxLineLength_1+1; x++ )
        {
            long p = m_text->XYToPosition(x, y);
            INFO("x=" << x << ", y=" << y);
            CHECK( p == pos_1[y][x] );
        }

    // few lines
    text = wxS("123\nab\nX");
    m_text->SetValue(text);
    const long maxLineLength_2 = 4;
    const long numLines_2 = 3;
    CHECK( m_text->GetNumberOfLines() == numLines_2 );
#ifdef wxHAS_2CHAR_NEWLINES
    // Note: New lines are occupied by two characters.
    long pos_2_msw[numLines_2 + 1][maxLineLength_2 + 1] =
        { {  0,  1,  2,  3, -1 },   // New line occupies positions 3, 4
          {  5,  6,  7, -1, -1 },   // New line occupies positions 7, 8
          {  9, 10, -1, -1, -1 },
          { -1, -1, -1, -1, -1 } };
#endif // WXMSW
    long pos_2[numLines_2+1][maxLineLength_2+1] =
        { {  0,  1,  2,  3, -1 },
          {  4,  5,  6, -1, -1 },
          {  7,  8, -1, -1, -1 },
          { -1, -1, -1, -1, -1 } };

    long (&ref_pos_2)[numLines_2 + 1][maxLineLength_2 + 1] =
#ifdef wxHAS_2CHAR_NEWLINES
        isRichEdit ? pos_2 : pos_2_msw;
#else
        pos_2;
#endif

    for ( long y = 0; y < numLines_2+1; y++ )
        for( long x = 0; x < maxLineLength_2+1; x++ )
        {
            long p = m_text->XYToPosition(x, y);
            INFO("x=" << x << ", y=" << y);
            CHECK( p == ref_pos_2[y][x] );
        }

    // only empty lines
    text = wxS("\n\n\n");
    m_text->SetValue(text);
    const long maxLineLength_3 = 1;
    const long numLines_3 = 4;
    CHECK( m_text->GetNumberOfLines() == numLines_3 );
#ifdef wxHAS_2CHAR_NEWLINES
    // Note: New lines are occupied by two characters.
    long pos_3_msw[numLines_3 + 1][maxLineLength_3 + 1] =
        { {  0, -1 },    // New line occupies positions 0, 1
          {  2, -1 },    // New line occupies positions 2, 3
          {  4, -1 },    // New line occupies positions 4, 5
          {  6, -1 },
          { -1, -1 } };
#endif // WXMSW
    long pos_3[numLines_3+1][maxLineLength_3+1] =
        { {  0, -1 },
          {  1, -1 },
          {  2, -1 },
          {  3, -1 },
          { -1, -1 } };

    long (&ref_pos_3)[numLines_3 + 1][maxLineLength_3 + 1] =
#ifdef wxHAS_2CHAR_NEWLINES
        isRichEdit ? pos_3 : pos_3_msw;
#else
        pos_3;
#endif

    for ( long y = 0; y < numLines_3+1; y++ )
        for( long x = 0; x < maxLineLength_3+1; x++ )
        {
            long p = m_text->XYToPosition(x, y);
            INFO("x=" << x << ", y=" << y);
            CHECK( p == ref_pos_3[y][x] );
        }

    // mixed empty/non-empty lines
    text = wxS("123\na\n\nX\n\n");
    m_text->SetValue(text);
    const long maxLineLength_4 = 4;
    const long numLines_4 = 6;
    CHECK( m_text->GetNumberOfLines() == numLines_4 );
#ifdef wxHAS_2CHAR_NEWLINES
    // Note: New lines are occupied by two characters.
    long pos_4_msw[numLines_4 + 1][maxLineLength_4 + 1] =
        { {  0,  1,  2,  3, -1 },    // New line occupies positions 3, 4
          {  5,  6, -1, -1, -1 },    // New line occupies positions 6, 7
          {  8, -1, -1, -1, -1 },    // New line occupies positions 8, 9
          { 10, 11, -1, -1, -1 },    // New line occupies positions 11, 12
          { 13, -1, -1, -1, -1 },    // New line occupies positions 13, 14
          { 15, -1, -1, -1, -1 },
          { -1, -1, -1, -1, -1 } };
#endif // WXMSW
    long pos_4[numLines_4+1][maxLineLength_4+1] =
        { {  0,  1,  2,  3, -1 },
          {  4,  5, -1, -1, -1 },
          {  6, -1, -1, -1, -1 },
          {  7,  8, -1, -1, -1 },
          {  9, -1, -1, -1, -1 },
          { 10, -1, -1, -1, -1 },
          { -1, -1, -1, -1, -1 } };

    long (&ref_pos_4)[numLines_4 + 1][maxLineLength_4 + 1] =
#ifdef wxHAS_2CHAR_NEWLINES
        isRichEdit ? pos_4 : pos_4_msw;
#else
        pos_4;
#endif

    for ( long y = 0; y < numLines_4+1; y++ )
        for( long x = 0; x < maxLineLength_4+1; x++ )
        {
            long p = m_text->XYToPosition(x, y);
            INFO("x=" << x << ", y=" << y);
            CHECK( p == ref_pos_4[y][x] );
        }
}

void TextCtrlTestCase::PositionToXYSingleLine()
{
    CreateText(wxTE_DONTWRAP);

    bool ok;
    wxString text;
    // empty field
    m_text->Clear();
    const long numChars_0 = 0;
    CHECK( m_text->GetLastPosition() == numChars_0 );
    for ( long i = 0; i <= numChars_0; i++ )
    {
        long x0, y0;
        ok = m_text->PositionToXY(i, &x0, &y0);
        CHECK( ok == true );
        CHECK( x0 == i );
        CHECK( y0 == 0 );
    }
    ok = m_text->PositionToXY(numChars_0+1, nullptr, nullptr);
    CHECK( ok == false );

    // pure one line
    text = wxS("1234");
    m_text->SetValue(text);
    const long numChars_1 = text.length();
    CHECK( m_text->GetLastPosition() == numChars_1 );
    for ( long i = 0; i <= numChars_1; i++ )
    {
        long x1, y1;
        ok = m_text->PositionToXY(i, &x1, &y1);
        CHECK( ok == true );
        CHECK( x1 == i );
        CHECK( y1 == 0 );
    }
    ok = m_text->PositionToXY(numChars_1+1, nullptr, nullptr);
    CHECK( ok == false );

    // with new line characters
    text = wxS("123\nab\nX");
    m_text->SetValue(text);
    const long numChars_2 = text.length();
    CHECK( m_text->GetLastPosition() == numChars_2 );
    for ( long i = 0; i <= numChars_2; i++ )
    {
        long x2, y2;
        ok = m_text->PositionToXY(i, &x2, &y2);
        CHECK( ok == true );
        CHECK( x2 == i );
        CHECK( y2 == 0 );
    }
    ok = m_text->PositionToXY(numChars_2+1, nullptr, nullptr);
    CHECK( ok == false );
}

void TextCtrlTestCase::XYToPositionSingleLine()
{
    CreateText(wxTE_DONTWRAP);

    wxString text;
    // empty field
    m_text->Clear();
    CHECK( m_text->GetNumberOfLines() == 1 );
    for( long x = 0; x < m_text->GetLastPosition()+2; x++ )
    {
        long p0 = m_text->XYToPosition(x, 0);
        if ( x <= m_text->GetLastPosition() )
            CHECK( p0 == x );
        else
            CHECK( p0 == -1 );

        p0 = m_text->XYToPosition(x, 1);
        CHECK( p0 == -1 );
    }

    // pure one line
    text = wxS("1234");
    m_text->SetValue(text);
    CHECK( m_text->GetNumberOfLines() == 1 );
    for( long x = 0; x < m_text->GetLastPosition()+2; x++ )
    {
        long p1 = m_text->XYToPosition(x, 0);
        if ( x <= m_text->GetLastPosition() )
            CHECK( p1 == x );
        else
            CHECK( p1 == -1 );

        p1 = m_text->XYToPosition(x, 1);
        CHECK( p1 == -1 );
    }

    // with new line characters
    text = wxS("123\nab\nX");
    m_text->SetValue(text);
    CHECK( m_text->GetNumberOfLines() == 1 );
    for( long x = 0; x < m_text->GetLastPosition()+2; x++ )
    {
        long p2 = m_text->XYToPosition(x, 0);
        if ( x <= m_text->GetLastPosition() )
            CHECK( p2 == x );
        else
            CHECK( p2 == -1 );

        p2 = m_text->XYToPosition(x, 1);
        CHECK( p2 == -1 );
    }
}

TEST_CASE("wxTextCtrl::ProcessEnter", "[wxTextCtrl][enter]")
{
    class TextCtrlCreator : public TextLikeControlCreator
    {
    public:
        explicit TextCtrlCreator(int styleToAdd = 0)
            : m_styleToAdd(styleToAdd)
        {
        }

        virtual wxControl* Create(wxWindow* parent, int style) const override
        {
            return new wxTextCtrl(parent, wxID_ANY, wxString(),
                                  wxDefaultPosition, wxDefaultSize,
                                  style | m_styleToAdd);
        }

        virtual TextLikeControlCreator* CloneAsMultiLine() const override
        { return new TextCtrlCreator(wxTE_MULTILINE); }

    private:
        int m_styleToAdd;
    };

    TestProcessEnter(TextCtrlCreator());
}

TEST_CASE("wxTextCtrl::GetBestSize", "[wxTextCtrl][best-size]")
{
    struct GetBestSizeFor
    {
        wxSize operator()(const wxString& text) const
        {
            auto t = make_unique<wxTextCtrl>(wxTheApp->GetTopWindow(),
                                             wxID_ANY, text,
                                             wxDefaultPosition, wxDefaultSize,
                                             wxTE_MULTILINE);
            return t->GetBestSize();
        }
    } getBestSizeFor;

    wxString s;
    const wxSize sizeEmpty = getBestSizeFor(s);

    // Empty control should have some reasonable vertical size.
    CHECK( sizeEmpty.y > 0 );

    s += "1\n2\n3\n4\n5\n";
    const wxSize sizeMedium = getBestSizeFor(s);

    s += "6\n7\n8\n9\n10\n";
    const wxSize sizeLong = getBestSizeFor(s);

    s += s;
    s += s;
    s += s;
    const wxSize sizeVeryLong = getBestSizeFor(s);

    // Control with a few lines of text in it should be taller.
    CHECK( sizeMedium.y > sizeEmpty.y );

    // And a control with many lines in it should be even more so.
    CHECK( sizeLong.y > sizeMedium.y );

    // However there is a cutoff at 10 lines currently, so anything longer than
    // that should still have the same best size.
    CHECK( sizeVeryLong.y == sizeLong.y );
}

#if wxUSE_CLIPBOARD

TEST_CASE("wxTextCtrl::LongPaste", "[wxTextCtrl][clipboard][paste]")
{
    long style = 0;

    SECTION("Plain")
    {
        style = wxTE_MULTILINE;
    }

    // wxTE_RICH[2] style only makes any different under MSW, so don't bother
    // testing it under the other platforms.
#ifdef __WXMSW__
    SECTION("Rich")
    {
        style = wxTE_MULTILINE | wxTE_RICH;
    }

    SECTION("Rich v2")
    {
        style = wxTE_MULTILINE | wxTE_RICH2;
    }
#endif // __WXMSW__

    if ( !style )
    {
        // This can happen when explicitly selecting just a single section to
        // execute -- this code still runs even if the corresponding section is
        // skipped, so we have to explicitly skip it too in this case.
        return;
    }

    auto text = make_unique<wxTextCtrl>(wxTheApp->GetTopWindow(), wxID_ANY,
                                        wxString(), wxDefaultPosition,
                                        wxDefaultSize, style);

    // This could actually be much higher, but it makes the test proportionally
    // slower, so use a relatively small (but still requiring more space than
    // the default maximum length under MSW) number here.
    const int NUM_LINES = 10000;

    {
        wxClipboardLocker lock;

        // Check this explicitly because if we failed to open the clipboard,
        // e.g. because another application is using it, nothing would be
        // pasted below and the test would fail in a rather confusing way.
        REQUIRE( wxTheClipboard->IsOpened() );

        // Build a longish string.
        wxString s;
        s.reserve(NUM_LINES*5 + 10);
        for ( int n = 0; n < NUM_LINES; ++n )
        {
            s += wxString::Format("%04d\n", n);
        }

        s += "THE END";

        REQUIRE( wxTheClipboard->AddData(new wxTextDataObject(s)) );
    }

    // Similarly, check that the text really is on the clipboard before trying
    // to paste it (note that only one of the formats may be available under
    // some platforms, so accept either of them).
    REQUIRE( (wxTheClipboard->IsSupported(wxDF_TEXT) ||
                wxTheClipboard->IsSupported(wxDF_UNICODETEXT)) );

    text->ChangeValue("THE BEGINNING\n");
    text->SetInsertionPointEnd();
    text->Paste();

    const int numLines = text->GetNumberOfLines();

    CHECK( numLines == NUM_LINES + 2 );
    CHECK( text->GetLineText(numLines - 1) == "THE END" );
}

#endif // wxUSE_CLIPBOARD

TEST_CASE("wxTextCtrl::EventsOnCreate", "[wxTextCtrl][event]")
{
    wxWindow* const parent = wxTheApp->GetTopWindow();

    EventCounter updated(parent, wxEVT_TEXT);

    auto text = make_unique<wxTextCtrl>(parent, wxID_ANY, "Hello");

    // Creating the control shouldn't result in any wxEVT_TEXT events.
    CHECK( updated.GetCount() == 0 );

    // Check that modifying using SetValue() it does generate the event, just
    // to verify that this test works (there are more detailed tests for this
    // in TextEntryTestCase::TextChangeEvents()).
    text->SetValue("Bye");
    CHECK( updated.GetCount() == 1 );
}

TEST_CASE("wxTextCtrl::SetValueWhileFrozen", "[wxTextCtrl][freeze]")
{
    auto text = make_unique<wxTextCtrl>(wxTheApp->GetTopWindow(), wxID_ANY,
                                        "", wxDefaultPosition, wxDefaultSize,
                                        wxTE_MULTILINE);

    text->SetValue("line one\nline two");
    text->SetInsertionPointEnd();

    // Modifying the control while frozen used to result in a crash in wxGTK
    // when the selection was changed after thawing, see #27324.
    text->Freeze();
    text->SetValue("abc");
    text->Thaw();

    text->SelectAll();

    long from = -1,
         to = -1;
    text->GetSelection(&from, &to);
    CHECK( from == 0 );
    CHECK( to == 3 );
}

#ifdef __WXMSW__
TEST_CASE("wxTextCtrl::EnableFocusFromKeyboard", "[wxTextCtrl][focus]")
{
    auto text = make_unique<wxTextCtrl>(wxTheApp->GetTopWindow(), wxID_ANY,
                                        "Hello", wxDefaultPosition,
                                        wxDefaultSize, wxTE_READONLY);

    CHECK( !text->AcceptsFocusFromKeyboard() );

    text->EnableFocusFromKeyboard();
    CHECK( text->AcceptsFocusFromKeyboard() );
}
#endif // __WXMSW__

#ifdef __WXGTK3__
TEST_CASE("wxTextCtrl::GTKSetPangoMarkup", "[wxTextCtrl][pango]")
{
    wxWindow* const parent = wxTheApp->GetTopWindow();

    auto text = make_unique<wxTextCtrl>(parent, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxTE_MULTILINE);
    text->SetValue("Bogus content to be replaced");
    text->GTKSetPangoMarkup(R"(Welcome to <span background="#D3D3D3" strikethrough="true">wxWidgets</span> 3.3!)");

    CHECK(text->GetValue() == wxString("Welcome to wxWidgets 3.3!"));
}
#endif

#ifdef __WXOSX__
TEST_CASE("wxTextCtrl::Get/SetRTFValue", "[wxTextCtrl][rtf]")
{
    wxWindow* const parent = wxTheApp->GetTopWindow();

    auto text = make_unique<wxTextCtrl>(parent, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxTE_RICH2 | wxTE_MULTILINE);

    text->SetRTFValue(R"({\rtf1\ansi\ansicpg1252\deff0\nouicompat\deflang1033{\fonttbl{\f0\fnil\fcharset0 Calibri;}}
{\colortbl ;\red192\green80\blue77;}
{\*\generator Riched20 10.0.22621}\viewkind4\uc1
 \pard\sa200\sl276\slmult1\b\i\f0\fs22\lang9 wxWidg\'e9ts \cf1\i0 3.3\cf0\b0\par
})");
    // test getting the main text, including an extended ASCII character
    wxString result = text->GetValue();
    CHECK(result.find(L"wxWidgéts") != wxString::npos);
    CHECK(result.find(L"3.3") != wxString::npos);

    result = text->GetRTFValue();
    // 'é' will be encoded, just see if parts of the content are in there
    CHECK(result.find(L"wxWidg") != wxString::npos);
    CHECK(result.find(L"3.3") != wxString::npos);
}
#endif

// SearchText() is not implemented in wxGTK2.
#if !defined(__WXGTK__) || defined(__WXGTK3__)
TEST_CASE("wxTextCtrl::SearchText", "[wxTextCtrl][search]")
{
    wxWindow* const parent = wxTheApp->GetTopWindow();

    auto text = make_unique<wxTextCtrl>(parent, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxTE_RICH2 | wxTE_MULTILINE);

    text->SetValue(R"(Allows more than 30Kb of text
(on all Windows versions)
and a very very long line to test wxHSCROLL style

And here is a link in quotation marks to test wxTE_AUTO_URL: "http://www.wxwidgets.org"

First 10 characters should be in red
Next 10 characters should be in blue
Next 10 characters should be normal
And the next 10 characters should be green and italic
This text should be cyan on blue
And this should be in blue and the text you type should be in blue as well.

And there is a mispeled word)");

    text->SetSelection(0, 0);
    auto results = text->SearchText(wxTextSearch(L"IMnotHERE!").SearchDirection(wxTextSearch::Direction::Down));
    CHECK_FALSE(results);

    results = text->SearchText(wxTextSearch(L"window").SearchDirection(wxTextSearch::Direction::Down).MatchCase());
    CHECK_FALSE(results); // case is different

    // ignore case
    results = text->SearchText(wxTextSearch(L"window").SearchDirection(wxTextSearch::Direction::Down).MatchCase(false));
    CHECK(results);
    CHECK(results.m_start == 38);
    CHECK(results.m_end == 44);

    results = text->SearchText(wxTextSearch(L"Window").SearchDirection(wxTextSearch::Direction::Down).MatchCase());
    CHECK(results);
    CHECK(results.m_start == 38);
    CHECK(results.m_end == 44);

    results = text->SearchText(wxTextSearch(L"Window").SearchDirection(wxTextSearch::Direction::Down).MatchCase().MatchWholeWord());
    CHECK_FALSE(results); // whole word fails

    results = text->SearchText(wxTextSearch(L"Windows").SearchDirection(wxTextSearch::Direction::Down).MatchCase().MatchWholeWord());
    CHECK(results);
    CHECK(results.m_start == 38);
    CHECK(results.m_end == 45);


    results = text->SearchText(wxTextSearch(L"very").SearchDirection(wxTextSearch::Direction::Down).MatchCase().MatchWholeWord());
    CHECK(results);
    CHECK(results.m_start == 62);
    CHECK(results.m_end == 66);

    // will find the same match
    results = text->SearchText(wxTextSearch(L"very").SearchDirection(wxTextSearch::Direction::Down).MatchCase().MatchWholeWord().Start(results.m_start));
    CHECK(results);
    CHECK(results.m_start == 62);
    CHECK(results.m_end == 66);

    // goes to next match
    results = text->SearchText(wxTextSearch(L"very").SearchDirection(wxTextSearch::Direction::Down).MatchCase().MatchWholeWord().Start(results.m_start + 1));
    CHECK(results);
    CHECK(results.m_start == 67);
    CHECK(results.m_end == 71);

    // no more matches going down
    results = text->SearchText(wxTextSearch(L"very").SearchDirection(wxTextSearch::Direction::Down).MatchCase().MatchWholeWord().Start(results.m_start + 1));
    CHECK_FALSE(results);

    // bad start position
    results = text->SearchText(wxTextSearch(L"very").SearchDirection(wxTextSearch::Direction::Down).MatchCase().MatchWholeWord().Start(2000));
    CHECK_FALSE(results); // started past the length of the control

    // go up from the end
    results = text->SearchText(wxTextSearch(L"very").SearchDirection(wxTextSearch::Direction::Up).MatchCase().MatchWholeWord());
    CHECK(results);
    CHECK(results.m_start == 67);
    CHECK(results.m_end == 71);

    results = text->SearchText(wxTextSearch(L"very").SearchDirection(wxTextSearch::Direction::Up).MatchCase().MatchWholeWord().Start(results.m_start));
    CHECK(results);
    CHECK(results.m_start == 62);
    CHECK(results.m_end == 66);

    // no more going up
    results = text->SearchText(wxTextSearch(L"very").SearchDirection(wxTextSearch::Direction::Up).MatchCase().MatchWholeWord().Start(results.m_start));
    CHECK_FALSE(results);

    // phrase
    results = text->SearchText(wxTextSearch(L"Next 10 characters").SearchDirection(wxTextSearch::Direction::Down).MatchCase().MatchWholeWord());
    CHECK(results);
    CHECK(results.m_start == 233);
    CHECK(results.m_end == 251);

    // Edge cases
    // last word
    results = text->SearchText(wxTextSearch(L"word").SearchDirection(wxTextSearch::Direction::Up).MatchCase().MatchWholeWord());
    CHECK(results);
    CHECK(results.m_start == 494);
    CHECK(results.m_end == 498);

    // first word
    results = text->SearchText(wxTextSearch(L"Allows").SearchDirection(wxTextSearch::Direction::Down).MatchCase().MatchWholeWord());
    CHECK(results);
    CHECK(results.m_start == 0);
    CHECK(results.m_end == 6);
}
#endif // !__WXGTK2__

TEST_CASE("wxTextCtrl::InitialCanUndo", "[wxTextCtrl][undo]")
{
    long style = 0;

    SECTION("Plain") { }
    SECTION("With wxTE_MULTILINE") { style = wxTE_MULTILINE; }

    SECTION("Rich") { style = wxTE_RICH; }
    SECTION("Rich with wxTE_MULTILINE") { style = wxTE_RICH | wxTE_MULTILINE; }

#ifndef __MINGW32_TOOLCHAIN__
    // We can't call ITextDocument::Undo() in wxMSW code when using
    // MinGW32, so this test would always fail with it.
    SECTION("Rich v2") { style = wxTE_RICH2; }
    SECTION("Rich v2 with wxTE_MULTILINE") { style = wxTE_RICH2 | wxTE_MULTILINE; }
#endif // __MINGW32_TOOLCHAIN__

    if ( !style )
    {
        // This can happen when explicitly selecting just a single section to
        // execute -- this code still runs even if the corresponding section is
        // skipped, so we have to explicitly skip it too in this case.
        return;
    }

    INFO("wxTextCtrl with style " << style);

    wxWindow* const parent = wxTheApp->GetTopWindow();
    auto text = make_unique<wxTextCtrl>(parent, wxID_ANY, "",
                                        wxDefaultPosition,
                                        wxDefaultSize,
                                        style);

    CHECK( !text->CanUndo() );
}

// This test would always fail with MinGW-32 for the same reason as described
// above.
#ifndef __MINGW32_TOOLCHAIN__

TEST_CASE("wxTextCtrl::EmptyUndoBuffer", "[wxTextCtrl][undo]")
{
    // Wine added implementation of ITextDocument::Undo() used by our
    // EmptyUndoBuffer() in 7.13, see upstream commit ded822777457.
    wxVersionInfo wineVer;
    if ( wxIsRunningUnderWine(&wineVer) && !wineVer.AtLeast(7, 13) )
    {
        WARN("Skipping test known to fail under Wine < 7.13.");
        return;
    }

    auto text = make_unique<wxTextCtrl>(wxTheApp->GetTopWindow(),
                                        wxID_ANY, "",
                                        wxDefaultPosition,
                                        wxDefaultSize,
                                        wxTE_MULTILINE | wxTE_RICH2);

    text->AppendText("foo");

    if ( !text->CanUndo() )
    {
        WARN("Skipping test as Undo() is not supported on this platform.");
        return;
    }

    text->EmptyUndoBuffer();

    CHECK_FALSE( text->CanUndo() );

    CHECK_NOTHROW( text->Undo() );

    CHECK( text->GetValue() == "foo" );
}

#endif // __MINGW32_TOOLCHAIN__

#if wxUSE_RICHEDIT

TEST_CASE("wxTextCtrl::RichWithHint", "[wxTextCtrl][hint][rich]")
{
    long richStyle = 0;

    SECTION("Rich")
    {
        richStyle = wxTE_RICH;
    }

    SECTION("Rich2")
    {
        richStyle = wxTE_RICH2;
    }

    auto text = make_unique<wxTextCtrl>
                (
                    wxTheApp->GetTopWindow(), wxID_ANY, "",
                    wxDefaultPosition, wxSize(400, 200),
                    wxTE_MULTILINE | richStyle
                );
    text->SetHint("This is a hint");

    CHECK( text->GetHint() == "This is a hint" );
    CHECK( text->GetValue() == "" );
}

#endif // wxUSE_RICHEDIT

#ifdef wxHAS_TEXT_DROP_TEST

namespace
{

// Create the data offered by e.g. a word processor for "bold" in bold red: both
// RTF and plain text, with RTF preferred.
wxDataObject* CreateRichTextData()
{
    static const char rtf[] =
        R"({\rtf1\ansi{\colortbl;\red255\green0\blue0;}\b\cf1 bold\cf0\b0})";

    auto* const rtfData = new wxCustomDataObject(wxDataFormat("Rich Text Format"));
    rtfData->SetData(strlen(rtf), rtf);

    auto* const data = new wxDataObjectComposite();
    data->Add(rtfData, true /* preferred */);
    data->Add(new wxTextDataObject("bold"));
    return data;
}

// Drop the data on the control as if it were dragged there from another
// application and return true if the control accepted it.
bool DropOnText(wxTextCtrl* text, const wxDataObject& data)
{
    // The drop target registered by the rich edit control for itself with
    // RegisterDragDrop() is stored by OLE in this window property.
    IDropTarget* const target = static_cast<IDropTarget*>(
        ::GetProp(GetHwndOf(text), wxT("OleDropTargetInterface")));
    REQUIRE( target );

    const wxPoint pos = text->ClientToScreen(wxPoint(5, 5));
    const POINTL pt = { pos.x, pos.y };
    IDataObject* const dataObj = data.GetInterface();

    DWORD effect = DROPEFFECT_COPY;
    REQUIRE( target->DragEnter(dataObj, MK_LBUTTON, pt, &effect) == S_OK );
    if ( effect == DROPEFFECT_NONE )
    {
        target->DragLeave();
        return false;
    }

    effect = DROPEFFECT_COPY;
    REQUIRE( target->Drop(dataObj, MK_LBUTTON, pt, &effect) == S_OK );
    return effect != DROPEFFECT_NONE;
}

bool IsBoldRed(wxTextCtrl* text, long pos)
{
    wxTextAttr attr;
    REQUIRE( text->GetStyle(pos, attr) );
    return attr.GetFontWeight() == wxFONTWEIGHT_BOLD &&
            attr.GetTextColour() == *wxRED;
}

// Create a rich text control for the tests below, which only accepts plain text
// if requested.
std::unique_ptr<wxTextCtrl> CreateRichText(long richStyle, bool onlyPlain)
{
    std::unique_ptr<wxTextCtrl> text(new wxTextCtrl(wxTheApp->GetTopWindow(),
                                                    wxID_ANY, "",
                                                    wxDefaultPosition,
                                                    wxSize(400, 200),
                                                    wxTE_MULTILINE | richStyle));
    text->Update();

    if ( onlyPlain )
        text->AcceptOnlyPlainText(true);

    return text;
}

} // anonymous namespace

// Note that a new control is used for each check below, as deleting the bold
// red text would leave the control using its format for the next insertion.

TEST_CASE("wxTextCtrl::AcceptOnlyPlainText::Drop", "[wxTextCtrl][rich][dnd]")
{
    long richStyle = 0;

    SECTION("Rich")
    {
        richStyle = wxTE_RICH;
    }

    SECTION("Rich2")
    {
        richStyle = wxTE_RICH2;
    }

    if ( !richStyle )
        return;

    // Wine rich edit controls don't support dropping at all, they don't
    // register any drop target.
    if ( wxIsRunningUnderWine() )
    {
        WARN("Skipping dropping on rich edit control under Wine.");
        return;
    }

    std::unique_ptr<wxDataObject> data(CreateRichTextData());

    // By default, the dropped text keeps its RTF formatting.
    auto text = CreateRichText(richStyle, false);
    CHECK( DropOnText(text.get(), *data) );
    CHECK( text->GetValue() == "bold" );
    CHECK( IsBoldRed(text.get(), 1) );

    // But only its text is inserted when only plain text is accepted.
    text = CreateRichText(richStyle, true);
    CHECK( DropOnText(text.get(), *data) );
    CHECK( text->GetValue() == "bold" );
    CHECK_FALSE( IsBoldRed(text.get(), 1) );

    // And data without any text, e.g. an image, is refused.
    wxBitmapDataObject image(wxBitmap(16, 16));
    CHECK_FALSE( DropOnText(text.get(), image) );
    CHECK( text->GetValue() == "bold" );

    // Check that the default behavior can be restored.
    text = CreateRichText(richStyle, true);
    text->AcceptOnlyPlainText(false);
    CHECK( DropOnText(text.get(), *data) );
    CHECK( IsBoldRed(text.get(), 1) );
}

#if wxUSE_CLIPBOARD

TEST_CASE("wxTextCtrl::AcceptOnlyPlainText::Paste", "[wxTextCtrl][rich][clipboard][paste]")
{
    long richStyle = 0;

    SECTION("Rich")
    {
        richStyle = wxTE_RICH;
    }

    SECTION("Rich2")
    {
        richStyle = wxTE_RICH2;
    }

    if ( !richStyle )
        return;

    {
        wxClipboardLocker lock;
        REQUIRE( wxTheClipboard->IsOpened() );
        REQUIRE( wxTheClipboard->SetData(CreateRichTextData()) );
    }

    auto text = CreateRichText(richStyle, false);
    text->Paste();
    CHECK( text->GetValue() == "bold" );
    CHECK( IsBoldRed(text.get(), 1) );

    // Wine rich edit controls paste the first format they support, RTF here,
    // without asking IRichEditOleCallback::QueryAcceptData().
    if ( wxIsRunningUnderWine() )
    {
        WARN("Skipping pasting only plain text under Wine.");
        return;
    }

    text = CreateRichText(richStyle, true);
    text->Paste();
    CHECK( text->GetValue() == "bold" );
    CHECK_FALSE( IsBoldRed(text.get(), 1) );
}

#endif // wxUSE_CLIPBOARD

#endif // wxHAS_TEXT_DROP_TEST

#endif //wxUSE_TEXTCTRL
