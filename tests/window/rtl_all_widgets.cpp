///////////////////////////////////////////////////////////////////////////////
// Name:        tests/window/rtl_all_widgets.cpp
// Purpose:     Interactive check of right-to-left layout of all the controls
// Author:      Thomas PK Healy
// Created:     2026-12-07
// Copyright:   (c) 2026 Thomas PK Healy
///////////////////////////////////////////////////////////////////////////////

// This test is hidden: it shows a window with every control in it, on two
// tabs that each fit on one screen, so that one screenshot of each tab shows
// them all, and runs until the window is closed. Run it explicitly with
//
//   test_gui RTL::AllWidgets              (starts left-to-right)
//   test_gui RTL::AllWidgets::RTL         (starts right-to-left)
//   test_gui RTL::AllWidgets::Small       (the same with the small control
//   test_gui RTL::AllWidgets::Small::RTL   size)
//
// The "Flip" toolbar button (or Ctrl-L) switches the whole window between
// left-to-right and right-to-left.
//
// In right-to-left, everything should be the mirror image of left-to-right,
// except that text reads normally and pictures are never mirrored (the green
// arrow always points right). Things to look at in particular:
//   - boxes run from the top right corner; scroll bars are on the left;
//   - check boxes and radio buttons have the box on the right;
//   - text is aligned to the right (and wxTE_RIGHT / wxALIGN_RIGHT on the left);
//   - list, tree, grid and data view columns start at the right;
//     tree expanders are on the right of the items;
//   - notebook tabs start at the right; the splitter's first pane is on the right;
//   - "Button placed at x=10" is 10 pixels from the right of its box;
//   - in the drawn panels, the red box and text start 10 pixels from the right
//     and a click draws a blue dot exactly under the mouse.
// The positions and coordinates are also checked, at start and after each flip.
// (These tests are deliberately not tagged [rtl], so that "test_gui [rtl]"
// runs only the automatic RTL tests.)

// ----------------------------------------------------------------------------
// headers
// ----------------------------------------------------------------------------

#include "testprec.h"

#if wxUSE_BMPBUTTON && wxUSE_TOGGLEBTN && wxUSE_COMMANDLINKBUTTON && \
    wxUSE_RADIOBOX && wxUSE_BITMAPCOMBOBOX && wxUSE_ODCOMBOBOX && \
    wxUSE_SEARCHCTRL && wxUSE_SPINCTRL && wxUSE_SPINBTN && \
    wxUSE_ACTIVITYINDICATOR && wxUSE_CHECKLISTBOX && wxUSE_EDITABLELISTBOX && \
    wxUSE_LISTCTRL && wxUSE_TREECTRL && wxUSE_NOTEBOOK && wxUSE_CHOICEBOOK && \
    wxUSE_LISTBOOK && wxUSE_TREEBOOK && wxUSE_TOOLBOOK && wxUSE_SPLITTER && \
    wxUSE_COLLPANE && wxUSE_CALENDARCTRL && wxUSE_DATEPICKCTRL && \
    wxUSE_TIMEPICKCTRL && wxUSE_COLOURPICKERCTRL && wxUSE_FONTPICKERCTRL && \
    wxUSE_FILEPICKERCTRL && wxUSE_DIRPICKERCTRL && wxUSE_HYPERLINKCTRL && \
    wxUSE_DIRDLG && wxUSE_FILECTRL && wxUSE_HEADERCTRL && \
    wxUSE_BANNERWINDOW && wxUSE_INFOBAR && wxUSE_TOOLBAR && wxUSE_STATUSBAR && \
    wxUSE_GAUGE && wxUSE_SLIDER && wxUSE_SCROLLBAR

#ifndef WX_PRECOMP
    #include "wx/app.h"
    #include "wx/frame.h"
    #include "wx/panel.h"
    #include "wx/button.h"
    #include "wx/checkbox.h"
    #include "wx/radiobut.h"
    #include "wx/choice.h"
    #include "wx/combobox.h"
    #include "wx/textctrl.h"
    #include "wx/listbox.h"
    #include "wx/stattext.h"
    #include "wx/statbmp.h"
    #include "wx/statbox.h"
    #include "wx/sizer.h"
    #include "wx/menu.h"
    #include "wx/toolbar.h"
    #include "wx/statusbr.h"
    #include "wx/dcclient.h"
    #include "wx/dcmemory.h"
    #include "wx/slider.h"
    #include "wx/gauge.h"
    #include "wx/scrolbar.h"
    #include "wx/settings.h"
#endif // WX_PRECOMP

#include "wx/evtloop.h"

#include "wx/artprov.h"
#include "wx/bmpbuttn.h"
#include "wx/tglbtn.h"
#include "wx/commandlinkbutton.h"
#include "wx/radiobox.h"
#include "wx/bmpcbox.h"
#include "wx/odcombo.h"
#include "wx/srchctrl.h"
#include "wx/spinctrl.h"
#include "wx/spinbutt.h"
#include "wx/activityindicator.h"
#include "wx/checklst.h"
#include "wx/editlbox.h"
#include "wx/listctrl.h"
#include "wx/treectrl.h"
#include "wx/notebook.h"
#include "wx/choicebk.h"
#include "wx/listbook.h"
#include "wx/treebook.h"
#include "wx/toolbook.h"
#include "wx/splitter.h"
#include "wx/scrolwin.h"
#include "wx/collpane.h"
#include "wx/calctrl.h"
#include "wx/generic/calctrlg.h"
#include "wx/datectrl.h"
#include "wx/timectrl.h"
#include "wx/clrpicker.h"
#include "wx/fontpicker.h"
#include "wx/filepicker.h"
#include "wx/hyperlink.h"
#include "wx/statline.h"
#include "wx/dirctrl.h"
#include "wx/filectrl.h"
#include "wx/headerctrl.h"
#include "wx/bannerwindow.h"
#include "wx/infobar.h"
#include "wx/dcbuffer.h"
#include "wx/imaglist.h"
#include "wx/stdpaths.h"

#if wxUSE_DATAVIEWCTRL
    #include "wx/dataview.h"
#endif
#if wxUSE_TREELISTCTRL
    #include "wx/treelist.h"
#endif
#if wxUSE_GRID
    #include "wx/grid.h"
#endif
#if wxUSE_AUI
    #include "wx/aui/auibook.h"
#endif
#if wxUSE_PROPGRID
    #include "wx/propgrid/propgrid.h"
#endif
#if wxUSE_HTML
    #include "wx/html/htmlwin.h"
    #include "wx/htmllbox.h"
#endif
#if wxUSE_STC
    #include "wx/stc/stc.h"
#endif
#if wxUSE_RICHTEXT
    #include "wx/richtext/richtextctrl.h"
#endif

#include <cstdio>
#include <vector>

namespace {

constexpr int kColumns = 7;        // boxes per row of the grid on each tab
constexpr int kMaxMinWidth = 220;  // no control may ask for a wider column than this

void SetDirectionRecursively(wxWindow *w, wxLayoutDirection dir)
{
    w->SetLayoutDirection(dir);
    for ( wxWindow *child : w->GetChildren() )
        if ( !child->IsTopLevel() )
            SetDirectionRecursively(child, dir);
}

void SetVariantRecursively(wxWindow *w, wxWindowVariant variant)
{
    w->SetWindowVariant(variant);
    for ( wxWindow *child : w->GetChildren() )
        if ( !child->IsTopLevel() )
            SetVariantRecursively(child, variant);
}

// A picture that shows at once whether it has been mirrored: an arrow
// pointing right, with "R" written on it.
wxBitmap MakeArrowBitmap()
{
    wxBitmap bmp(48, 24);
    wxMemoryDC dc(bmp);
    dc.SetBackground(*wxWHITE_BRUSH);
    dc.Clear();
    dc.SetBrush(*wxGREEN_BRUSH);
    dc.SetPen(*wxBLACK_PEN);
    const wxPoint arrow[] = { {2, 8}, {30, 8}, {30, 2}, {46, 12}, {30, 22}, {30, 16}, {2, 16} };
    dc.DrawPolygon(WXSIZEOF(arrow), arrow);
    dc.SetTextForeground(*wxBLACK);
    dc.DrawText("R", 8, 4);
    dc.SelectObject(wxNullBitmap);
    return bmp;
}

wxBitmapBundle Art(const wxArtID &id, const wxSize &size = wxSize(16, 16))
{
    return wxArtProvider::GetBitmapBundle(id, wxART_OTHER, size);
}

wxImageList *MakeImageList(int size)
{
    wxImageList *const il = new wxImageList(size, size);
    for ( const char *id : { wxART_FOLDER, wxART_NORMAL_FILE, wxART_INFORMATION, wxART_GO_FORWARD } )
        il->Add(wxArtProvider::GetBitmap(id, wxART_OTHER, wxSize(size, size)));
    return il;
}

const wxString kItems[] = { "Alpha", "Bravo", "Charlie", "Delta", "Echo", "Foxtrot", "Golf", "Hotel" };

class DrawnPanel : public wxPanel {
public:
    DrawnPanel(wxWindow *parent, bool buffered, char const *name)
      : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxSize(-1, 60), wxBORDER_SIMPLE),
        m_buffered(buffered), m_name(name), m_arrow(MakeArrowBitmap())
    {
        if ( buffered )
            SetBackgroundStyle(wxBG_STYLE_PAINT);

        Bind(wxEVT_PAINT, [this](wxPaintEvent &)
        {
            if ( m_buffered )
            {
                wxBufferedPaintDC dc(this);
                dc.SetBackground(*wxWHITE_BRUSH);
                dc.Clear();
                Draw(dc);
            }
            else
            {
                wxPaintDC dc(this);
                Draw(dc);
            }
        });

        Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent &event)
        {
            m_click = event.GetPosition();
            std::printf("%s: clicked at x=%d y=%d (client width %d)\n",
                        m_name, m_click.x, m_click.y, GetClientSize().x);
            std::fflush(stdout);
            Refresh();
        });
    }

private:
    void Draw(wxDC &dc)
    {
        dc.SetPen(*wxRED_PEN);
        dc.SetBrush(*wxTRANSPARENT_BRUSH);
        dc.DrawRectangle(10, 3, 110, 22);
        dc.SetTextForeground(*wxBLACK);
        dc.DrawText("x=14", 14, 6);
        dc.DrawBitmap(m_arrow, 10, 30);

        if ( m_click != wxDefaultPosition )
        {
            dc.SetBrush(*wxBLUE_BRUSH);
            dc.SetPen(*wxBLUE_PEN);
            dc.DrawCircle(m_click, 4);
        }
    }

    bool m_buffered;
    char const *m_name;
    wxBitmap m_arrow;
    wxPoint m_click = wxDefaultPosition;
};

class Frame : public wxFrame {
public:
    Frame(bool rtl, bool smallVariant)
      : wxFrame(nullptr, wxID_ANY, "RTL: all widgets", wxDefaultPosition, wxSize(1500, 950))
    {
        if ( rtl )
            SetLayoutDirection(wxLayout_RightToLeft);

        MakeMenuAndBars();

        m_panel = new wxPanel(this);
        wxBoxSizer *const top = new wxBoxSizer(wxVERTICAL);

        // Two tabs, each with a grid of boxes, so that every control has
        // enough room and one screenshot of each tab shows them all
        m_tabs = new wxNotebook(m_panel, wxID_ANY);

        StartTab();
        AddButtons();
        AddChoices();
        AddText();
        AddNumbers();
        AddLists();
        AddStatics();
        AddPickers();
        AddDrawn();
        AddBars();
        FinishTab("Basic controls");

        StartTab();
        AddTreesAndTables();
        AddBooks();
        AddContainers();
        AddFilesAndHeaders();
        AddEditors();
        FinishTab("Lists, trees, books and editors");

        top->Add(m_tabs, 1, wxEXPAND);
        m_panel->SetSizer(top);

        if ( smallVariant )
        {
            SetVariantRecursively(this, wxWINDOW_VARIANT_SMALL);

            // Under Mac the smaller control size changes the native
            // alignment insets of the button without moving it, which shifts
            // its position (in either layout direction). Controls in sizers
            // are placed again by the next layout; place this one again too.
            m_fixed->Move(10, 5);
        }

        // Without a window manager (e.g. under Xvfb) Maximize() does nothing
        SetSize(wxGetClientDisplayRect());
        Maximize();
    }

    void Report(char const *when)
    {
        const bool rtl = m_panel->GetLayoutDirection() == wxLayout_RightToLeft;

        // GetPosition() must still give back what the program asked for,
        // whichever side the button is shown on
        const wxPoint pos = m_fixed->GetPosition();
        std::printf("%s: frame is %s; hand-placed button GetPosition() = (%d,%d) [expected (10,5)]: %s\n",
                    when, rtl ? "RTL" : "LTR", pos.x, pos.y, pos == wxPoint(10, 5) ? "OK" : "WRONG");

        // Client x=0 is the left edge in LTR, the right edge in RTL. The panel
        // fills the frame, whose own screen position is never mirrored.
        const int frameLeft = GetScreenPosition().x;
        const wxPoint origin = m_panel->ClientToScreen(wxPoint(0, 0));
        const int expected = rtl ? frameLeft + GetClientSize().x : frameLeft;
        std::printf("    panel ClientToScreen(0,0).x = %d, expected %d: %s\n",
                    origin.x, expected, origin.x == expected ? "OK" : "WRONG");

        const wxPoint back = m_panel->ScreenToClient(origin);
        std::printf("    ScreenToClient(ClientToScreen(0,0)) = (%d,%d): %s\n",
                    back.x, back.y, back == wxPoint(0, 0) ? "OK" : "WRONG");
        std::fflush(stdout);

        CHECK( pos == wxPoint(10, 5) );
        CHECK( origin.x == expected );
        CHECK( back == wxPoint(0, 0) );
    }

private:
    // A titled box in the next cell of the grid; controls go in Box()->GetStaticBox()
    void StartTab()
    {
        m_page = new wxPanel(m_tabs);
        m_grid = new wxFlexGridSizer(kColumns, 2, 2);
        for ( int col = 0; col < kColumns; ++col )
            m_grid->AddGrowableCol(col, 1);
        m_grid->SetFlexibleDirection(wxBOTH);
        m_cells = 0;
    }

    void FinishTab(const wxString &name)
    {
        const int rows = (m_cells + kColumns - 1) / kColumns;
        for ( int row = 0; row < rows; ++row )
            m_grid->AddGrowableRow(row, 1);

        wxBoxSizer *const border = new wxBoxSizer(wxVERTICAL);
        border->Add(m_grid, 1, wxEXPAND | wxALL, 2);
        m_page->SetSizer(border);
        m_tabs->AddPage(m_page, name);
    }

    wxStaticBoxSizer *Box(const wxString &title)
    {
        wxStaticBoxSizer *const s = new wxStaticBoxSizer(wxVERTICAL, m_page, title);
        m_grid->Add(s, 1, wxEXPAND);
        ++m_cells;
        return s;
    }

    // Add a control to a box, not letting it make its column too wide
    static void Put(wxStaticBoxSizer *box, wxWindow *w, int proportion = 0)
    {
        wxSize min = w->GetEffectiveMinSize();
        if ( min.x > kMaxMinWidth )
        {
            min.x = kMaxMinWidth;
            w->SetMinSize(min);
            // A wxStaticBox's best size covers its children where they are
            // now, so the child must be made narrower now too
            w->SetSize(min);
        }
        box->Add(w, proportion, wxEXPAND | wxALL, 2);
    }

    // A static text wrapped to fit its column
    static wxStaticText *Label(wxWindow *parent, const wxString &text)
    {
        wxStaticText *const st = new wxStaticText(parent, wxID_ANY, text);
        st->Wrap(kMaxMinWidth);
        return st;
    }

    void MakeMenuAndBars()
    {
        wxMenu *const file = new wxMenu;
        file->Append(wxID_EXIT);
        wxMenu *const view = new wxMenu;
        view->Append(wxID_HIGHEST + 1, "&Flip layout direction\tCtrl-L");
        wxMenuBar *const bar = new wxMenuBar;
        bar->Append(file, "&File");
        bar->Append(view, "&View");
        SetMenuBar(bar);

        wxToolBar *const tb = CreateToolBar(wxTB_HORIZONTAL);
        tb->AddTool(wxID_HIGHEST + 1, "Flip", Art(wxART_REDO, wxSize(24, 24)), "Flip layout direction");
        tb->AddSeparator();
        tb->AddTool(wxID_BACKWARD, "Back", Art(wxART_GO_BACK, wxSize(24, 24)));
        tb->AddTool(wxID_FORWARD, "Forward", Art(wxART_GO_FORWARD, wxSize(24, 24)));
        tb->AddCheckTool(wxID_ANY, "Check", Art(wxART_TICK_MARK, wxSize(24, 24)));
        tb->AddStretchableSpace();
        tb->AddControl(new wxChoice(tb, wxID_ANY, wxDefaultPosition, wxDefaultSize, 3, kItems), "wxChoice");
        tb->Realize();

        wxStatusBar *const sb = CreateStatusBar(3);
        sb->SetStatusText("wxStatusBar field 0 (first field: on the right in RTL)", 0);
        sb->SetStatusText("Field 1", 1);
        sb->SetStatusText("Field 2", 2);

        Bind(wxEVT_MENU, [this](wxCommandEvent &) { Close(); }, wxID_EXIT);
        Bind(wxEVT_MENU, [this](wxCommandEvent &)
        {
            const wxLayoutDirection dir = GetLayoutDirection() == wxLayout_RightToLeft
                                        ? wxLayout_LeftToRight : wxLayout_RightToLeft;
            SetDirectionRecursively(this, dir);
            Layout();
            m_panel->Layout();
            Refresh();
            Report("after Flip");
        }, wxID_HIGHEST + 1);
    }

    void AddButtons()
    {
        wxStaticBoxSizer *b = Box("wxButton etc.");
        wxWindow *p = b->GetStaticBox();
        Put(b, new wxButton(p, wxID_ANY, "wxButton"));
        wxButton *const withBmp = new wxButton(p, wxID_ANY, "Bitmap on the left");
        withBmp->SetBitmap(Art(wxART_GO_FORWARD), wxLEFT);
        Put(b, withBmp);
        wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
        row->Add(new wxBitmapButton(p, wxID_ANY, Art(wxART_GO_FORWARD)), 0, wxALL, 2);
        wxToggleButton *const toggle = new wxToggleButton(p, wxID_ANY, "Toggle");
        toggle->SetValue(true);
        row->Add(toggle, 1, wxALL, 2);
        b->Add(row, 0, wxEXPAND);

        b = Box("wxCommandLinkButton");
        Put(b, new wxCommandLinkButton(b->GetStaticBox(), wxID_ANY, "Command link", "Note text"));

        b = Box("wxCheckBox, wxRadioButton");
        p = b->GetStaticBox();
        wxCheckBox *const check = new wxCheckBox(p, wxID_ANY, "Checked");
        check->SetValue(true);
        Put(b, check);
        wxCheckBox *const three = new wxCheckBox(p, wxID_ANY, "Undetermined", wxDefaultPosition, wxDefaultSize,
                                                 wxCHK_3STATE | wxCHK_ALLOW_3RD_STATE_FOR_USER);
        three->Set3StateValue(wxCHK_UNDETERMINED);
        Put(b, three);
        Put(b, new wxCheckBox(p, wxID_ANY, "wxALIGN_RIGHT", wxDefaultPosition, wxDefaultSize, wxALIGN_RIGHT));
        Put(b, new wxRadioButton(p, wxID_ANY, "Radio one", wxDefaultPosition, wxDefaultSize, wxRB_GROUP));
        Put(b, new wxRadioButton(p, wxID_ANY, "Radio two"));

        b = Box("wxRadioBox");
        const wxString choices[] = { "One", "Two", "Three", "Four" };
        Put(b, new wxRadioBox(b->GetStaticBox(), wxID_ANY, "Two columns", wxDefaultPosition, wxDefaultSize,
                              WXSIZEOF(choices), choices, 2, wxRA_SPECIFY_COLS));
    }

    void AddChoices()
    {
        wxStaticBoxSizer *b = Box("wxChoice, wxComboBox");
        wxWindow *p = b->GetStaticBox();
        wxChoice *const choice = new wxChoice(p, wxID_ANY, wxDefaultPosition, wxDefaultSize, WXSIZEOF(kItems), kItems);
        choice->SetSelection(0);
        Put(b, choice);
        Put(b, new wxComboBox(p, wxID_ANY, "Editable combo", wxDefaultPosition, wxDefaultSize, WXSIZEOF(kItems), kItems));
        Put(b, new wxComboBox(p, wxID_ANY, "Alpha", wxDefaultPosition, wxDefaultSize, WXSIZEOF(kItems), kItems, wxCB_READONLY));

        b = Box("Bitmap/owner-drawn combo");
        p = b->GetStaticBox();
        wxBitmapComboBox *const bcb = new wxBitmapComboBox(p, wxID_ANY, wxString(), wxDefaultPosition, wxDefaultSize,
                                                           0, nullptr, wxCB_READONLY);
        bcb->Append("Folder", Art(wxART_FOLDER));
        bcb->Append("File", Art(wxART_NORMAL_FILE));
        bcb->SetSelection(0);
        Put(b, bcb);
        wxOwnerDrawnComboBox *const odc = new wxOwnerDrawnComboBox(p, wxID_ANY, "Owner drawn", wxDefaultPosition,
                                                                   wxDefaultSize, WXSIZEOF(kItems), kItems);
        Put(b, odc);
    }

    void AddText()
    {
        wxStaticBoxSizer *b = Box("wxTextCtrl (single line)");
        wxWindow *p = b->GetStaticBox();
        Put(b, new wxTextCtrl(p, wxID_ANY, "Default"));
        Put(b, new wxTextCtrl(p, wxID_ANY, "wxTE_RIGHT", wxDefaultPosition, wxDefaultSize, wxTE_RIGHT));
        Put(b, new wxTextCtrl(p, wxID_ANY, "Centred", wxDefaultPosition, wxDefaultSize, wxTE_CENTRE));
        Put(b, new wxTextCtrl(p, wxID_ANY, "password", wxDefaultPosition, wxDefaultSize, wxTE_PASSWORD));

        b = Box("Multi-line, wxSearchCtrl");
        p = b->GetStaticBox();
        wxString lines;
        for ( int i = 1; i <= 12; ++i )
            lines += wxString::Format("Line %d of multi-line text\n", i);
        Put(b, new wxTextCtrl(p, wxID_ANY, lines, wxDefaultPosition, wxSize(-1, 120), wxTE_MULTILINE), 1);
        wxSearchCtrl *const search = new wxSearchCtrl(p, wxID_ANY, "search text");
        search->ShowCancelButton(true);
        Put(b, search);
    }

    void AddNumbers()
    {
        wxStaticBoxSizer *b = Box("wxSpinCtrl, wxSpinButton");
        wxWindow *p = b->GetStaticBox();
        Put(b, new wxSpinCtrl(p, wxID_ANY, "5"));
        Put(b, new wxSpinCtrlDouble(p, wxID_ANY, "1.5", wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 0, 10, 1.5, 0.1));
        wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
        row->Add(new wxSpinButton(p, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxSP_VERTICAL), 0, wxALL, 2);
        row->Add(new wxSpinButton(p, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxSP_HORIZONTAL), 0, wxALL, 2);
        b->Add(row);

        b = Box("wxSlider, wxGauge, wxScrollBar");
        p = b->GetStaticBox();
        Put(b, new wxSlider(p, wxID_ANY, 25, 0, 100, wxDefaultPosition, wxDefaultSize, wxSL_HORIZONTAL | wxSL_LABELS));
        wxGauge *const gauge = new wxGauge(p, wxID_ANY, 100);
        gauge->SetValue(25);
        Put(b, gauge);
        wxScrollBar *const sb = new wxScrollBar(p, wxID_ANY);
        sb->SetScrollbar(10, 20, 100, 20);
        Put(b, sb);

        b = Box("wxActivityIndicator");
        p = b->GetStaticBox();
        wxBoxSizer *row2 = new wxBoxSizer(wxHORIZONTAL);
        wxActivityIndicator *const ai = new wxActivityIndicator(p);
        ai->Start();
        row2->Add(ai, 0, wxALL, 4);
        row2->Add(new wxSlider(p, wxID_ANY, 25, 0, 100, wxDefaultPosition, wxSize(-1, 120),
                               wxSL_VERTICAL | wxSL_LABELS), 0, wxALL, 2);
        b->Add(row2);
    }

    void AddLists()
    {
        wxStaticBoxSizer *b = Box("wxListBox");
        Put(b, new wxListBox(b->GetStaticBox(), wxID_ANY, wxDefaultPosition, wxSize(-1, 120),
                             WXSIZEOF(kItems), kItems), 1);

        b = Box("wxCheckListBox");
        wxCheckListBox *const clb = new wxCheckListBox(b->GetStaticBox(), wxID_ANY, wxDefaultPosition, wxSize(-1, 120),
                                                       WXSIZEOF(kItems), kItems);
        clb->Check(0);
        clb->Check(2);
        Put(b, clb, 1);

#if wxUSE_HTML
        b = Box("wxSimpleHtmlListBox");
        wxString html[WXSIZEOF(kItems)];
        for ( size_t i = 0; i < WXSIZEOF(kItems); ++i )
            html[i] = wxString::Format("<b>%s</b> item %zu", kItems[i], i);
        Put(b, new wxSimpleHtmlListBox(b->GetStaticBox(), wxID_ANY, wxDefaultPosition, wxSize(-1, 120),
                                       WXSIZEOF(html), html), 1);

#endif

        b = Box("wxEditableListBox");
        wxEditableListBox *const elb = new wxEditableListBox(b->GetStaticBox(), wxID_ANY, "Editable",
                                                             wxDefaultPosition, wxSize(-1, 120));
        elb->SetStrings(wxArrayString(4, kItems));
        Put(b, elb, 1);
    }

    void AddTreesAndTables()
    {
        wxStaticBoxSizer *b = Box("wxListCtrl (report)");
        wxListCtrl *const report = new wxListCtrl(b->GetStaticBox(), wxID_ANY, wxDefaultPosition, wxSize(-1, 120),
                                                  wxLC_REPORT);
        report->AssignImageList(MakeImageList(16), wxIMAGE_LIST_SMALL);
        report->InsertColumn(0, "Name", wxLIST_FORMAT_LEFT, 80);
        report->InsertColumn(1, "Size", wxLIST_FORMAT_RIGHT, 50);
        report->InsertColumn(2, "Kind", wxLIST_FORMAT_LEFT, 60);
        for ( int i = 0; i < 6; ++i )
        {
            report->InsertItem(i, kItems[i], i % 4);
            report->SetItem(i, 1, wxString::Format("%d", (i + 1) * 10));
            report->SetItem(i, 2, i % 2 ? "File" : "Folder");
        }
        Put(b, report, 1);

        b = Box("wxListCtrl (icon)");
        wxListCtrl *const icons = new wxListCtrl(b->GetStaticBox(), wxID_ANY, wxDefaultPosition, wxSize(-1, 120),
                                                 wxLC_ICON);
        icons->AssignImageList(MakeImageList(32), wxIMAGE_LIST_NORMAL);
        for ( int i = 0; i < 5; ++i )
            icons->InsertItem(i, kItems[i], i % 4);
        Put(b, icons, 1);

        b = Box("wxTreeCtrl");
        wxTreeCtrl *const tree = new wxTreeCtrl(b->GetStaticBox(), wxID_ANY, wxDefaultPosition, wxSize(-1, 120),
                                                wxTR_DEFAULT_STYLE | wxTR_HAS_BUTTONS);
        tree->AssignImageList(MakeImageList(16));
        const wxTreeItemId root = tree->AddRoot("Root", 0);
        for ( int i = 0; i < 3; ++i )
        {
            const wxTreeItemId folder = tree->AppendItem(root, kItems[i], 0);
            tree->AppendItem(folder, "Child one", 1);
            tree->AppendItem(folder, "Child two", 1);
            if ( i < 2 )
                tree->Expand(folder);
        }
        tree->Expand(root);
        Put(b, tree, 1);

#if wxUSE_DATAVIEWCTRL
        b = Box("wxDataViewListCtrl");
        wxDataViewListCtrl *const dvl = new wxDataViewListCtrl(b->GetStaticBox(), wxID_ANY, wxDefaultPosition,
                                                               wxSize(-1, 120));
        dvl->AppendToggleColumn("On");
        dvl->AppendTextColumn("Name");
        dvl->AppendProgressColumn("Progress");
        for ( int i = 0; i < 6; ++i )
        {
            std::vector<wxVariant> values{ wxVariant(i % 2 == 0), wxVariant(kItems[i]), wxVariant(long((i + 1) * 15)) };
            dvl->AppendItem(values);
        }
        Put(b, dvl, 1);

        b = Box("wxDataViewTreeCtrl");
        wxDataViewTreeCtrl *const dvt = new wxDataViewTreeCtrl(b->GetStaticBox(), wxID_ANY, wxDefaultPosition,
                                                               wxSize(-1, 120));
        for ( int i = 0; i < 3; ++i )
        {
            const wxDataViewItem folder = dvt->AppendContainer(wxDataViewItem(), kItems[i]);
            dvt->AppendItem(folder, "Child one");
            dvt->AppendItem(folder, "Child two");
            if ( i < 2 )
                dvt->Expand(folder);
        }
        Put(b, dvt, 1);
#endif

#if wxUSE_TREELISTCTRL
        b = Box("wxTreeListCtrl");
        wxTreeListCtrl *const tl = new wxTreeListCtrl(b->GetStaticBox(), wxID_ANY, wxDefaultPosition, wxSize(-1, 120),
                                                      wxTL_DEFAULT_STYLE | wxTL_CHECKBOX);
        tl->AppendColumn("Name");
        tl->AppendColumn("Size", wxCOL_WIDTH_AUTOSIZE, wxALIGN_RIGHT);
        for ( int i = 0; i < 3; ++i )
        {
            const wxTreeListItem folder = tl->AppendItem(tl->GetRootItem(), kItems[i]);
            tl->SetItemText(folder, 1, wxString::Format("%d", (i + 1) * 100));
            const wxTreeListItem child = tl->AppendItem(folder, "Child");
            tl->SetItemText(child, 1, "7");
            tl->Expand(folder);
        }
        Put(b, tl, 1);
#endif

#if wxUSE_GRID
        b = Box("wxGrid");
        wxGrid *const grid = new wxGrid(b->GetStaticBox(), wxID_ANY, wxDefaultPosition, wxSize(-1, 120));
        grid->CreateGrid(6, 3);
        grid->SetRowLabelSize(30);
        grid->SetDefaultColSize(55);
        for ( int r = 0; r < 6; ++r )
        {
            grid->SetCellValue(r, 0, kItems[r]);
            grid->SetCellValue(r, 1, wxString::Format("%d", r * 7));
            grid->SetCellAlignment(r, 1, wxALIGN_RIGHT, wxALIGN_CENTRE);
        }
        Put(b, grid, 1);
#endif
    }

    template <class Book>
    void AddPages(Book *book, bool withImages)
    {
        for ( int i = 0; i < 3; ++i )
        {
            wxPanel *const page = new wxPanel(book);
            new wxStaticText(page, wxID_ANY, wxString::Format("Page %d", i + 1), wxPoint(10, 10));
            book->AddPage(page, kItems[i], i == 0, withImages ? i % 4 : -1);
        }
    }

    void AddBooks()
    {
        wxStaticBoxSizer *b = Box("wxNotebook");
        wxNotebook *const nb = new wxNotebook(b->GetStaticBox(), wxID_ANY, wxDefaultPosition, wxSize(-1, 120));
        AddPages(nb, false);
        Put(b, nb, 1);

        b = Box("wxListbook");
        wxListbook *const lb = new wxListbook(b->GetStaticBox(), wxID_ANY, wxDefaultPosition, wxSize(-1, 120));
        lb->AssignImageList(MakeImageList(16));
        AddPages(lb, true);
        Put(b, lb, 1);

        b = Box("wxTreebook");
        wxTreebook *const tb = new wxTreebook(b->GetStaticBox(), wxID_ANY, wxDefaultPosition, wxSize(-1, 120));
        AddPages(tb, false);
        Put(b, tb, 1);

        b = Box("wxChoicebook, wxToolbook");
        wxChoicebook *const cb = new wxChoicebook(b->GetStaticBox(), wxID_ANY, wxDefaultPosition, wxSize(-1, 50));
        AddPages(cb, false);
        Put(b, cb, 1);
        wxToolbook *const tlb = new wxToolbook(b->GetStaticBox(), wxID_ANY, wxDefaultPosition, wxSize(-1, 60));
        tlb->AssignImageList(MakeImageList(16));
        AddPages(tlb, true);
        Put(b, tlb, 1);

#if wxUSE_AUI
        b = Box("wxAuiNotebook");
        wxAuiNotebook *const aui = new wxAuiNotebook(b->GetStaticBox(), wxID_ANY, wxDefaultPosition, wxSize(-1, 120));
        for ( int i = 0; i < 3; ++i )
        {
            wxPanel *const page = new wxPanel(aui);
            new wxStaticText(page, wxID_ANY, wxString::Format("AUI page %d", i + 1), wxPoint(10, 10));
            aui->AddPage(page, kItems[i], i == 0, Art(wxART_NORMAL_FILE));
        }
        Put(b, aui, 1);
#endif
    }

    void AddContainers()
    {
        wxStaticBoxSizer *b = Box("wxSplitterWindow");
        wxSplitterWindow *const split = new wxSplitterWindow(b->GetStaticBox(), wxID_ANY, wxDefaultPosition,
                                                             wxSize(-1, 120), wxSP_3D | wxSP_LIVE_UPDATE);
        wxPanel *const first = new wxPanel(split);
        first->SetBackgroundColour(wxColour(255, 220, 220));
        new wxStaticText(first, wxID_ANY, "First pane", wxPoint(5, 5));
        wxPanel *const second = new wxPanel(split);
        second->SetBackgroundColour(wxColour(220, 220, 255));
        new wxStaticText(second, wxID_ANY, "Second pane", wxPoint(5, 5));
        split->SplitVertically(first, second, 70);
        Put(b, split, 1);

        b = Box("wxScrolledWindow");
        wxScrolledWindow *const sw = new wxScrolledWindow(b->GetStaticBox(), wxID_ANY, wxDefaultPosition,
                                                          wxSize(-1, 120), wxHSCROLL | wxVSCROLL | wxBORDER_SUNKEN);
        wxGridSizer *const buttons = new wxGridSizer(4, 2, 2);
        for ( int i = 0; i < 16; ++i )
            buttons->Add(new wxButton(sw, wxID_ANY, wxString::Format("Button %d", i + 1)));
        sw->SetSizer(buttons);
        sw->SetScrollRate(5, 5);
        sw->FitInside();
        Put(b, sw, 1);

        b = Box("wxCollapsiblePane");
        wxCollapsiblePane *const cp = new wxCollapsiblePane(b->GetStaticBox(), wxID_ANY, "Expanded");
        wxWindow *const pane = cp->GetPane();
        wxBoxSizer *const ps = new wxBoxSizer(wxVERTICAL);
        ps->Add(new wxCheckBox(pane, wxID_ANY, "Inside the pane"), 0, wxALL, 2);
        ps->Add(new wxTextCtrl(pane, wxID_ANY, "Text in the pane"), 0, wxEXPAND | wxALL, 2);
        pane->SetSizer(ps);
        cp->Expand();
        // Under GTK the pane's contents are laid out only when it is resized
        cp->SetSize(cp->GetBestSize());
        Put(b, cp);

        b = Box("Button placed at x=10");
        wxPanel *const hand = new wxPanel(b->GetStaticBox(), wxID_ANY, wxDefaultPosition, wxSize(-1, 40));
        hand->SetBackgroundColour(wxColour(255, 255, 210));
        m_fixed = new wxButton(hand, wxID_ANY, "x=10", wxPoint(10, 5), wxSize(80, -1));
        Put(b, hand, 1);
    }

    void AddPickers()
    {
        wxStaticBoxSizer *b = Box("wxCalendarCtrl");
        Put(b, new wxCalendarCtrl(b->GetStaticBox(), wxID_ANY));

        b = Box("wxGenericCalendarCtrl");
        Put(b, new wxGenericCalendarCtrl(b->GetStaticBox(), wxID_ANY));

        b = Box("Date and time pickers");
        wxWindow *p = b->GetStaticBox();
        Put(b, new wxDatePickerCtrl(p, wxID_ANY));
        Put(b, new wxDatePickerCtrl(p, wxID_ANY, wxDefaultDateTime, wxDefaultPosition, wxDefaultSize,
                                    wxDP_DROPDOWN | wxDP_SHOWCENTURY));
        Put(b, new wxTimePickerCtrl(p, wxID_ANY));

        b = Box("Other pickers");
        p = b->GetStaticBox();
        Put(b, new wxColourPickerCtrl(p, wxID_ANY, *wxRED));
        Put(b, new wxFontPickerCtrl(p, wxID_ANY));
        Put(b, new wxFilePickerCtrl(p, wxID_ANY, wxString(), "Choose a file", wxFileSelectorDefaultWildcardStr,
                                    wxDefaultPosition, wxDefaultSize, wxFLP_DEFAULT_STYLE | wxFLP_USE_TEXTCTRL));
        Put(b, new wxDirPickerCtrl(p, wxID_ANY, wxString(), "Choose a directory", wxDefaultPosition, wxDefaultSize,
                                   wxDIRP_DEFAULT_STYLE | wxDIRP_USE_TEXTCTRL));
    }

    void AddStatics()
    {
        wxStaticBoxSizer *b = Box("wxStaticText alignment");
        wxWindow *p = b->GetStaticBox();
        const struct
        {
            const char *label;
            int align;
        } alignments[] =
        {
            { "wxALIGN_LEFT",   wxALIGN_LEFT },
            { "wxALIGN_RIGHT",  wxALIGN_RIGHT },
            { "wxALIGN_CENTRE", wxALIGN_CENTRE_HORIZONTAL },
        };
        for ( const auto &a : alignments )
        {
            wxStaticText *const st = new wxStaticText(p, wxID_ANY, a.label, wxDefaultPosition, wxDefaultSize,
                                                      a.align | wxST_NO_AUTORESIZE | wxBORDER_SIMPLE);
            Put(b, st);
        }
        Put(b, Label(p, "Wrapped static text, long enough to need more than one line."));

        b = Box("wxStaticBitmap etc.");
        p = b->GetStaticBox();
        wxBoxSizer *const row = new wxBoxSizer(wxHORIZONTAL);
        row->Add(new wxStaticBitmap(p, wxID_ANY, MakeArrowBitmap()), 0, wxALL, 2);
        row->Add(new wxStaticBitmap(p, wxID_ANY, Art(wxART_INFORMATION, wxSize(32, 32))), 0, wxALL, 2);
        b->Add(row);
        Put(b, new wxStaticLine(p));
        Put(b, new wxHyperlinkCtrl(p, wxID_ANY, "www.wxwidgets.org", "https://www.wxwidgets.org"));
        Put(b, Label(p, "The arrow always points right."));
    }

    void AddFilesAndHeaders()
    {
        wxStaticBoxSizer *b = Box("wxGenericDirCtrl");
        Put(b, new wxGenericDirCtrl(b->GetStaticBox(), wxID_ANY, wxStandardPaths::Get().GetDocumentsDir(),
                                    wxDefaultPosition, wxSize(-1, 120)), 1);

        b = Box("wxFileCtrl");
        Put(b, new wxFileCtrl(b->GetStaticBox(), wxID_ANY, wxString(), wxString(), wxFileSelectorDefaultWildcardStr,
                              wxFC_DEFAULT_STYLE, wxDefaultPosition, wxSize(-1, 120)), 1);

        b = Box("wxHeaderCtrlSimple");
        wxHeaderCtrlSimple *const header = new wxHeaderCtrlSimple(b->GetStaticBox());
        header->AppendColumn(wxHeaderColumnSimple("Name", 70, wxALIGN_LEFT));
        header->AppendColumn(wxHeaderColumnSimple("Size", 50, wxALIGN_RIGHT));
        header->AppendColumn(wxHeaderColumnSimple("Kind", 50, wxALIGN_LEFT));
        header->ShowSortIndicator(0, true);
        Put(b, header);
    }

    void AddEditors()
    {
#if wxUSE_PROPGRID
        wxStaticBoxSizer *b = Box("wxPropertyGrid");
        wxPropertyGrid *const pg = new wxPropertyGrid(b->GetStaticBox(), wxID_ANY, wxDefaultPosition, wxSize(-1, 120),
                                                      wxPG_SPLITTER_AUTO_CENTER | wxPG_DEFAULT_STYLE);
        pg->Append(new wxPropertyCategory("Category"));
        pg->Append(new wxStringProperty("Name", wxPG_LABEL, "Value"));
        pg->Append(new wxIntProperty("Number", wxPG_LABEL, 42));
        pg->Append(new wxBoolProperty("Flag", wxPG_LABEL, true));
        const wxString kinds[] = { "First", "Second", "Third" };
        pg->Append(new wxEnumProperty("Choice", wxPG_LABEL, wxArrayString(WXSIZEOF(kinds), kinds)));
        Put(b, pg, 1);
#endif

#if wxUSE_HTML
        {
            wxStaticBoxSizer *hb = Box("wxHtmlWindow");
            wxHtmlWindow *const html = new wxHtmlWindow(hb->GetStaticBox(), wxID_ANY, wxDefaultPosition, wxSize(-1, 120));
            html->SetPage("<html><body><p><b>HTML</b> paragraph with <i>italic</i> text that wraps over "
                          "several lines.</p><ul><li>First</li><li>Second</li></ul>"
                          "<p align=right>align=right</p></body></html>");
            Put(hb, html, 1);
        }
#endif

#if wxUSE_STC
        {
            wxStaticBoxSizer *sb = Box("wxStyledTextCtrl");
            wxStyledTextCtrl *const stc = new wxStyledTextCtrl(sb->GetStaticBox(), wxID_ANY, wxDefaultPosition,
                                                               wxSize(-1, 120));
            stc->SetMarginType(0, wxSTC_MARGIN_NUMBER);
            stc->SetMarginWidth(0, 30);
            stc->SetText("int main()\n{\n    return 0;\n}\n");
            Put(sb, stc, 1);
        }
#endif

#if wxUSE_RICHTEXT
        {
            wxStaticBoxSizer *rb = Box("wxRichTextCtrl");
            wxRichTextCtrl *const rich = new wxRichTextCtrl(rb->GetStaticBox(), wxID_ANY, wxString(),
                                                            wxDefaultPosition, wxSize(-1, 120), wxRE_MULTILINE);
            rich->BeginBold();
            rich->WriteText("Rich text");
            rich->EndBold();
            rich->WriteText(" with a bold start, wrapping over more than one line.");
            Put(rb, rich, 1);
        }
#endif
    }

    void AddDrawn()
    {
        wxStaticBoxSizer *b = Box("wxPaintDC (click)");
        Put(b, new DrawnPanel(b->GetStaticBox(), false, "wxPaintDC"), 1);

        b = Box("wxBufferedPaintDC");
        Put(b, new DrawnPanel(b->GetStaticBox(), true, "wxBufferedPaintDC"), 1);
    }

    void AddBars()
    {
        wxStaticBoxSizer *b = Box("wxBannerWindow");
        wxBannerWindow *const banner = new wxBannerWindow(b->GetStaticBox(), wxTOP);
        banner->SetText("Banner", "Message text");
        Put(b, banner, 1);

        b = Box("wxInfoBar");
        wxInfoBar *const info = new wxInfoBar(b->GetStaticBox());
        info->ShowMessage("Info bar", wxICON_INFORMATION);
        Put(b, info, 1);
    }

    wxPanel *m_panel = nullptr;
    wxNotebook *m_tabs = nullptr;
    wxPanel *m_page = nullptr;
    wxFlexGridSizer *m_grid = nullptr;
    wxButton *m_fixed = nullptr;
    int m_cells = 0;
};

} // anonymous namespace

namespace
{

void RunAllWidgets(bool rtl, bool smallVariant)
{
    Frame *const frame = new Frame(rtl, smallVariant);
    frame->Show();

    wxGUIEventLoop loop;
    frame->Bind(wxEVT_CLOSE_WINDOW, [&loop](wxCloseEvent &event)
    {
        loop.ScheduleExit();
        event.Skip();
    });
    frame->CallAfter([frame]() { frame->Report("at start"); });
    loop.Run();
}

} // anonymous namespace

TEST_CASE("RTL::AllWidgets", "[.][interactive]")
{
    RunAllWidgets(false, false);
}

TEST_CASE("RTL::AllWidgets::RTL", "[.][interactive]")
{
    RunAllWidgets(true, false);
}

TEST_CASE("RTL::AllWidgets::Small", "[.][interactive]")
{
    RunAllWidgets(false, true);
}

TEST_CASE("RTL::AllWidgets::Small::RTL", "[.][interactive]")
{
    RunAllWidgets(true, true);
}

#endif // wxUSE_xxx
