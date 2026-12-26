///////////////////////////////////////////////////////////////////////////////
// Name:        tests/controls/label.cpp
// Purpose:     wxControl and wxStaticText label tests
// Author:      Francesco Montorsi
// Created:     2010-3-21
// Copyright:   (c) 2010 Francesco Montorsi
///////////////////////////////////////////////////////////////////////////////

// ----------------------------------------------------------------------------
// headers
// ----------------------------------------------------------------------------

#include "testprec.h"


#ifndef WX_PRECOMP
    #include "wx/app.h"
#endif // WX_PRECOMP

#include "wx/checkbox.h"
#include "wx/control.h"
#include "wx/stattext.h"
#include "wx/textctrl.h"

#include "wx/generic/stattextg.h"

#include <memory>

namespace
{

const char* const ORIGINAL_LABEL = "origin label";

// The actual testing function. It will change the label of the provided
// control, which is assumed to be ORIGINAL_LABEL initially.
void DoTestLabel(wxControl* c)
{
    CHECK( c->GetLabel() == ORIGINAL_LABEL );

    const wxString testLabelArray[] = {
        "label without mnemonics and markup",
        "label with &mnemonic",
        "label with <span foreground='blue'>some</span> <b>markup</b>",
        "label with <span foreground='blue'>some</span> <b>markup</b> and &mnemonic",
        "label with an && (ampersand)",
        "label with an && (&ampersand)",
        "", // empty label should work too
    };

    for ( unsigned int s = 0; s < WXSIZEOF(testLabelArray); s++ )
    {
        const wxString& l = testLabelArray[s];

        // GetLabel() should always return the string passed to SetLabel()
        c->SetLabel(l);
        CHECK( c->GetLabel() == l );

        // GetLabelText() should always return unescaped version of the label
        CHECK( c->GetLabelText() == wxControl::RemoveMnemonics(l) );

        // GetLabelText() should always return the string passed to SetLabelText()
        c->SetLabelText(l);
        CHECK( c->GetLabelText() == l );

        // And GetLabel() should be the escaped version of the text
        CHECK( l == wxControl::RemoveMnemonics(c->GetLabel()) );
    }

    // Check that both "&" and "&amp;" work in markup.
#if wxUSE_MARKUP
    c->SetLabelMarkup("mnemonic in &amp;markup");
    CHECK( c->GetLabel() == "mnemonic in &markup" );
    CHECK( c->GetLabelText() == "mnemonic in markup" );

    c->SetLabelMarkup("mnemonic in &markup");
    CHECK( c->GetLabel() == "mnemonic in &markup" );
    CHECK( c->GetLabelText() == "mnemonic in markup" );

    c->SetLabelMarkup("&amp;&amp; finally");
    CHECK( c->GetLabel() == "&& finally" );
    CHECK( c->GetLabelText() == "& finally" );

    c->SetLabelMarkup("&& finally");
    CHECK( c->GetLabel() == "&& finally" );
    CHECK( c->GetLabelText() == "& finally" );
#endif // wxUSE_MARKUP
}

} // anonymous namespace

TEST_CASE("wxControl::Label", "[wxControl][label]")
{
    SECTION("wxStaticText")
    {
        const auto st = make_unique<wxStaticText>(wxTheApp->GetTopWindow(),
                                                  wxID_ANY, ORIGINAL_LABEL);
        DoTestLabel(st.get());
    }

    SECTION("wxStaticText/ellipsized")
    {
        const auto st = make_unique<wxStaticText>(wxTheApp->GetTopWindow(),
                                                  wxID_ANY, ORIGINAL_LABEL,
                                                  wxDefaultPosition,
                                                  wxDefaultSize,
                                                  wxST_ELLIPSIZE_START);
        DoTestLabel(st.get());
    }

    SECTION("wxGenericStaticText")
    {
        const auto gst =
            make_unique<wxGenericStaticText>(wxTheApp->GetTopWindow(),
                                             wxID_ANY, ORIGINAL_LABEL);
        DoTestLabel(gst.get());
    }

    SECTION("wxCheckBox")
    {
        const auto cb = make_unique<wxCheckBox>(wxTheApp->GetTopWindow(),
                                                wxID_ANY, ORIGINAL_LABEL);
        DoTestLabel(cb.get());
    }

    SECTION("wxTextCtrl")
    {
        const auto tc = make_unique<wxTextCtrl>(wxTheApp->GetTopWindow(),
                                                wxID_ANY, ORIGINAL_LABEL);

        // Setting the label of a wxTextCtrl should _not_ work, it has value
        // and not a label.
        WX_ASSERT_FAILS_WITH_ASSERT( tc->SetLabel("something else") );
        CHECK( tc->GetValue() == ORIGINAL_LABEL );
    }
}

namespace
{

// Test wrapping the given control, which must have "word word" label and
// wxST_WRAP style initially.
void DoTestWrap(wxStaticTextBase* st)
{
    // Use the width allowing to fit a single word, but not two of them, on
    // each line, so that every word ends up on its own line.
    const int width = 3*st->GetTextExtent("word").x / 2;

    st->Wrap(width);
    CHECK( st->GetLabel() == "word\nword" );

    SECTION("SetLabel")
    {
        // Wrapping the new label at the same width must work too.
        st->SetLabel("word word word");
        st->Wrap(width);
        CHECK( st->GetLabel() == "word\nword\nword" );
    }

    SECTION("Rewrap")
    {
        // Wrapping at a different width must use the original label.
        st->Wrap(10*width);
        CHECK( st->GetLabel() == "word word" );

        st->Wrap(width);
        CHECK( st->GetLabel() == "word\nword" );
    }

    SECTION("Unwrap")
    {
        // Turning off wxST_WRAP must restore the original label.
        st->SetWindowStyleFlag(st->GetWindowStyleFlag() & ~wxST_WRAP);
        CHECK( st->GetLabel() == "word word" );
    }

    SECTION("UnwrapAfterSetLabel")
    {
        // And it must not change the label set after wrapping.
        st->SetLabel("new label");
        st->SetWindowStyleFlag(st->GetWindowStyleFlag() & ~wxST_WRAP);
        CHECK( st->GetLabel() == "new label" );
    }
}

} // anonymous namespace

TEST_CASE("wxStaticText::Wrap", "[wxStaticText][label][wrap]")
{
    SECTION("wxStaticText")
    {
        const auto st = make_unique<wxStaticText>(wxTheApp->GetTopWindow(),
                                                  wxID_ANY, "word word",
                                                  wxDefaultPosition,
                                                  wxDefaultSize,
                                                  wxST_WRAP);
        DoTestWrap(st.get());
    }

    SECTION("wxGenericStaticText")
    {
        const auto gst =
            make_unique<wxGenericStaticText>(wxTheApp->GetTopWindow(),
                                             wxID_ANY, "word word",
                                             wxDefaultPosition,
                                             wxDefaultSize,
                                             wxST_WRAP);
        DoTestWrap(gst.get());
    }
}

TEST_CASE("wxStaticText::WrapMinSize", "[wxStaticText][label][wrap]")
{
    // The size used by the sizers for the controls with wxST_WRAP must be the
    // same as the best size of a control showing the same lines without it.
    const auto check = [](const wxString& label, const wxString& wrapped,
                          int width)
    {
        INFO("Label \"" << label << "\"");

        wxWindow* const parent = wxTheApp->GetTopWindow();

        const auto st = make_unique<wxStaticText>(parent, wxID_ANY, label,
                                                  wxDefaultPosition,
                                                  wxDefaultSize,
                                                  wxST_WRAP);
        const auto plain = make_unique<wxStaticText>(parent, wxID_ANY, wrapped);

        CHECK( st->GetMinSizeFromKnownDirection(wxHORIZONTAL, width, -1)
                == plain->GetBestSize() );
    };

    const int word = wxTheApp->GetTopWindow()->GetTextExtent("word").x;

    // Enough space for everything, so no wrapping should happen.
    check("word word", "word word", 10*word);
    check("&word word", "&word word", 10*word);

    // Only enough space for a single word per line.
    check("word word", "word\nword", 3*word / 2);
}

TEST_CASE("wxControl::RemoveMnemonics", "[wxControl][label][mnemonics]")
{
    CHECK( "mnemonic"  == wxControl::RemoveMnemonics("&mnemonic") );
    CHECK( "&mnemonic" == wxControl::RemoveMnemonics("&&mnemonic") );
    CHECK( "&mnemonic" == wxControl::RemoveMnemonics("&&&mnemonic") );
}

TEST_CASE("wxControl::FindAccelIndex", "[wxControl][label][mnemonics]")
{
    CHECK( wxControl::FindAccelIndex("foo") == wxNOT_FOUND );
    CHECK( wxControl::FindAccelIndex("&foo") == 0 );
    CHECK( wxControl::FindAccelIndex("f&oo") == 1 );
    CHECK( wxControl::FindAccelIndex("foo && bar") == wxNOT_FOUND );
    CHECK( wxControl::FindAccelIndex("foo && &bar") == 6 );
}
