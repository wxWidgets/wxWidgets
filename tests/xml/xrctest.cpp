///////////////////////////////////////////////////////////////////////////////
// Name:        tests/xml/xrctest.cpp
// Purpose:     XRC classes unit test
// Author:      wxWidgets team
// Created:     2010-10-30
// Copyright:   (c) 2010 wxWidgets team
///////////////////////////////////////////////////////////////////////////////

// ----------------------------------------------------------------------------
// headers
// ----------------------------------------------------------------------------

#include "testprec.h"


#ifndef WX_PRECOMP
    #include "wx/wx.h"
#endif // WX_PRECOMP

#if wxUSE_XRC

#include "wx/buttonbox.h"
#include "wx/fs_inet.h"
#include "wx/listctrl.h"
#include "wx/imagxpm.h"
#include "wx/xml/xml.h"
#include "wx/sstream.h"
#include "wx/wfstream.h"
#include "wx/xrc/xmlres.h"
#include "wx/xrc/xh_bmp.h"

#include <stdarg.h>

#include <memory>

#include "testfile.h"

// ----------------------------------------------------------------------------
// helpers to create/save some xrc
// ----------------------------------------------------------------------------

namespace
{

static const char *TEST_XRC_FILE = "test.xrc";

void LoadXrcFrom(const wxString& xrcText)
{
    wxStringInputStream sis(xrcText);
    auto xmlDoc = make_unique<wxXmlDocument>(sis);
    REQUIRE( xmlDoc->IsOk() );

    // Load the xrc we've just created
    REQUIRE( wxXmlResource::Get()->LoadDocument(xmlDoc.release(), TEST_XRC_FILE) );
}

// I'm hard-wiring the xrc into this function for now
// If different xrcs are wanted for future tests, it'll be easy to refactor
void LoadTestXrc()
{
    const char *xrcText =
    "<?xml version=\"1.0\" ?>"
    "<resource>"
    "  <object class=\"wxDialog\" name=\"dialog\">"
    "    <object class=\"wxBoxSizer\">"
    "      <orient>wxVERTICAL</orient>"
    "      <object class=\"sizeritem\">"
    "        <object class=\"wxPanel\" name=\"panel1\">"
    "          <object class=\"wxBoxSizer\">"
    "            <object class=\"sizeritem\">"
    "              <object class=\"wxBoxSizer\">"
    "                <orient>wxVERTICAL</orient>"
    "                <object class=\"sizeritem\">"
    "                  <object class=\"wxButton\" name=\"FirstCol[0]\">"
    "                    <label>0</label>"
    "                  </object>"
    "                </object>"
    "                <object class=\"sizeritem\">"
    "                  <object class=\"wxButton\" name=\"FirstCol[1]\">"
    "                    <label>1</label>"
    "                  </object>"
    "                </object>"
    "                <object class=\"sizeritem\">"
    "                  <object class=\"wxButton\" name=\"FirstCol[2]\">"
    "                    <label>2</label>"
    "                  </object>"
    "                </object>"
    "                <object class=\"sizeritem\">"
    "                  <object class=\"wxButton\" name=\"FirstCol[3]\">"
    "                    <label>3</label>"
    "                  </object>"
    "                </object>"
    "              </object>"
    "            </object>"
    "            <object class=\"sizeritem\">"
    "              <object class=\"wxBoxSizer\">"
    "                <orient>wxVERTICAL</orient>"
    "                <object class=\"sizeritem\">"
    "                  <object class=\"wxButton\" name=\"SecondCol[start]\">"
    "                    <label>0</label>"
    "                  </object>"
    "                </object>"
    "                <object class=\"sizeritem\">"
    "                  <object class=\"wxButton\" name=\"SecondCol[1]\">"
    "                    <label>1</label>"
    "                  </object>"
    "                </object>"
    "                <object class=\"sizeritem\">"
    "                  <object class=\"wxButton\" name=\"SecondCol[2]\">"
    "                    <label>2</label>"
    "                  </object>"
    "                </object>"
    "                <object class=\"sizeritem\">"
    "                  <object class=\"wxButton\" name=\"SecondCol[end]\">"
    "                    <label>3</label>"
    "                  </object>"
    "                </object>"
    "              </object>"
    "            </object>"
    "            <orient>wxHORIZONTAL</orient>"
    "          </object>"
    "      </object>"
    "    </object>"
    "      <object class=\"sizeritem\">"
    "        <object class=\"wxPanel\" name=\"ref_of_panel1\">"
    "          <object_ref ref=\"panel1\"/>"
    "        </object>"
    "      </object>"
    "    </object>"
    "    <title>test</title>"
    "  </object>"
    "  <ids-range name=\"FirstCol\" size=\"2\" start=\"10000\"/>"
    "  <ids-range name=\"SecondCol\" size=\"100\" />"
    "</resource>"
      ;

    LoadXrcFrom(wxString::FromAscii(xrcText));
}

class XrcSizeHintPanel : public wxPanel
{
public:
    explicit XrcSizeHintPanel(wxWindow *parent)
        : wxPanel(parent, wxID_ANY)
    {
        wxBoxSizer * const sizer = new wxBoxSizer(wxVERTICAL);
        sizer->Add(220, 120);
        SetSizer(sizer);
        sizer->SetSizeHints(this);
    }
};

} // anon namespace


// ----------------------------------------------------------------------------
// test fixture and the tests using it
// ----------------------------------------------------------------------------

class XrcTestCase
{
public:
    XrcTestCase() { }

private:
    wxDECLARE_NO_COPY_CLASS(XrcTestCase);
};

TEST_CASE_METHOD(XrcTestCase, "XRC::ObjectReferences", "[xrc]")
{
    wxXmlResource::Get()->InitAllHandlers();

    for ( int n = 0; n < 2; ++n )
    {
        LoadTestXrc();

        // In xrc there's now a dialog containing two panels, one an object
        // reference of the other
        wxDialog dlg;
        REQUIRE( wxXmlResource::Get()->LoadDialog(&dlg, nullptr, "dialog") );
        // Might as well test XRCCTRL too
        wxPanel* panel1 = XRCCTRL(dlg,"panel1",wxPanel);
        wxPanel* panel2 = XRCCTRL(dlg,"ref_of_panel1",wxPanel);
        // Check that the object reference panel is a different object
        CHECK( panel2 != panel1 );

        // Unload the xrc, so it can be reloaded and the test rerun
        CHECK( wxXmlResource::Get()->Unload(TEST_XRC_FILE) );
    }
}

TEST_CASE_METHOD(XrcTestCase, "XRC::IDRanges", "[xrc]")
{
    // Tests ID ranges
    for ( int n = 0; n < 2; ++n )
    {
        LoadTestXrc();

        // foo[start] should == foo[0]
        CHECK( XRCID("SecondCol[start]") == XRCID("SecondCol[0]") );
        // foo[start] should be < foo[end]. Usually that means more negative
        CHECK( XRCID("SecondCol[start]") < XRCID("SecondCol[end]") );
        // Check it works for the positive values in FirstCol too
        CHECK( XRCID("FirstCol[start]") < XRCID("FirstCol[end]") );

        // Check that values are adjacent
        CHECK( XRCID("SecondCol[0]")+1 == XRCID("SecondCol[1]") );
        CHECK( XRCID("SecondCol[1]")+1 == XRCID("SecondCol[2]") );
        // And for the positive range
        CHECK( XRCID("FirstCol[2]")+1 == XRCID("FirstCol[3]") );

        // Check that a large-enough range was created, despite the small
        // 'size' parameter
        CHECK( XRCID("FirstCol[end]") - XRCID("FirstCol[start]") + 1 == 4 );

        // Check that the far-too-large size range worked off the scale too
        CHECK( XRCID("SecondCol[start]") < XRCID("SecondCol[90]") );
        CHECK( XRCID("SecondCol[90]") < XRCID("SecondCol[end]") );
        CHECK( XRCID("SecondCol[90]")+1 == XRCID("SecondCol[91]") );

        // Check that the positive range-start parameter worked, even after a
        // reload
        CHECK( XRCID("FirstCol[start]") == 10000 );

        // Unload the xrc, so it can be reloaded and the tests rerun
        CHECK( wxXmlResource::Get()->Unload(TEST_XRC_FILE) );
    }
}

TEST_CASE("XRC::UnknownControlSizeHints", "[xrc]")
{
    wxXmlResource::Get()->InitAllHandlers();

    LoadXrcFrom(R"(<?xml version="1.0" ?>
<resource>
  <object class="wxDialog" name="unknown_dialog">
    <title>unknown</title>
    <object class="wxBoxSizer">
      <orient>wxVERTICAL</orient>
      <object class="sizeritem">
        <object class="unknown" name="unknown_panel">
          <size>100,100</size>
        </object>
      </object>
    </object>
  </object>
</resource>
    )");

    wxDialog dlg;
    REQUIRE( wxXmlResource::Get()->LoadDialog(&dlg, nullptr, "unknown_dialog") );

    XrcSizeHintPanel * const panel = new XrcSizeHintPanel(&dlg);
    const wxSize panelMin = panel->GetMinSize();

    const auto attach = [&]()
    {
        REQUIRE( wxXmlResource::Get()->AttachUnknownControl("unknown_panel",
                                                            panel,
                                                            &dlg) );
    };

    SECTION("Grow")
    {
        const wxSize sizeBefore = dlg.GetClientSize();
        REQUIRE( panelMin.x > sizeBefore.x );

        attach();

        CHECK( dlg.GetClientSize().x >= panelMin.x );
        CHECK( dlg.GetMinClientSize().x >= panelMin.x );
        CHECK( panel->GetSize().x >= panelMin.x );
    }

    SECTION("NoShrink")
    {
        // The dialog explicitly made bigger than needed must not be shrunk.
        const wxSize sizeBig = 2*panelMin + wxSize(100, 100);
        dlg.SetClientSize(sizeBig);
        const wxSize sizeBefore = dlg.GetClientSize();
        REQUIRE( sizeBefore.x > panelMin.x );

        attach();

        CHECK( dlg.GetClientSize() == sizeBefore );
        CHECK( dlg.GetMinClientSize().x >= panelMin.x );
    }

    SECTION("NoMinSize")
    {
        // If the dialog doesn't have any min size, it shouldn't get one.
        dlg.SetMinSize(wxDefaultSize);

        attach();

        CHECK( dlg.GetMinSize() == wxDefaultSize );
        CHECK( dlg.GetClientSize().x >= panelMin.x );
    }

    SECTION("KeepLargerMinSize")
    {
        // The min size explicitly set by the application and bigger than
        // needed for the control must be preserved, as well as the size.
        const wxSize minBig = 2*panelMin + wxSize(100, 100);
        dlg.SetMinClientSize(minBig);
        dlg.SetClientSize(minBig + wxSize(100, 100));
        const wxSize minBefore = dlg.GetMinSize();
        const wxSize sizeBefore = dlg.GetClientSize();

        attach();

        CHECK( dlg.GetMinSize() == minBefore );
        CHECK( dlg.GetClientSize() == sizeBefore );
    }

    // The min size of the control itself must not be affected in any case.
    CHECK( panel->GetMinSize() == panelMin );
}

#if wxUSE_LISTCTRL

TEST_CASE("XRC::ListColWidth", "[xrc][listctrl]")
{
    wxXmlResource::Get()->InitAllHandlers();

    // Note that the list must be wide enough for the auto-sized column to fit
    // because it is the last one when it is added and so may be just extended to
    // fill the remaining space, without taking its header width into account (this
    // is what happens under Wine).
    LoadXrcFrom(R"(<?xml version="1.0" ?>
<resource>
  <object class="wxDialog" name="listcol_dialog">
    <object class="wxListCtrl" name="listcol_list">
      <size>800,200</size>
      <style>wxLC_REPORT</style>
      <object class="listcol">
        <text>Pixels</text>
        <width>123</width>
      </object>
      <object class="listcol">
        <text>Dialog units</text>
        <width>50d</width>
      </object>
      <object class="listcol">
        <text>Quite a long header which needs a lot of space</text>
        <width>-2</width>
      </object>
      <object class="listcol">
        <text>Default</text>
      </object>
    </object>
  </object>
</resource>
    )");

    wxDialog dlg;
    REQUIRE( wxXmlResource::Get()->LoadDialog(&dlg, nullptr, "listcol_dialog") );

    wxListCtrl* const list = XRCCTRL(dlg, "listcol_list", wxListCtrl);
    REQUIRE( list );
    REQUIRE( list->GetColumnCount() == 4 );

    CHECK( list->GetColumnWidth(0) == list->FromDIP(123) );
    CHECK( list->GetColumnWidth(1) == list->ConvertDialogToPixels(wxPoint(50, 0)).x );

    // We don't know the exact width here, but it must be enough for the text.
    CHECK( list->GetColumnWidth(2) >=
            list->GetTextExtent("Quite a long header which needs a lot of space").x );

    // The default width is not the same everywhere, but it should never be 0.
    CHECK( list->GetColumnWidth(3) > 0 );
}

#endif // wxUSE_LISTCTRL

TEST_CASE("XRC::PathWithFragment", "[xrc][uri]")
{
    wxXmlResource::Get()->AddHandler(new wxBitmapXmlHandler);
    wxImage::AddHandler(new wxXPMHandler);

    const wxString filename = "image#1.xpm";
    TempFile xpmFile(filename);

    // Simplest possible XPM, just to have something to create a bitmap from.
    static const char* xpm =
        "/* XPM */\n"
        "static const char *const xpm[] = {\n"
        "/* columns rows colors chars-per-pixel */\n"
        "\"1 1 1 1\",\n"
        "\"  c None\",\n"
        "/* pixels */\n"
        "\" \"\n"
        ;

    wxFFile ff;
    REQUIRE( ff.Open(filename, "w") );
    REQUIRE( ff.Write(wxString::FromAscii(xpm)) );
    REQUIRE( ff.Close() );

    // Opening a percent-encoded URI should work.
    wxString url = filename;
    url.Replace("#", "%23");

    LoadXrcFrom
    (
        wxString::Format
        (
            "<?xml version=\"1.0\" ?>"
            "<resource>"
            "  <object class=\"wxBitmap\" name=\"bad\">%s</object>"
            "  <object class=\"wxBitmap\" name=\"good\">%s</object>"
            "</resource>",
            filename,
            url
        )
    );

    CHECK( wxXmlResource::Get()->LoadBitmap("good").IsOk() );
    CHECK( !wxXmlResource::Get()->LoadBitmap("bad").IsOk() );
}

TEST_CASE("XRC::Features", "[xrc]")
{
    auto& xrc = *wxXmlResource::Get();

    xrc.EnableFeature("European");
    xrc.EnableFeature("African");

    // Not all birds are available in all geographic editions of this program.
    LoadXrcFrom(R"(<?xml version="1.0" ?>
<resource>
  <object class="wxFrame" name="pigeon"/> <!-- Those are everywhere -->
  <object class="wxFrame" name="eagle" feature="American"/>
  <object class="wxFrame" name="rooster" feature="European"/>
  <object class="wxFrame" name="swallow" feature="African"/>
  <object class="wxFrame" name="sparrow" feature="American|European"/>
  <object class="wxFrame" name="dodo" feature="African|extinct"/>
</resource>
    )");

    CHECK( xrc.LoadFrame(nullptr, "pigeon") );
    CHECK(!xrc.LoadFrame(nullptr, "eagle") );
    CHECK( xrc.LoadFrame(nullptr, "rooster") );
    CHECK( xrc.LoadFrame(nullptr, "sparrow") );
    CHECK( xrc.LoadFrame(nullptr, "swallow") );
    CHECK( xrc.LoadFrame(nullptr, "dodo") );
}

#if wxUSE_BUTTONBOX

TEST_CASE("XRC::ButtonBox", "[xrc][buttonbox]")
{
    wxXmlResource::Get()->InitAllHandlers();

    LoadXrcFrom(R"(<?xml version="1.0" ?>
<resource>
  <object class="wxDialog" name="buttonbox_dialog">
    <title>wxButtonBox</title>
    <object class="wxButtonBox" name="single">
      <object class="segment">
        <label>Left</label>
        <selected>1</selected>
      </object>
      <object class="segment">
        <label>Center</label>
        <tooltip>Center the text</tooltip>
      </object>
      <object class="segment">
        <bitmap stock_id="wxART_GO_FORWARD"/>
        <width>70</width>
        <enabled>0</enabled>
      </object>
    </object>
    <object class="wxButtonBox" name="any">
      <style>wxBB_SELECT_ANY</style>
      <object class="segment">
        <label>Bold</label>
        <selected>1</selected>
      </object>
      <object class="segment">
        <label>Italic</label>
        <selected>1</selected>
      </object>
      <object class="segment">
        <label>Underline</label>
      </object>
    </object>
    <object class="wxButtonBox" name="momentary">
      <style>wxBB_MOMENTARY</style>
      <object class="segment">
        <label>Cut</label>
        <selected>1</selected>
      </object>
      <object class="segment">
        <label>Copy</label>
      </object>
    </object>
  </object>
</resource>
    )");

    wxDialog dlg;
    REQUIRE( wxXmlResource::Get()->LoadDialog(&dlg, nullptr, "buttonbox_dialog") );

    SECTION("Select one")
    {
        wxButtonBox* const box = XRCCTRL(dlg, "single", wxButtonBox);
        REQUIRE( box );

        REQUIRE( box->GetCount() == 3 );

        CHECK( box->GetItemLabel(0) == "Left" );
        CHECK( box->GetItemLabel(1) == "Center" );
        CHECK( box->GetItemLabel(2).empty() );
        CHECK( box->GetItemBitmap(2).IsOk() );

        CHECK( box->GetItemToolTip(1) == "Center the text" );
        CHECK( box->GetItemToolTip(0).empty() );

        CHECK( box->GetItemWidth(2) == 70 );

        CHECK( box->IsItemEnabled(0) );
        CHECK( box->IsItemEnabled(1) );
        CHECK( !box->IsItemEnabled(2) );

        CHECK( box->GetSelection() == 0 );
        CHECK( box->IsSelected(0) );
        CHECK( !box->IsSelected(1) );
        CHECK( !box->IsSelected(2) );
    }

    SECTION("Select any")
    {
        wxButtonBox* const box = XRCCTRL(dlg, "any", wxButtonBox);
        REQUIRE( box );

        CHECK( box->HasFlag(wxBB_SELECT_ANY) );
        REQUIRE( box->GetCount() == 3 );

        CHECK( box->IsSelected(0) );
        CHECK( box->IsSelected(1) );
        CHECK( !box->IsSelected(2) );
    }

    SECTION("Momentary")
    {
        wxButtonBox* const box = XRCCTRL(dlg, "momentary", wxButtonBox);
        REQUIRE( box );

        CHECK( box->HasFlag(wxBB_MOMENTARY) );
        REQUIRE( box->GetCount() == 2 );

        // Momentary segments never stay selected, so "selected" is ignored.
        CHECK( box->GetSelection() == wxNOT_FOUND );
        CHECK( !box->IsSelected(0) );
        CHECK( !box->IsSelected(1) );
    }
}

#endif // wxUSE_BUTTONBOX

TEST_CASE("XRC::EnvVarInPath", "[xrc]")
{
    wxStringInputStream sis(
#ifdef __WINDOWS__
        "<root><bitmap>%WX_TEST_ENV_IN_PATH%.bmp</bitmap></root>"
#else
        "<root><bitmap>$(WX_TEST_ENV_IN_PATH).bmp</bitmap></root>"
#endif
    );
    wxXmlDocument xmlDoc(sis);
    REQUIRE( xmlDoc.IsOk() );

    class wxTestEnvXmlHandler : public wxXmlResourceHandler
    {
    public:
        wxTestEnvXmlHandler(wxXmlNode* testNode)
        {
            varIsSet = wxSetEnv("WX_TEST_ENV_IN_PATH", "horse");

            wxXmlResource::Get()->SetFlags(wxXRC_USE_LOCALE | wxXRC_USE_ENVVARS);
            SetParentResource(wxXmlResource::Get());

            m_node = testNode;
        }
        ~wxTestEnvXmlHandler()
        {
            wxUnsetEnv("WX_TEST_ENV_IN_PATH");
            wxXmlResource::Get()->SetFlags(wxXRC_USE_LOCALE);
        }
        virtual wxObject* DoCreateResource() override { return nullptr; }
        virtual bool CanHandle(wxXmlNode*) override { return false; }
        bool varIsSet;
    } handler(xmlDoc.GetRoot());

    REQUIRE( handler.varIsSet );

    wxXmlResourceHandlerImpl *impl = new wxXmlResourceHandlerImpl(&handler);
    handler.SetImpl(impl);

    CHECK( impl->GetBitmap().IsOk() );
    CHECK( impl->GetBitmapBundle().IsOk() );
}

// This test is disabled by default as it requires the environment variable
// below to be defined to point to a HTTP URL with the file to load.
//
// Use something like "python3 -m http.server samples/xrc/rc" and set
// WX_TEST_XRC_URL to http://localhost/menu.xrc to run this test.
TEST_CASE_METHOD(XrcTestCase, "XRC::LoadURL", "[.]")
{
    wxString url;
    REQUIRE( wxGetEnv("WX_TEST_XRC_URL", &url) );

    // Ensure that loading from HTTP URLs is supported.
    struct InetHandler : wxInternetFSHandler
    {
        InetHandler()
        {
            wxFileSystem::AddHandler(this);
        }

        ~InetHandler()
        {
            wxFileSystem::RemoveHandler(this);
        }
    } inetHandler;

    CHECK( wxXmlResource::Get()->Load(url) );
}

#endif // wxUSE_XRC
