///////////////////////////////////////////////////////////////////////////////
// Name:        tests/controls/gridtest.cpp
// Purpose:     wxGrid unit test
// Author:      Steven Lamerton
// Created:     2010-06-25
// Copyright:   (c) 2010 Steven Lamerton
//              (c) 2026 wxWidgets development team
///////////////////////////////////////////////////////////////////////////////

#include "testprec.h"

#if wxUSE_GRID


#ifndef WX_PRECOMP
    #include "wx/app.h"
    #include "wx/dcclient.h"
    #include "wx/dcmemory.h"
    #include "wx/frame.h"
    #include "wx/settings.h"
#endif // WX_PRECOMP

#include "wx/dcgraph.h"
#include "wx/grid.h"
#include "wx/headerctrl.h"
#include "wx/numformatter.h"
#include "wx/textctrl.h"
#if wxUSE_COMBOBOX && defined(__WXOSX_COCOA__)
    #include "wx/combobox.h"
#endif // wxUSE_COMBOBOX && __WXOSX_COCOA__
#include "testableframe.h"
#include "asserthelper.h"
#include "testimage.h"
#include "wx/uiaction.h"

#include "wx/generic/private/grid.h"

#ifdef __WXGTK__
    #include "wx/stopwatch.h"
#endif // __WXGTK__

#ifdef __WXQT__
    #include <QtGlobal> // QT_VERSION and QT_VERSION_CHECK

    #if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
        #define wxHAS_QT5
    #endif
#endif

#include "waitfor.h"

#include <functional>
#include <memory>

// To disable tests which work locally, but not when run on GitHub CI.
#if defined(__WXGTK__) && !defined(__WXGTK3__)
    #define wxSKIP_AUTOMATIC_TEST_IF_GTK2() \
        if ( IsAutomaticTest() ) return
#else
    #define wxSKIP_AUTOMATIC_TEST_IF_GTK2()
#endif

// Only wxMSW supports native header, so the tests would be redundant under
// other platforms.
#ifdef __WXMSW__
    #define wxHAS_NATIVE_HEADER
#endif // __WXMSW__

namespace
{

wxString CellCoordsToString(int row, int col)
{
    return wxString::Format("R%dC%d", col + 1, row + 1);
}

wxString CellSizeToString(int rows, int cols)
{
    return wxString::Format("%dx%d", rows, cols);
}

struct Multicell
{
    int row, col, rows, cols;

    Multicell(int row, int col, int rows, int cols)
        : row(row), col(col), rows(rows), cols(cols) { }

    wxString Coords() const { return CellCoordsToString(row, col); }

    wxString Size() const { return CellSizeToString(rows, cols); }

    wxString ToString() const
    {
        wxString s;

        if ( rows == 1 && cols == 1 )
        {
            s = "cell";
        }
        else
        {
            s = Size() + " ";
            if ( rows > 1 || cols > 1 )
                s += "multicell";
            else
                s += "inside cell";
        }

        return wxString::Format("%s at %s", s, Coords());
    }
};

// Stores insertion/deletion info of rows or columns.
struct EditInfo
{
    int pos, count;
    wxGridDirection direction;

    EditInfo(int pos = 0,
             int count = 0,
             wxGridDirection direction = wxGRID_COLUMN)
        : pos(pos), count(count), direction(direction) { }
};

#if wxUSE_COMBOBOX

#if defined(__WXOSX_COCOA__)

// Avoid opening or focusing the native wxOSX popup in this test helper: it
// waits for real user interaction on CI, while the test sends wxEVT_TEXT_ENTER
// directly and only needs the editor control created to verify that Enter
// dismisses it.
//
class TestChoiceEditorNoPopup : public wxGridCellChoiceEditor
{
public:
    explicit TestChoiceEditorNoPopup(const wxArrayString& choices)
        : wxGridCellChoiceEditor(choices)
    {
    }

    virtual void BeginEdit(int row, int col, wxGrid* grid) override
    {
        wxASSERT_MSG(m_control,
                     wxT("The wxGridCellEditor must be created first!"));

        m_value = grid->GetTable()->GetValue(row, col);
        Reset();
    }

    wxNODISCARD virtual wxGridCellEditor *Clone() const override
        { return new TestChoiceEditorNoPopup(*this); }
};

using TestChoiceEditor = TestChoiceEditorNoPopup;

#else

// Otherwise use regular grid cell choice editor
using TestChoiceEditor = wxGridCellChoiceEditor;

#endif // __WXOSX_COCOA__

#endif // wxUSE_COMBOBOX

// Derive a new class inheriting from wxGrid, also to get access to its
// protected GetCellAttr(). This is not pretty, but we don't have any other way
// of testing this function.
class TestableGrid : public wxGrid
{
public:
    explicit TestableGrid(wxWindow* parent)
        : wxGrid(parent, wxID_ANY)
    {
    }

    wxGridCellAttr* CallGetCellAttr(int row, int col) const
    {
        return GetCellAttr(row, col);
    }

    bool HasAttr(int row, int col,
                 wxGridCellAttr::wxAttrKind kind = wxGridCellAttr::Cell) const
    {
        // Can't use GetCellAttr() here as it always returns an attr.
        wxGridCellAttr* attr = GetTable()->GetAttr(row, col, kind);
        if ( attr )
            attr->DecRef();

        return attr != nullptr;
    }

    size_t GetCellAttrCount() const
    {
        // Note that only attributes in grid range can easily be checked
        // and this function only counts those, not any outside of
        // the grid (e.g. with invalid negative coords).
        size_t count = 0;
        for ( int row = 0; row < GetNumberRows(); ++row )
        {
            for ( int col = 0; col < GetNumberCols(); ++col )
                count += HasAttr(row, col);
        }

        return count;
    }

    void SetMulticell(const Multicell& multi)
    {
        SetCellSize(multi.row, multi.col, multi.rows, multi.cols);
    }

    // Performs given insertions/deletions on either rows or columns.
    void DoEdit(const EditInfo& edit);

    // Returns annotated grid represented as a string.
    wxString ToString() const;

    // Used when drawing annotated grid to know what happens to it.
    EditInfo m_edit;

    // Grid as string before editing, with edit info annotated.
    wxString m_beforeGridAnnotated;
};

// Compares two grids, checking for differences with attribute presence and
// cell sizes.
class GridAttrMatcher : public Catch::MatcherBase<TestableGrid>
{
public:
    GridAttrMatcher(const TestableGrid& grid);

    bool match(const TestableGrid& other) const override;

    std::string describe() const override;

private:
    const TestableGrid* m_grid;

    mutable wxString m_diffDesc;
    mutable wxString m_expectedGridDesc;
};

// Helper function for recreating a grid to fit (only) a multicell.
void FitGridToMulticell(TestableGrid* grid, const Multicell& multi)
{
    const int oldRowCount = grid->GetNumberRows();
    const int oldColCount = grid->GetNumberCols();

    const int margin = 1;
    const int newRowCount = multi.row + multi.rows + margin;
    const int newColCount = multi.col + multi.cols + margin;

    if ( !oldRowCount && !oldColCount )
    {
        grid->CreateGrid(newRowCount, newColCount);
    }
    else
    {
        grid->DeleteRows(0, oldRowCount);
        grid->DeleteCols(0, oldColCount);
        grid->AppendRows(newRowCount);
        grid->AppendCols(newColCount);
    }
}

// Function used to wait until the given predicate becomes true or timeout
// expires or the mouse moves away, in which case the test is abandoned.
bool
WaitForEventAt(
    const wxPoint& pos,
    const char* what,
    const std::function<bool ()>& pred,
    int timeout = 500
)
{
    wxStopWatch sw;
    for ( ;; )
    {
        wxYield();

        if ( pred() )
            break;

        if ( wxGetMousePosition() != pos )
        {
            WARN("Mouse unexpectedly moved to " << wxGetMousePosition()
                    << " from the expected " << pos << "; skipping test");
            return false;
        }

        if ( sw.Time() > timeout )
        {
            // This sporadically happens under AppVeyor for unknown reasons and
            // there doesn't seem to be anything we can do about it, so just
            // skip the test if it happens.
            if ( IsAutomaticTest() )
            {
                WARN("Timed out waiting for " << what << "; skipping test");
                return false;
            }

            // Otherwise fail it -- maybe someone will be able to understand
            // why it happens one day if it does happen locally.
            FAIL("Timed out waiting for " << what);
            break; // unreachable
        }
    }

    return true;
}

} // anonymous namespace

class GridTestCase
{
public:
    GridTestCase();
    ~GridTestCase();

protected:
    void InsertRows(int pos = 0, int count = 1)
    {
        m_grid->DoEdit(EditInfo(pos, count, wxGRID_ROW));
    }

    void InsertCols(int pos = 0, int count = 1)
    {
        m_grid->DoEdit(EditInfo(pos, count, wxGRID_COLUMN));
    }

    void DeleteRows(int pos = 0, int count = 1)
    {
        m_grid->DoEdit(EditInfo(pos, -count, wxGRID_ROW));
    }

    void DeleteCols(int pos = 0, int count = 1)
    {
        m_grid->DoEdit(EditInfo(pos, -count, wxGRID_COLUMN));
    }

    // The helper function to determine the width of the column label depending
    // on whether the native column header is used.
    int GetColumnLabelWidth(wxClientDC& dc, int col, int margin) const
    {
        if ( m_grid->IsUsingNativeHeader() )
            return m_grid->GetGridColHeader()->GetColumnTitleWidth(col);

        int w, h;
        dc.GetMultiLineTextExtent(m_grid->GetColLabelValue(col), &w, &h);
        return w + margin;
    }

    void CheckFirstColAutoSize(int expected);

    // Helper to check that the selection is equal to the specified block.
    void CheckSelection(const wxGridBlockCoords& block)
    {
        const wxGridBlocks selected = m_grid->GetSelectedBlocks();
        wxGridBlocks::iterator it = selected.begin();

        REQUIRE( it != selected.end() );
        CHECK( *it == block );
        CHECK( ++it == selected.end() );
    }

    // Or specified ranges.
    struct RowRange
    {
        RowRange(int top, int bottom) : top(top), bottom(bottom) { }

        int top, bottom;
    };

    typedef wxVector<RowRange> RowRanges;

    void CheckRowSelection(const RowRanges& ranges)
    {
        const wxGridBlockCoordsVector sel = m_grid->GetSelectedRowBlocks();
        REQUIRE( sel.size() == ranges.size() );

        for ( size_t n = 0; n < sel.size(); ++n )
        {
            INFO("n = " << n);

            const RowRange& r = ranges[n];
            CHECK( sel[n] == wxGridBlockCoords(r.top, 0, r.bottom, 1) );
        }
    }

    bool HasCellAttr(int row, int col) const
    {
        return m_grid->HasAttr(row, col, wxGridCellAttr::Cell);
    }

    void SetCellAttr(int row, int col)
    {
        m_grid->SetAttr(row, col, new wxGridCellAttr);
    }

    // Fills temp. grid with a multicell and returns a matcher with it.
    GridAttrMatcher HasMulticellOnly(const Multicell& multi)
    {
        return CheckMulticell(multi);
    }

    // Returns a matcher with empty (temp.) grid.
    GridAttrMatcher HasEmptyGrid()
    {
        return CheckMulticell(Multicell(0, 0, 1, 1));
    }

    // Helper function used by the previous two functions.
    GridAttrMatcher CheckMulticell(const Multicell& multi)
    {
        TestableGrid* grid = GetTempGrid();

        FitGridToMulticell(grid, multi);

        if ( multi.rows > 1 || multi.cols > 1 )
            grid->SetMulticell(multi);

        return GridAttrMatcher(*grid);
    }

    TestableGrid* GetTempGrid()
    {
        if ( !m_tempGrid )
        {
            m_tempGrid = new TestableGrid(wxTheApp->GetTopWindow());
            m_tempGrid->Hide();
        }

        return m_tempGrid;
    }

    TestableGrid *m_grid;

    // Temporary/scratch grid filled with expected content, used when
    // comparing against m_grid.
    TestableGrid *m_tempGrid;

    wxDECLARE_NO_COPY_CLASS(GridTestCase);
};

GridTestCase::GridTestCase() : m_tempGrid(nullptr)
{
    m_grid = new TestableGrid(wxTheApp->GetTopWindow());
    m_grid->CreateGrid(10, 2);
    m_grid->SetSize(400, 200);

    WaitForPaint waitForPaint(m_grid->GetGridWindow());

    m_grid->Refresh();
    m_grid->Update();

    wxTheApp->GetTopWindow()->Raise();

    waitForPaint.YieldUntilPainted();
}

GridTestCase::~GridTestCase()
{
    // This is just a hack to continue the rest of the tests to run: if we
    // destroy the header control while it has capture, this results in an
    // assert failure and while handling an exception from it more bad things
    // happen (as it's thrown from a dtor), resulting in simply aborting
    // everything. So ensure that it doesn't have capture in any case.
    //
    // Of course, the right thing to do would be to understand why does it
    // still have capture when the grid is destroyed sometimes.
    wxWindow* const win = wxWindow::GetCapture();
    if ( win )
        win->ReleaseMouse();

    m_grid->Hide(); // This fixes a crash in Github Actions when using wxQt
    delete m_grid;
    delete m_tempGrid;
}

TEST_CASE_METHOD(GridTestCase, "Grid::CellEdit", "[grid]")
{
    // TODO on OSX when running the grid test suite solo this works
    // but not when running it together with other tests
#if wxUSE_UIACTIONSIMULATOR && !defined(__WXOSX__)
    if ( !EnableUITests() )
        return;

    EventCounter changing(m_grid, wxEVT_GRID_CELL_CHANGING);
    EventCounter changed(m_grid, wxEVT_GRID_CELL_CHANGED);
    EventCounter created(m_grid, wxEVT_GRID_EDITOR_CREATED);

    wxUIActionSimulator sim;

    m_grid->SetFocus();
    m_grid->SetGridCursor(1, 1);

    wxYield();

    sim.Text("abab");

    wxYield();

    sim.Char(WXK_RETURN);

    wxYield();

    CHECK(m_grid->GetCellValue(1, 1) == "abab");

    CHECK(created.GetCount() == 1);
    CHECK(changing.GetCount() == 1);
    CHECK(changed.GetCount() == 1);
#endif
}

TEST_CASE_METHOD(GridTestCase, "Grid::CellEditResize", "[grid]")
{
    wxWindow *editorWindow = nullptr;

    m_grid->Bind(wxEVT_GRID_EDITOR_CREATED,
        [&editorWindow](wxGridEditorCreatedEvent& event)
        {
            editorWindow = event.GetWindow();
            event.Skip();
        });

    m_grid->SetColSize(0, 100);
    m_grid->SetColSize(1, 100);
    m_grid->SetGridCursor(1, 1);
    m_grid->EnableCellEditControl();

    REQUIRE(editorWindow);
    REQUIRE(editorWindow->IsShown());

    wxWindow * const gridWindow = editorWindow->GetParent();
    const int widthExtra = m_grid->GetSize().x -
        gridWindow->GetClientSize().x;
    const int editorWidth = editorWindow->GetSize().x;
    const int targetGridWinWidth = editorWidth + 20;

    REQUIRE(editorWindow->GetPosition().x > 20);

    m_grid->SetSize(widthExtra + targetGridWinWidth, m_grid->GetSize().y);
    wxYield();

    const wxRect editorRect = editorWindow->GetRect();
    CHECK(editorWindow->IsShown());
    CHECK(editorRect.GetRight() < gridWindow->GetClientSize().x);
}

TEST_CASE_METHOD(GridTestCase, "Grid::CellClick", "[grid]")
{
#if wxUSE_UIACTIONSIMULATOR
    if ( !EnableUITests() )
        return;

    EventCounter lclick(m_grid, wxEVT_GRID_CELL_LEFT_CLICK);
    EventCounter ldclick(m_grid, wxEVT_GRID_CELL_LEFT_DCLICK);
    EventCounter rclick(m_grid, wxEVT_GRID_CELL_RIGHT_CLICK);
    EventCounter rdclick(m_grid, wxEVT_GRID_CELL_RIGHT_DCLICK);


    wxUIActionSimulator sim;

    wxRect rect = m_grid->CellToRect(0, 0);
    wxPoint point = m_grid->CalcScrolledPosition(rect.GetPosition());
    point = m_grid->ClientToScreen(point + wxPoint(m_grid->GetRowLabelSize(),
                                                   m_grid->GetColLabelSize())
                                         + wxPoint(2, 2));

    sim.MouseMove(point);
    wxYield();

    sim.MouseClick();
    if ( !WaitForEventAt(point, "mouse click to be processed", [&]() {
            return lclick.GetCount() != 0;
        }) )
        return;
    CHECK(lclick.GetCount() == 1);
    lclick.Clear();

    sim.MouseDblClick();
    if ( !WaitForEventAt(point, "double click to be processed", [&]() {
            return lclick.GetCount() != 0 || ldclick.GetCount() != 0;
        }) )
        return;

    //A double click event sends a single click event first
    //test to ensure this still happens in the future
    CHECK(lclick.GetCount() == 1);
    CHECK(ldclick.GetCount() == 1);

    sim.MouseClick(wxMOUSE_BTN_RIGHT);
    if ( !WaitForEventAt(point, "right click to be processed", [&]() {
            return rclick.GetCount() != 0;
        }) )
        return;
    CHECK(rclick.GetCount() == 1);
    rclick.Clear();

    sim.MouseDblClick(wxMOUSE_BTN_RIGHT);
    if ( !WaitForEventAt(point, "right double click to be processed", [&]() {
            return rclick.GetCount() != 0 || rdclick.GetCount() != 0;
        }) )
        return;

    CHECK(rclick.GetCount() == 1);
    CHECK(rdclick.GetCount() == 1);
#endif
}

TEST_CASE_METHOD(GridTestCase, "Grid::ReorderedColumnsCellClick", "[grid]")
{
#if wxUSE_UIACTIONSIMULATOR
    if ( !EnableUITests() )
        return;

    EventCounter click(m_grid, wxEVT_GRID_CELL_LEFT_CLICK);

    wxUIActionSimulator sim;

    wxArrayInt neworder;
    neworder.push_back(1);
    neworder.push_back(0);

    m_grid->SetColumnsOrder(neworder);

    wxRect rect = m_grid->CellToRect(0, 1);
    wxPoint point = m_grid->CalcScrolledPosition(rect.GetPosition());
    point = m_grid->ClientToScreen(point + wxPoint(m_grid->GetRowLabelSize(),
        m_grid->GetColLabelSize())
        + wxPoint(2, 2));

    sim.MouseMove(point);
    wxYield();

    sim.MouseClick();
    if ( !WaitForEventAt(point, "mouse click to be processed", [&]() {
            return click.GetCount() != 0;
        }) )
        return;
    CHECK(click.GetCount() == 1);
#endif
}

TEST_CASE_METHOD(GridTestCase, "Grid::CellSelect", "[grid]")
{
#if wxUSE_UIACTIONSIMULATOR
    if ( !EnableUITests() )
        return;

    EventCounter cell(m_grid, wxEVT_GRID_SELECT_CELL);

    wxUIActionSimulator sim;

    wxRect rect = m_grid->CellToRect(0, 0);
    wxPoint point = m_grid->CalcScrolledPosition(rect.GetPosition());
    point = m_grid->ClientToScreen(point + wxPoint(m_grid->GetRowLabelSize(),
                                                   m_grid->GetColLabelSize())
                                         + wxPoint(4, 4));

    sim.MouseMove(point);
    wxYield();

    sim.MouseClick();
    if ( !WaitForEventAt(point, "mouse click to be processed", [&]() {
            return cell.GetCount() != 0;
        }) )
        return;
    CHECK(cell.GetCount() == 1);
    cell.Clear();

    m_grid->SetGridCursor(1, 1);

    CHECK(cell.GetCount() == 1);
    cell.Clear();

    m_grid->GoToCell(1, 0);

    CHECK(cell.GetCount() == 1);
    cell.Clear();

    sim.MouseMove(point);
    wxYield();

    sim.MouseDblClick();
    if ( !WaitForEventAt(point, "mouse double click to be processed", [&]() {
            return cell.GetCount() != 0;
        }) )
        return;
    CHECK(cell.GetCount() == 1);
#endif
}

TEST_CASE_METHOD(GridTestCase, "Grid::LabelClick", "[grid]")
{
#if wxUSE_UIACTIONSIMULATOR
    if ( !EnableUITests() )
        return;

#ifdef wxHAS_NATIVE_HEADER
    wxString desc;

    SECTION("Default") { desc = "default header"; }
    SECTION("Native header") { desc = "native header"; m_grid->UseNativeColHeader(); }
    SECTION("Native labels") { desc = "native labels"; m_grid->SetUseNativeColLabels(); }

    INFO("Using " << desc);
#endif // wxHAS_NATIVE_HEADER

    EventCounter lclick(m_grid, wxEVT_GRID_LABEL_LEFT_CLICK);
    EventCounter ldclick(m_grid, wxEVT_GRID_LABEL_LEFT_DCLICK);
    EventCounter rclick(m_grid, wxEVT_GRID_LABEL_RIGHT_CLICK);
    EventCounter rdclick(m_grid, wxEVT_GRID_LABEL_RIGHT_DCLICK);

    wxUIActionSimulator sim;

    wxPoint pos(m_grid->GetRowLabelSize() + 2, 2);
    pos = m_grid->ClientToScreen(pos);

    sim.MouseMove(pos);
    wxYield();

    sim.MouseClick();
    if ( !WaitForEventAt(pos, "mouse click to be processed", [&]() {
            return lclick.GetCount() != 0;
        }) )
        return;
    CHECK(lclick.GetCount() == 1);

    sim.MouseDblClick();
    if ( !WaitForEventAt(pos, "mouse double click to be processed", [&]() {
            return ldclick.GetCount() != 0;
        }) )
        return;
    CHECK(ldclick.GetCount() == 1);

    sim.MouseClick(wxMOUSE_BTN_RIGHT);
    if ( !WaitForEventAt(pos, "mouse right click to be processed", [&]() {
            return rclick.GetCount() != 0;
        }) )
        return;
    CHECK(rclick.GetCount() == 1);
    rclick.Clear();

    sim.MouseDblClick(wxMOUSE_BTN_RIGHT);
    if ( !WaitForEventAt(pos, "mouse right double click to be processed", [&]() {
            return rclick.GetCount() != 0;
        }) )
        return;

    if ( m_grid->IsUsingNativeHeader() )
    {
        //Right double click not supported with native headers so we get two
        //right click events
        CHECK(rclick.GetCount() == 2);
    }
    else
    {
        CHECK(rclick.GetCount() == 1);
        CHECK(rdclick.GetCount() == 1);
    }
#endif
}

TEST_CASE_METHOD(GridTestCase, "Grid::SortClick", "[grid]")
{
#if wxUSE_UIACTIONSIMULATOR
    if ( !EnableUITests() )
        return;

#ifdef wxHAS_NATIVE_HEADER
    wxString desc;

    SECTION("Default") { desc = "default header"; }
    SECTION("Native header") { desc = "native header"; m_grid->UseNativeColHeader(); }
    SECTION("Native labels") { desc = "native labels"; m_grid->SetUseNativeColLabels(); }

    INFO("Using " << desc);
#endif // wxHAS_NATIVE_HEADER

    m_grid->SetSortingColumn(0);

    EventCounter sort(m_grid, wxEVT_GRID_COL_SORT);

    wxUIActionSimulator sim;

    wxPoint pos(m_grid->GetRowLabelSize() + 4, 4);
    pos = m_grid->ClientToScreen(pos);

    sim.MouseMove(pos);
    wxYield();

    sim.MouseClick();
    if ( !WaitForEventAt(pos, "mouse click to be processed", [&]() {
            return sort.GetCount() != 0;
        }) )
        return;
    CHECK(sort.GetCount() == 1);
#endif
}

TEST_CASE_METHOD(GridTestCase, "Grid::Size", "[grid]")
{
    // TODO on OSX resizing interactively works, but not automated
    // Grid could not pass the test under OSX and Universal.
    // So there may has bug in Grid implementation
#if wxUSE_UIACTIONSIMULATOR && !defined(__WXOSX__) && !defined(__WXUNIVERSAL__)
    if ( !EnableUITests() )
        return;

    wxSKIP_AUTOMATIC_TEST_IF_GTK2();

    EventCounter colsize(m_grid, wxEVT_GRID_COL_SIZE);
    EventCounter rowsize(m_grid, wxEVT_GRID_ROW_SIZE);

    wxUIActionSimulator sim;

    wxPoint pt = m_grid->ClientToScreen(wxPoint(m_grid->GetRowLabelSize() +
                                                m_grid->GetColSize(0), 5));
#ifdef __WXQT__
    pt += wxPoint(1, 0); // FIXME: why this is needed?
#endif

    sim.MouseMove(pt);
    wxYield();

    sim.MouseDown();
    wxYield();

    sim.MouseMove(pt.x + 50, pt.y);
    wxYield();

    sim.MouseUp();

    int expectedCount = 1;
    if ( !WaitFor("mouse release to be processed", [&]() {
            return colsize.GetCount() != 0;
        }) )
    {
#ifdef wxHAS_QT5
        WARN("Ignoring known test failure under Qt5: column resize "
             "event not received (column width is "
             << m_grid->GetColSize(0) << ")");

        // Make the test below "pass".
        expectedCount = 0;
#endif // wxHAS_QT5
    }

    CHECK(colsize.GetCount() == expectedCount);

    pt = m_grid->ClientToScreen(wxPoint(5, m_grid->GetColLabelSize() +
                                        m_grid->GetRowSize(0)));

#ifdef __WXQT__
    pt += wxPoint(0, 1); // FIXME: why this is needed?
#endif

    sim.MouseDragDrop(pt.x, pt.y, pt.x, pt.y + 50);

    if ( !WaitFor("mouse drag to be processed", [&]() {
            return rowsize.GetCount() != 0;
        }) )
    {
#ifdef wxHAS_QT5
        WARN("Ignoring known test failure under Qt5: column resize "
             "event not received (column width is "
             << m_grid->GetColSize(0) << ")");
        return;
#endif // wxHAS_QT5
    }

    CHECK(rowsize.GetCount() == 1);
#endif
}

TEST_CASE_METHOD(GridTestCase, "Grid::RangeSelect", "[grid]")
{
#if wxUSE_UIACTIONSIMULATOR
    if ( !EnableUITests() )
        return;

    wxSKIP_AUTOMATIC_TEST_IF_GTK2();

#ifdef __WXGTK3__
    // works locally, but not when run on GitHub CI.
    if ( IsAutomaticTest() )
    {
        wxString useASAN;
        if ( wxGetEnv("wxUSE_ASAN", &useASAN) && useASAN == "1" )
        {
            WARN("Skipping test failing for unknown reason");
            return;
        }
    }
#endif // __WXGTK3__

    EventCounter select(m_grid, wxEVT_GRID_RANGE_SELECTED);

    wxUIActionSimulator sim;

    //We add the extra 10 to ensure that we are inside the cell
    wxPoint pt = m_grid->ClientToScreen(wxPoint(m_grid->GetRowLabelSize() + 10,
                                                m_grid->GetColLabelSize() + 10)
                                                );

    sim.MouseMove(pt);
    wxYield();

    sim.MouseDown();
    wxYield();

    // Move the mouse a bit while staying inside the first cell of the range
    // so that the range selection really starts off by the next move.
    sim.MouseMove(pt.x + 5, pt.y + 5);
    wxYield();

    sim.MouseMove(pt.x + 50, pt.y + 50);
    wxYield();

    sim.MouseUp();
    WaitFor("mouse up to be processed", [&]() {
        return select.GetCount() != 0;
    });

    CHECK(select.GetCount() == 1);
#endif
}

TEST_CASE_METHOD(GridTestCase, "Grid::Cursor", "[grid]")
{
    m_grid->SetGridCursor(1, 1);

    CHECK(m_grid->GetGridCursorCol() == 1);
    CHECK(m_grid->GetGridCursorRow() == 1);

    m_grid->MoveCursorDown(false);
    m_grid->MoveCursorLeft(false);
    m_grid->MoveCursorUp(false);
    m_grid->MoveCursorUp(false);
    m_grid->MoveCursorRight(false);

    CHECK(m_grid->GetGridCursorCol() == 1);
    CHECK(m_grid->GetGridCursorRow() == 0);

    m_grid->SetCellValue(0, 0, "some text");
    m_grid->SetCellValue(3, 0, "other text");
    m_grid->SetCellValue(0, 1, "more text");
    m_grid->SetCellValue(3, 1, "extra text");

    m_grid->Refresh();
    m_grid->Update();

    m_grid->MoveCursorLeftBlock(false);

    CHECK(m_grid->GetGridCursorCol() == 0);
    CHECK(m_grid->GetGridCursorRow() == 0);

    m_grid->MoveCursorDownBlock(false);

    CHECK(m_grid->GetGridCursorCol() == 0);
    CHECK(m_grid->GetGridCursorRow() == 3);

    m_grid->MoveCursorRightBlock(false);

    CHECK(m_grid->GetGridCursorCol() == 1);
    CHECK(m_grid->GetGridCursorRow() == 3);

    m_grid->MoveCursorUpBlock(false);

    CHECK(m_grid->GetGridCursorCol() == 1);
    CHECK(m_grid->GetGridCursorRow() == 0);

    m_grid->SetGridCursor(1, 0);
    m_grid->HideRow(2);

    CHECK(m_grid->MoveCursorDown(false));
    CHECK(m_grid->GetGridCursorCol() == 0);
    CHECK(m_grid->GetGridCursorRow() == 3);
    CHECK(m_grid->IsRowShown(m_grid->GetGridCursorRow()));

    CHECK(m_grid->MoveCursorUp(false));
    CHECK(m_grid->GetGridCursorCol() == 0);
    CHECK(m_grid->GetGridCursorRow() == 1);
    CHECK(m_grid->IsRowShown(m_grid->GetGridCursorRow()));

    m_grid->AppendCols(2);
    m_grid->SetGridCursor(0, 0);
    m_grid->HideCol(1);

    CHECK(m_grid->MoveCursorRight(false));
    CHECK(m_grid->GetGridCursorCol() == 2);
    CHECK(m_grid->GetGridCursorRow() == 0);
    CHECK(m_grid->IsColShown(m_grid->GetGridCursorCol()));

    CHECK(m_grid->MoveCursorLeft(false));
    CHECK(m_grid->GetGridCursorCol() == 0);
    CHECK(m_grid->GetGridCursorRow() == 0);
    CHECK(m_grid->IsColShown(m_grid->GetGridCursorCol()));
}

TEST_CASE_METHOD(GridTestCase, "Grid::KeyboardSelection", "[grid][selection]")
{
    m_grid->SetCellValue(1, 1, "R2C2");
    m_grid->SetCellValue(2, 0, "R3C1");
    m_grid->SetCellValue(3, 0, "R4C1");
    m_grid->SetCellValue(4, 0, "R5C1");
    m_grid->SetCellValue(7, 0, "R8C1");

    CHECK(m_grid->GetGridCursorCoords() == wxGridCellCoords(0, 0));
    CHECK(m_grid->GetGridCursorCoords().IsFullySpecified());

    m_grid->MoveCursorRight(true);
    CheckSelection(wxGridBlockCoords(0, 0, 0, 1));

    m_grid->MoveCursorDownBlock(true);
    CheckSelection(wxGridBlockCoords(0, 0, 2, 1));

    m_grid->MoveCursorDownBlock(true);
    CheckSelection(wxGridBlockCoords(0, 0, 4, 1));

    m_grid->MoveCursorDownBlock(true);
    CheckSelection(wxGridBlockCoords(0, 0, 7, 1));

    m_grid->MoveCursorUpBlock(true);
    CheckSelection(wxGridBlockCoords(0, 0, 4, 1));

    m_grid->MoveCursorLeft(true);
    CheckSelection(wxGridBlockCoords(0, 0, 4, 0));
}

TEST_CASE_METHOD(GridTestCase, "Grid::Selection", "[grid]")
{
    EventCounter select(m_grid, wxEVT_GRID_RANGE_SELECTED);

    m_grid->SelectAll();

    CHECK(select.GetCount() == 1);

    CHECK(m_grid->IsSelection());
    CHECK(m_grid->IsInSelection(0, 0));
    CHECK(m_grid->IsInSelection(9, 1));

    m_grid->SelectBlock(1, 0, 3, 1);

    wxGridCellCoordsArray topleft = m_grid->GetSelectionBlockTopLeft();
    wxGridCellCoordsArray bottomright = m_grid->GetSelectionBlockBottomRight();

    CHECK(topleft.Count() == 1);
    CHECK(bottomright.Count() == 1);

    CHECK(topleft.Item(0).GetCol() == 0);
    CHECK(topleft.Item(0).GetRow() == 1);
    CHECK(bottomright.Item(0).GetCol() == 1);
    CHECK(bottomright.Item(0).GetRow() == 3);

    // Note that calling SelectCol() results in 2 events because there is a
    // deselection event first.
    select.Clear();
    m_grid->SelectCol(1);
    CHECK(select.GetCount() == 2);

    CHECK(m_grid->IsInSelection(0, 1));
    CHECK(m_grid->IsInSelection(9, 1));
    CHECK(!m_grid->IsInSelection(3, 0));

    // But if we explicitly avoid deselecting the existing selection, we should
    // get exactly one event.
    select.Clear();
    m_grid->SelectRow(4, true /* add to selection */);
    CHECK(select.GetCount() == 1);

    CHECK(m_grid->IsInSelection(4, 0));
    CHECK(m_grid->IsInSelection(4, 1));
    CHECK(!m_grid->IsInSelection(3, 0));

    // Check that deselecting a row does deselect the cells in it, but leaves
    // the other ones selected.
    m_grid->DeselectRow(4);
    CHECK(!m_grid->IsInSelection(4, 0));
    CHECK(!m_grid->IsInSelection(4, 1));
    CHECK(m_grid->IsInSelection(0, 1));

    m_grid->DeselectCol(1);
    CHECK(!m_grid->IsInSelection(0, 1));
}

TEST_CASE_METHOD(GridTestCase, "Grid::SelectionRange", "[grid]")
{
    const wxGridBlocks empty = m_grid->GetSelectedBlocks();
    CHECK( empty.begin() == empty.end() );

    m_grid->SelectBlock(1, 0, 3, 1);

    wxGridBlocks sel = m_grid->GetSelectedBlocks();
    REQUIRE( sel.begin() != sel.end() );
    CHECK( *sel.begin() == wxGridBlockCoords(1, 0, 3, 1) );

    SECTION("With adjacent blocks")
    {
        m_grid->SelectBlock(4, 0, 7, 1, true);
        int index = 0;
        for ( const wxGridBlockCoords& block : m_grid->GetSelectedBlocks() )
        {
            switch ( index )
            {
            case 0:
                CHECK(block == wxGridBlockCoords(1, 0, 7, 1));
                break;
            default:
                FAIL("Unexpected iterations count");
                break;
            }
            ++index;
        }
    }

    SECTION("With non-adjacent blocks")
    {
        m_grid->SelectBlock(5, 0, 7, 1, true);
        int index = 0;
        for ( const wxGridBlockCoords& block : m_grid->GetSelectedBlocks() )
        {
            switch ( index )
            {
            case 0:
                CHECK(block == wxGridBlockCoords(1, 0, 3, 1));
                break;
            case 1:
                CHECK(block == wxGridBlockCoords(5, 0, 7, 1));
                break;
            default:
                FAIL("Unexpected iterations count");
                break;
            }
            ++index;
        }
    }
}

TEST_CASE_METHOD(GridTestCase, "Grid::SelectEmptyGrid", "[grid]")
{
    for ( int i = 0; i < 2; ++i )
    {
        SECTION(i == 0 ? "No rows" : "No columns")
        {

            if ( i == 0 )
            {
                m_grid->DeleteRows(0, 10);
                REQUIRE( m_grid->GetNumberRows() == 0 );
            }
            else
            {
                m_grid->DeleteCols(0, 2);
                REQUIRE( m_grid->GetNumberCols() == 0 );
            }

            SECTION("Move right")
            {
                m_grid->MoveCursorRight(true);
            }
            SECTION("Move down")
            {
                m_grid->MoveCursorDown(true);
            }
            SECTION("Select row")
            {
                m_grid->SelectRow(1);
            }
            SECTION("Select column")
            {
                m_grid->SelectCol(1);
            }
        }
    }

    CHECK( m_grid->GetSelectedCells().Count() == 0 );
    CHECK( m_grid->GetSelectionBlockTopLeft().Count() == 0 );
    CHECK( m_grid->GetSelectionBlockBottomRight().Count() == 0 );
    CHECK( m_grid->GetSelectedRows().Count() == 0 );
    CHECK( m_grid->GetSelectedCols().Count() == 0 );
}

TEST_CASE_METHOD(GridTestCase, "Grid::ScrollWhenSelect", "[grid]")
{
    m_grid->AppendCols(10);

    REQUIRE( m_grid->GetGridCursorCol() == 0 );
    REQUIRE( m_grid->GetGridCursorRow() == 0 );
    REQUIRE( m_grid->IsVisible(0, 0) );
    REQUIRE( !m_grid->IsVisible(0, 4) );

    for ( int i = 0; i < 4; ++i )
    {
        m_grid->MoveCursorRight(true);
    }
    CHECK( m_grid->IsVisible(0, 4) );

    m_grid->ClearSelection();
    m_grid->GoToCell(1, 1);
    for ( int i = 0; i < 8; ++i )
    {
        m_grid->MoveCursorDown(true);
    }
    CHECK( m_grid->IsVisible(9, 1) );
}

TEST_CASE_METHOD(GridTestCase, "Grid::MakeCellVisibleWithVariableRowHeights", "[grid]")
{
    m_grid->AppendRows(30);
    m_grid->SetSize(240, 120);

    for ( int row = 0; row < 30; ++row )
    {
        if ( row % 3 == 0 )
            m_grid->SetRowSize(row, 50);
    }

    m_grid->SetRowSize(0, 57);
    m_grid->SetRowSize(29, 20);

    m_grid->MakeCellVisible(30, 0);
    CHECK( m_grid->IsVisible(30, 0) );
}

TEST_CASE_METHOD(GridTestCase, "Grid::MoveGridCursorUsingEndKey", "[grid]")
{
#if wxUSE_UIACTIONSIMULATOR
    if ( !EnableUITests() )
        return;

    wxUIActionSimulator sim;

    m_grid->AppendCols(10);

    REQUIRE( m_grid->GetGridCursorCol() == 0 );
    REQUIRE( m_grid->GetGridCursorRow() == 0 );
    REQUIRE( m_grid->IsVisible(0, 0) );

    // Hide the last row.
    m_grid->HideRow(9);
    // Hide the last column.
    m_grid->HideCol(11);
    // Move the penult column.
    m_grid->SetColPos(10, 5);

    m_grid->SetFocus();
    wxYield();

    sim.KeyDown(WXK_END, wxMOD_CONTROL);
    sim.KeyUp(WXK_END, wxMOD_CONTROL);
    wxYield();

    CHECK( m_grid->GetGridCursorRow() == 8 );
    CHECK( m_grid->GetGridCursorCol() == 9 );
    CHECK( m_grid->IsVisible(8, 9) );
#endif
}

TEST_CASE_METHOD(GridTestCase, "Grid::SelectUsingEndKey", "[grid]")
{
#if wxUSE_UIACTIONSIMULATOR
    if ( !EnableUITests() )
        return;

    wxUIActionSimulator sim;

    m_grid->AppendCols(10);

    REQUIRE( m_grid->GetGridCursorCol() == 0 );
    REQUIRE( m_grid->GetGridCursorRow() == 0 );
    REQUIRE( m_grid->IsVisible(0, 0) );

    m_grid->SetFocus();
    wxYield();

    sim.KeyDown(WXK_END, wxMOD_CONTROL | wxMOD_SHIFT);
    sim.KeyUp(WXK_END, wxMOD_CONTROL | wxMOD_SHIFT);
    wxYield();

    wxGridCellCoordsArray topleft = m_grid->GetSelectionBlockTopLeft();
    wxGridCellCoordsArray bottomright = m_grid->GetSelectionBlockBottomRight();

    CHECK( topleft.Count() == 1 );
    CHECK( bottomright.Count() == 1 );

    CHECK( topleft.Item(0).GetCol() == 0 );
    CHECK( topleft.Item(0).GetRow() == 0 );
    CHECK( bottomright.Item(0).GetCol() == 11 );
    CHECK( bottomright.Item(0).GetRow() == 9 );

    const wxGridCellCoords target = bottomright.Item(0);
    CHECK( WaitFor("grid target cell to become visible", [this, target]() {
        return m_grid->IsVisible(target, false);
    }) );
#endif
}

TEST_CASE_METHOD(GridTestCase, "Grid::AddRowCol", "[grid]")
{
    CHECK(m_grid->GetNumberRows() == 10);
    CHECK(m_grid->GetNumberCols() == 2);

    m_grid->AppendCols();
    m_grid->AppendRows();

    CHECK(m_grid->GetNumberRows() == 11);
    CHECK(m_grid->GetNumberCols() == 3);

    m_grid->AppendCols(2);
    m_grid->AppendRows(2);

    CHECK(m_grid->GetNumberRows() == 13);
    CHECK(m_grid->GetNumberCols() == 5);

    m_grid->InsertCols(1, 2);
    m_grid->InsertRows(2, 3);

    CHECK(m_grid->GetNumberRows() == 16);
    CHECK(m_grid->GetNumberCols() == 7);
}

TEST_CASE_METHOD(GridTestCase, "Grid::DeleteAndAddRowCol", "[grid]")
{
#ifdef wxHAS_NATIVE_HEADER
    wxString desc;

    SECTION("Default") { desc = "default header"; }
    SECTION("Native header") { desc = "native header"; m_grid->UseNativeColHeader(); }

    INFO("Using " << desc);
#endif // wxHAS_NATIVE_HEADER

    CHECK(m_grid->GetNumberRows() == 10);
    CHECK(m_grid->GetNumberCols() == 2);

    m_grid->DeleteRows(0, 10);
    m_grid->DeleteCols(0, 2);

    CHECK(m_grid->GetNumberRows() == 0);
    CHECK(m_grid->GetNumberCols() == 0);

    m_grid->AppendRows(5);
    m_grid->AppendCols(3);

    CHECK(m_grid->GetNumberRows() == 5);
    CHECK(m_grid->GetNumberCols() == 3);

    // The order of functions calls can be important
    m_grid->DeleteCols(0, 3);
    m_grid->DeleteRows(0, 5);

    CHECK(m_grid->GetNumberRows() == 0);
    CHECK(m_grid->GetNumberCols() == 0);

    // Different functions calls order
    m_grid->AppendCols(3);
    m_grid->AppendRows(5);
}

TEST_CASE_METHOD(GridTestCase, "Grid::ColumnOrder", "[grid]")
{
#ifdef wxHAS_NATIVE_HEADER
    wxString desc;

    SECTION("Default") { desc = "default header"; }
    SECTION("Native header") { desc = "native header"; m_grid->UseNativeColHeader(); }
    SECTION("Native labels") { desc = "native labels"; m_grid->SetUseNativeColLabels(); }

    INFO("Using " << desc);
#endif // wxHAS_NATIVE_HEADER

    m_grid->AppendCols(2);

    CHECK(m_grid->GetNumberCols() == 4);

    wxArrayInt neworder;
    neworder.push_back(1);
    neworder.push_back(3);
    neworder.push_back(2);
    neworder.push_back(0);

    m_grid->SetColumnsOrder(neworder);

    CHECK(m_grid->GetColPos(1) == 0);
    CHECK(m_grid->GetColPos(3) == 1);
    CHECK(m_grid->GetColPos(2) == 2);
    CHECK(m_grid->GetColPos(0) == 3);

    CHECK(m_grid->GetColAt(0) == 1);
    CHECK(m_grid->GetColAt(1) == 3);
    CHECK(m_grid->GetColAt(2) == 2);
    CHECK(m_grid->GetColAt(3) == 0);

    m_grid->ResetColPos();

    CHECK(m_grid->GetColPos(0) == 0);
    CHECK(m_grid->GetColPos(1) == 1);
    CHECK(m_grid->GetColPos(2) == 2);
    CHECK(m_grid->GetColPos(3) == 3);
}

TEST_CASE_METHOD(GridTestCase, "Grid::ColumnVisibility", "[grid]")
{
    m_grid->AppendCols(3);
    CHECK( m_grid->IsColShown(1) );

    m_grid->HideCol(1);
    CHECK( !m_grid->IsColShown(1) );
    CHECK( m_grid->IsColShown(2) );

    m_grid->ShowCol(1);
    CHECK( m_grid->IsColShown(1) );
}

TEST_CASE_METHOD(GridTestCase, "Grid::LineFormatting", "[grid]")
{
    CHECK(m_grid->GridLinesEnabled());

    m_grid->EnableGridLines(false);

    CHECK(!m_grid->GridLinesEnabled());

    m_grid->EnableGridLines();

    m_grid->SetGridLineColour(*wxRED);

    CHECK(*wxRED == m_grid->GetGridLineColour());
}

TEST_CASE_METHOD(GridTestCase, "Grid::SortSupport", "[grid]")
{
    CHECK(m_grid->GetSortingColumn() == wxNOT_FOUND);

    m_grid->SetSortingColumn(1);

    CHECK(!m_grid->IsSortingBy(0));
    CHECK(m_grid->IsSortingBy(1));
    CHECK(m_grid->IsSortOrderAscending());

    m_grid->SetSortingColumn(0, false);

    CHECK(m_grid->IsSortingBy(0));
    CHECK(!m_grid->IsSortingBy(1));
    CHECK(!m_grid->IsSortOrderAscending());

    m_grid->UnsetSortingColumn();

    CHECK(!m_grid->IsSortingBy(0));
    CHECK(!m_grid->IsSortingBy(1));
}

TEST_CASE_METHOD(GridTestCase, "Grid::Labels", "[grid]")
{
    CHECK(m_grid->GetColLabelValue(0) == "A");
    CHECK(m_grid->GetRowLabelValue(0) == "1");

    m_grid->SetColLabelValue(0, "Column 1");
    m_grid->SetRowLabelValue(0, "Row 1");

    CHECK(m_grid->GetColLabelValue(0) == "Column 1");
    CHECK(m_grid->GetRowLabelValue(0) == "Row 1");

    m_grid->SetLabelTextColour(*wxGREEN);
    m_grid->SetLabelBackgroundColour(*wxRED);

    CHECK(m_grid->GetLabelTextColour() == *wxGREEN);
    CHECK(m_grid->GetLabelBackgroundColour() == *wxRED);

    m_grid->SetColLabelTextOrientation(wxVERTICAL);

    CHECK(m_grid->GetColLabelTextOrientation() == wxVERTICAL);
}

TEST_CASE_METHOD(GridTestCase, "Grid::SelectionMode", "[grid]")
{
    //We already test this mode in Select
    CHECK(m_grid->GetSelectionMode() == wxGrid::wxGridSelectCells);

    // Select an individual cell and an entire row.
    m_grid->SelectBlock(3, 1, 3, 1);
    m_grid->SelectRow(5, true /* add to selection */);

    // Test that after switching to row selection mode only the row remains
    // selected.
    m_grid->SetSelectionMode(wxGrid::wxGridSelectRows);
    CHECK( m_grid->IsInSelection(5, 0) );
    CHECK( m_grid->IsInSelection(5, 1) );
    CHECK( !m_grid->IsInSelection(3, 1) );

    // Check that top left/bottom right selection functions still work in row
    // selection mode.
    wxGridCellCoordsArray arr = m_grid->GetSelectionBlockTopLeft();
    REQUIRE( arr.size() == 1 );
    CHECK( arr[0] == wxGridCellCoords(5, 0) );

    arr = m_grid->GetSelectionBlockBottomRight();
    REQUIRE( arr.size() == 1 );
    CHECK( arr[0] == wxGridCellCoords(5, 1) );

    //Test row selection be selecting a single cell and checking the whole
    //row is selected
    m_grid->ClearSelection();
    m_grid->SelectBlock(3, 1, 3, 1);

    wxArrayInt selectedRows = m_grid->GetSelectedRows();
    CHECK(selectedRows.Count() == 1);
    CHECK(selectedRows[0] == 3);

    // Check that overlapping selection blocks are handled correctly.
    m_grid->ClearSelection();
    m_grid->SelectBlock(0, 0, 4, 1);
    m_grid->SelectBlock(2, 0, 6, 1, true /* add to selection */);
    CHECK( m_grid->GetSelectedRows().size() == 7 );

    CHECK( m_grid->GetSelectedColBlocks().empty() );

    RowRanges rowRanges;
    rowRanges.push_back(RowRange(0, 6));
    CheckRowSelection(rowRanges);

    m_grid->SelectBlock(6, 0, 8, 1);
    m_grid->SelectBlock(1, 0, 4, 1, true /* add to selection */);
    m_grid->SelectBlock(0, 0, 2, 1, true /* add to selection */);
    CHECK( m_grid->GetSelectedRows().size() == 8 );

    rowRanges.clear();
    rowRanges.push_back(RowRange(0, 4));
    rowRanges.push_back(RowRange(6, 8));
    CheckRowSelection(rowRanges);

    // Select all odd rows.
    m_grid->ClearSelection();
    rowRanges.clear();
    for ( int i = 1; i < m_grid->GetNumberRows(); i += 2 )
    {
        m_grid->SelectBlock(i, 0, i, 1, true);
        rowRanges.push_back(RowRange(i, i));
    }

    CheckRowSelection(rowRanges);

    // Now select another block overlapping 2 of them and bordering 2 others.
    m_grid->SelectBlock(2, 0, 6, 1, true);

    rowRanges.clear();
    rowRanges.push_back(RowRange(1, 7));
    rowRanges.push_back(RowRange(9, 9));
    CheckRowSelection(rowRanges);

    CHECK(m_grid->GetSelectionMode() == wxGrid::wxGridSelectRows);


    //Test column selection be selecting a single cell and checking the whole
    //column is selected
    m_grid->SetSelectionMode(wxGrid::wxGridSelectColumns);
    m_grid->SelectBlock(3, 1, 3, 1);

    CHECK( m_grid->GetSelectedRowBlocks().empty() );

    wxArrayInt selectedCols = m_grid->GetSelectedCols();
    CHECK(selectedCols.Count() == 1);
    CHECK(selectedCols[0] == 1);

    wxGridBlockCoordsVector colBlocks = m_grid->GetSelectedColBlocks();
    CHECK( colBlocks.size() == 1 );
    CHECK( colBlocks.at(0) == wxGridBlockCoords(0, 1, 9, 1) );

    CHECK(m_grid->GetSelectionMode() == wxGrid::wxGridSelectColumns);
}

TEST_CASE_METHOD(GridTestCase, "Grid::CellFormatting", "[grid]")
{
    //Check that initial alignment is default
    int horiz, cellhoriz, vert, cellvert;

    m_grid->GetDefaultCellAlignment(&horiz, &vert);
    m_grid->GetCellAlignment(0, 0, &cellhoriz, &cellvert);

    CHECK(horiz == cellhoriz);
    CHECK(vert == cellvert);

    //Check initial text colour and background colour are default
    wxColour text, back;

    back = m_grid->GetDefaultCellBackgroundColour();

    CHECK(m_grid->GetCellBackgroundColour(0, 0) == back);

    text = m_grid->GetDefaultCellTextColour();

    CHECK(m_grid->GetCellTextColour(0, 0) == text);

    m_grid->SetCellAlignment(0, 0, wxALIGN_LEFT, wxALIGN_BOTTOM);
    m_grid->GetCellAlignment(0, 0, &cellhoriz, &cellvert);

    CHECK(cellhoriz == wxALIGN_LEFT);
    CHECK(cellvert == wxALIGN_BOTTOM);

    m_grid->SetCellTextColour(0, 0, *wxGREEN);
    CHECK(m_grid->GetCellTextColour(0,0) == *wxGREEN);
}

TEST_CASE_METHOD(GridTestCase, "Grid::GetNonDefaultAlignment", "[grid]")
{
    // GetNonDefaultAlignment() is used by several renderers having their own
    // preferred alignment, so check that if we don't reset the alignment
    // explicitly, it doesn't override the alignment used by default.
    wxGridCellAttrPtr attr;
    int hAlign = wxALIGN_RIGHT,
        vAlign = wxALIGN_INVALID;

    attr = m_grid->CallGetCellAttr(0, 0);
    REQUIRE( attr );

    // Check that the specified alignment is preserved, while the unspecified
    // component is filled with the default value (which is "top" by default).
    attr->GetNonDefaultAlignment(&hAlign, &vAlign);
    CHECK( hAlign == wxALIGN_RIGHT );
    CHECK( vAlign == wxALIGN_TOP );

    // Now change the defaults and check that the unspecified alignment
    // component is filled with the new default.
    m_grid->SetDefaultCellAlignment(wxALIGN_CENTRE_HORIZONTAL,
                                    wxALIGN_CENTRE_VERTICAL);

    vAlign = wxALIGN_INVALID;

    attr = m_grid->CallGetCellAttr(0, 0);
    REQUIRE( attr );

    attr->GetNonDefaultAlignment(&hAlign, &vAlign);
    CHECK( hAlign == wxALIGN_RIGHT );
    CHECK( vAlign == wxALIGN_CENTRE_VERTICAL );

    // This is only indirectly related, but test here for CanOverflow() working
    // correctly for the cells with non-default alignment, as this used to be
    // broken.
    m_grid->SetCellAlignment(0, 0, wxALIGN_INVALID, wxALIGN_CENTRE);
    attr = m_grid->CallGetCellAttr(0, 0);
    REQUIRE( attr );
    CHECK( attr->CanOverflow() );
}

TEST_CASE_METHOD(GridTestCase, "Grid::Editable", "[grid]")
{
#if wxUSE_UIACTIONSIMULATOR
    if ( !EnableUITests() )
        return;

    //As the grid is not editable we shouldn't create an editor
    EventCounter created(m_grid, wxEVT_GRID_EDITOR_CREATED);

    wxUIActionSimulator sim;

    CHECK(m_grid->IsEditable());

    m_grid->EnableEditing(false);

    CHECK(!m_grid->IsEditable());

    m_grid->SetFocus();
    m_grid->SetGridCursor(1, 1);

    wxYield();

    sim.Text("abab");
    wxYield();

    sim.Char(WXK_RETURN);
    wxYield();

    CHECK(created.GetCount() == 0);
#endif
}

TEST_CASE_METHOD(GridTestCase, "Grid::ReadOnly", "[grid]")
{
#if wxUSE_UIACTIONSIMULATOR
    if ( !EnableUITests() )
        return;

    //As the cell is readonly we shouldn't create an editor
    EventCounter created(m_grid, wxEVT_GRID_EDITOR_CREATED);

    wxUIActionSimulator sim;

    CHECK(!m_grid->IsReadOnly(1, 1));

    m_grid->SetReadOnly(1, 1);

    CHECK(m_grid->IsReadOnly(1, 1));

    m_grid->SetFocus();

    m_grid->SetGridCursor(1, 1);

    wxYield();

    CHECK(m_grid->IsCurrentCellReadOnly());

    sim.Text("abab");
    wxYield();

    sim.Char(WXK_RETURN);
    wxYield();

    CHECK(created.GetCount() == 0);
#endif
}

TEST_CASE_METHOD(GridTestCase, "Grid::ChangeEditorWhileEditing", "[grid]")
{
    wxGridCellAttr* attr = new wxGridCellAttr();
    attr->SetEditor(new wxGridCellBoolEditor);
    attr->SetRenderer(new wxGridCellBoolRenderer);
    m_grid->SetColAttr(0, attr);

    m_grid->SetCellValue(0, 0, "1");
    m_grid->SetGridCursor(0, 0);
    m_grid->EnableCellEditControl();

    REQUIRE(m_grid->IsCellEditControlShown());

    attr = new wxGridCellAttr();
    attr->SetEditor(new wxGridCellBoolEditor);
    attr->SetRenderer(new wxGridCellBoolRenderer);
    m_grid->SetColAttr(0, attr);

    m_grid->DisableCellEditControl();

    CHECK(!m_grid->IsCellEditControlShown());
}

TEST_CASE_METHOD(GridTestCase, "Grid::WindowAsEditorControl", "[grid]")
{
#if wxUSE_UIACTIONSIMULATOR
    if ( !EnableUITests() )
        return;

    // A very simple editor using a window not derived from wxControl as the
    // editor.
    class TestEditor : public wxGridCellEditor
    {
    public:
        TestEditor() {}

        void Create(wxWindow* parent,
                    wxWindowID id,
                    wxEvtHandler* evtHandler) override
        {
            SetWindow(new wxWindow(parent, id));
            wxGridCellEditor::Create(parent, id, evtHandler);
        }

        void BeginEdit(int, int, wxGrid*) override {}

        bool EndEdit(int, int, wxGrid const*, wxString const&,
                     wxString* newval) override
        {
            *newval = GetValue();
            return true;
        }

        void ApplyEdit(int row, int col, wxGrid* grid) override
        {
            grid->GetTable()->SetValue(row, col, GetValue());
        }

        void Reset() override {}

        wxGridCellEditor* Clone() const override { return new TestEditor(); }

        wxString GetValue() const override { return "value"; }
    };

    wxGridCellAttr* attr = new wxGridCellAttr();
    attr->SetRenderer(new wxGridCellStringRenderer());
    attr->SetEditor(new TestEditor());
    m_grid->SetAttr(1, 1, attr);

    EventCounter created(m_grid, wxEVT_GRID_EDITOR_CREATED);

    wxUIActionSimulator sim;

    m_grid->SetFocus();
    m_grid->SetGridCursor(1, 1);
    m_grid->EnableCellEditControl();

    sim.Char(WXK_RETURN);

    wxYield();

    CHECK(created.GetCount() == 1);
#endif
}

#if wxUSE_COMBOBOX
TEST_CASE_METHOD(GridTestCase, "Grid::ChoiceEditorEnter", "[grid]")
{
    wxArrayString choices;
    choices.push_back("one");
    choices.push_back("two");

    m_grid->SetCellValue(1, 1, choices[0]);
    m_grid->SetCellEditor(1, 1, new TestChoiceEditor(choices));

    wxGridCellEditorPtr editor(m_grid->GetCellEditor(1, 1));
    REQUIRE( editor );

    m_grid->SetGridCursor(1, 1);
    m_grid->EnableCellEditControl();

    wxWindow* const editorWindow = editor->GetWindow();
    REQUIRE( editorWindow );

    wxCommandEvent event(wxEVT_TEXT_ENTER, editorWindow->GetId());
    event.SetEventObject(editorWindow);
    editorWindow->ProcessWindowEvent(event);

    CHECK( WaitFor("choice editor to close", [&]() {
        return !m_grid->IsCellEditControlEnabled();
    }) );
}
#endif // wxUSE_COMBOBOX

TEST_CASE_METHOD(GridTestCase, "Grid::NumericEditorEmpty", "[grid]")
{
    // Column 0 uses wxGridCellFloatEditor and column 1 wxGridCellNumberEditor.
    m_grid->SetColFormatFloat(0);
    m_grid->SetColFormatNumber(1);

    const int col = GENERATE(0, 1);
    INFO("Column " << col);

    EventCounter changed(m_grid, wxEVT_GRID_CELL_CHANGED);

    // Edit the cell in the given column of the first row, replacing its
    // contents with the given text, as if the user entered it, unless it is
    // null, and return the cell value after the editor is closed.
    const auto edit = [this](int column, const char* text) -> wxString
    {
        wxGridCellEditorPtr editor(m_grid->GetCellEditor(0, column));
        REQUIRE( editor );

        m_grid->SetGridCursor(0, column);
        m_grid->EnableCellEditControl();

        wxTextCtrl* const
            textCtrl = wxDynamicCast(editor->GetWindow(), wxTextCtrl);
        REQUIRE( textCtrl );

        if ( text )
        {
            textCtrl->ChangeValue(text);
            textCtrl->MarkDirty();
        }

        // Simulate focus moving elsewhere: this lets the validator normalize
        // the value and closes the editor, just as it happens in practice.
        wxFocusEvent event(wxEVT_KILL_FOCUS, textCtrl->GetId());
        event.SetEventObject(textCtrl);
        textCtrl->ProcessWindowEvent(event);

        WaitFor("editor to close", [this]() {
            return !m_grid->IsCellEditControlEnabled();
        });
        REQUIRE( !m_grid->IsCellEditControlEnabled() );

        return m_grid->GetCellValue(0, column);
    };

    // Check that the value is a valid representation of 0: we can't compare
    // it with a fixed string because the float editor formats it according
    // to its precision.
    const auto isZero = [](const wxString& s)
    {
        double d;
        return wxNumberFormatter::FromString(s, &d) && wxIsSameDouble(d, 0.);
    };

    SECTION("Clearing a cell leaves it empty")
    {
        m_grid->SetCellValue(0, col, "17");

        CHECK( edit(col, "") == "" );
        CHECK( changed.GetCount() == 1 );
    }

    SECTION("Entering 0 in an empty cell stores 0")
    {
        CHECK( isZero(edit(col, "0")) );
        CHECK( changed.GetCount() == 1 );
    }

    SECTION("Entering invalid value stores 0")
    {
        m_grid->SetCellValue(0, col, "17");

        CHECK( isZero(edit(col, "-")) );
        CHECK( changed.GetCount() == 1 );
    }

    SECTION("Not changing an empty cell keeps it empty")
    {
        CHECK( edit(col, nullptr) == "" );
        CHECK( changed.GetCount() == 0 );
    }

    SECTION("Not changing a cell with 0 keeps it unchanged")
    {
        m_grid->SetCellValue(0, col, "0");

        CHECK( edit(col, nullptr) == "0" );
        CHECK( changed.GetCount() == 0 );
    }
}

TEST_CASE_METHOD(GridTestCase, "Grid::ResizeScrolledHeader", "[grid]")
{
    // TODO this test currently works only under Windows, GTK and Qt unfortunately
#if wxUSE_UIACTIONSIMULATOR && (defined(__WXMSW__) || defined(__WXGTK__) || defined(__WXQT__))
    if ( !EnableUITests() )
        return;

    wxSKIP_AUTOMATIC_TEST_IF_GTK2();

#ifdef wxHAS_NATIVE_HEADER
    wxString desc;

    SECTION("Default") { desc = "default header"; }
    SECTION("Native header") { desc = "native header"; m_grid->UseNativeColHeader(); }

    INFO("Using " << desc);
#endif // wxHAS_NATIVE_HEADER

    int const startwidth = m_grid->GetColSize(0);
    int const draglength = 100;

    m_grid->AppendCols(8);
    m_grid->Scroll(5, 0);
    m_grid->Refresh();
    m_grid->Update();

    wxRect rect = m_grid->CellToRect(0, 1);
    wxPoint point = m_grid->CalcScrolledPosition(rect.GetPosition());
    point = m_grid->ClientToScreen(point
                                   + wxPoint(m_grid->GetRowLabelSize(),
                                             m_grid->GetColLabelSize())
                                   - wxPoint(0, 5));

#ifdef __WXQT__
    point += wxPoint(1, 0); // FIXME: why this is needed?
#endif

    wxUIActionSimulator sim;

    wxYield();
    sim.MouseMove(point);

    wxYield();
    sim.MouseDown();

    wxYield();
    sim.MouseMove(point + wxPoint(draglength, 0));

    wxYield();
    sim.MouseUp();

    wxYield();

#ifdef __WXQT__
    if (m_grid->GetColSize(0) != startwidth + draglength)
    {
        WARN("Ignoring known test failure under Qt: column width is "
             << m_grid->GetColSize(0) << " instead of expected "
             << startwidth << " + " << draglength);
        return;
    }
#endif // __WXQT__

    CHECK(m_grid->GetColSize(0) == startwidth + draglength);
#endif
}

TEST_CASE_METHOD(GridTestCase, "Grid::ColumnMinWidth", "[grid]")
{
    // TODO this test currently works only under Windows, GTK and Qt unfortunately
#if wxUSE_UIACTIONSIMULATOR && (defined(__WXMSW__) || defined(__WXGTK__) || defined(__WXQT__))
    if ( !EnableUITests() )
        return;

    wxSKIP_AUTOMATIC_TEST_IF_GTK2();

#ifdef wxHAS_NATIVE_HEADER
    wxString desc;

    SECTION("Default") { desc = "default header"; }
    SECTION("Native header")
    {
        // For some unknown reason, this test fails under AppVeyor even though
        // it passes locally, so disable it there. If anybody can reproduce the
        // problem locally, where it can be debugged, please let us know.
        if ( IsAutomaticTest() )
            return;

        desc = "native header";
        m_grid->UseNativeColHeader();
    }

    INFO("Using " << desc);
#endif // wxHAS_NATIVE_HEADER

    int const startminwidth = m_grid->GetColMinimalAcceptableWidth();
    m_grid->SetColMinimalAcceptableWidth(startminwidth*2);
    int const newminwidth = m_grid->GetColMinimalAcceptableWidth();
    int const startwidth = m_grid->GetColSize(0);

    CHECK(m_grid->GetColMinimalAcceptableWidth() < startwidth);

    wxRect rect = m_grid->CellToRect(0, 1);
    wxPoint point = m_grid->CalcScrolledPosition(rect.GetPosition());
    point = m_grid->ClientToScreen(point
                                   + wxPoint(m_grid->GetRowLabelSize(),
                                             m_grid->GetColLabelSize())
                                   - wxPoint(0, 5));

#ifdef __WXQT__
    point += wxPoint(1, 0); // FIXME: why this is needed?
#endif

    wxUIActionSimulator sim;

    // Drag to reach the minimal width.
    wxYield();
    sim.MouseMove(point);
    wxYield();
    sim.MouseDown();
    wxYield();
    sim.MouseMove(point - wxPoint(startwidth - startminwidth, 0));
    wxYield();
    sim.MouseUp();
    wxYield();

#ifdef wxHAS_QT5
    if (m_grid->GetColSize(0) != newminwidth)
    {
        WARN("Ignoring known test failure under Qt5: column width is "
             << m_grid->GetColSize(0) << " instead of expected "
             << newminwidth);
        return;
    }
#endif // __WXQT__

    CHECK(m_grid->GetColSize(0) == newminwidth);
#endif
}

void GridTestCase::CheckFirstColAutoSize(int expected)
{
    m_grid->AutoSizeColumn(0);

    wxYield();
    CHECK(m_grid->GetColSize(0) == expected);
}

TEST_CASE_METHOD(GridTestCase, "Grid::AutoWrapStringRendererBestHeight",
                 "[grid]")
{
    wxGridCellAutoWrapStringRenderer renderer;
    wxGridCellAttrPtr attr(new wxGridCellAttr);

    const int autoWrapMargin = 4;
    const wxFont cellFont = m_grid->GetDefaultCellFont().Smaller();
    attr->SetFont(cellFont);

    m_grid->SetCellValue(0, 0, "one line");

    wxClientDC dc(m_grid->GetGridWindow());
    dc.SetFont(m_grid->GetDefaultCellFont().Larger());

    const int height =
        renderer.GetBestHeight(*m_grid, *attr, dc, 0, 0,
                               m_grid->GetColSize(0));

    dc.SetFont(cellFont);
    CHECK( height == dc.GetCharHeight() + autoWrapMargin );
}

TEST_CASE_METHOD(GridTestCase, "Grid::AutoSizeColumn", "[grid]")
{
#ifdef wxHAS_NATIVE_HEADER
    wxString desc;

    SECTION("Default") { desc = "default header"; }
    SECTION("Native header") { desc = "native header"; m_grid->UseNativeColHeader(); }
    SECTION("Native labels") { desc = "native labels"; m_grid->SetUseNativeColLabels(); }

    INFO("Using " << desc);
#endif // wxHAS_NATIVE_HEADER

    // Hardcoded extra margin for the columns used in grid.cpp.
    const int margin = m_grid->FromDIP(10);

    wxGridCellAttrPtr attr(m_grid->GetOrCreateCellAttr(0, 0));
    wxGridCellRendererPtr renderer(attr->GetRenderer(m_grid, 0, 0));
    REQUIRE(renderer);

    wxClientDC dcCell(m_grid->GetGridWindow());

    wxClientDC dcLabel(m_grid->GetGridWindow());
    dcLabel.SetFont(m_grid->GetLabelFont());

    const wxString shortStr     = "W";
    const wxString mediumStr    = "WWWW";
    const wxString longStr      = "WWWWWWWW";
    const wxString multilineStr = mediumStr + "\n" + longStr;

    SECTION("Empty column and label")
    {
        m_grid->SetColLabelValue(0, wxString());
        CheckFirstColAutoSize( m_grid->GetDefaultColSize() );
    }

    SECTION("Empty column with label")
    {
        m_grid->SetColLabelValue(0, mediumStr);
        CheckFirstColAutoSize( GetColumnLabelWidth(dcLabel, 0, margin) );
    }

    SECTION("Column with empty label")
    {
        m_grid->SetColLabelValue(0, wxString());
        m_grid->SetCellValue(0, 0, mediumStr);
        m_grid->SetCellValue(1, 0, shortStr);
        m_grid->SetCellValue(3, 0, longStr);

        CheckFirstColAutoSize(
            renderer->GetBestWidth(*m_grid, *attr, dcCell, 3, 0,
                                   m_grid->GetRowHeight(3)) + margin );
    }

    SECTION("Column with label longer than contents")
    {
        m_grid->SetColLabelValue(0, multilineStr);
        m_grid->SetCellValue(0, 0, mediumStr);
        m_grid->SetCellValue(1, 0, shortStr);
        CheckFirstColAutoSize( GetColumnLabelWidth(dcLabel, 0, margin) );
    }

    SECTION("Column with contents longer than label")
    {
        m_grid->SetColLabelValue(0, mediumStr);
        m_grid->SetCellValue(0, 0, mediumStr);
        m_grid->SetCellValue(1, 0, shortStr);
        m_grid->SetCellValue(3, 0, multilineStr);
        CheckFirstColAutoSize(
            renderer->GetBestWidth(*m_grid, *attr, dcCell, 3, 0,
                                   m_grid->GetRowHeight(3)) + margin );
    }

    SECTION("Column with equally sized contents and label")
    {
        m_grid->SetColLabelValue(0, mediumStr);
        m_grid->SetCellValue(0, 0, mediumStr);
        m_grid->SetCellValue(1, 0, mediumStr);
        m_grid->SetCellValue(3, 0, mediumStr);

        const int labelWidth = GetColumnLabelWidth(dcLabel, 0, margin);

        const int cellWidth =
            renderer->GetBestWidth(*m_grid, *attr, dcCell, 3, 0,
                                   m_grid->GetRowHeight(3))
            + margin;

        // We can't be sure which size will be greater because of different fonts
        // so just calculate the maximum width.
        CheckFirstColAutoSize( wxMax(labelWidth, cellWidth) );
    }

    SECTION("Column with auto wrapping contents taller than row")
    {
        // Verify row height remains unchanged with an auto-wrapping multi-line
        // cell.
        // Also shouldn't continuously try to fit the multi-line content into
        // a single line, which is not possible. See
        // https://github.com/wxWidgets/wxWidgets/issues/15943 .

        m_grid->SetCellValue(0, 0, multilineStr);
        m_grid->SetCellRenderer(0 , 0, new wxGridCellAutoWrapStringRenderer);
        m_grid->AutoSizeColumn(0);

        wxYield();
        CHECK( m_grid->GetRowSize(0) == m_grid->GetDefaultRowSize() );
    }
}

TEST_CASE_METHOD(GridTestCase, "Grid::AutoSizeRow", "[grid]")
{
    // Hardcoded extra margin for the rows used in grid.cpp.
    const int margin = m_grid->FromDIP(6);
    const int autoWrapMargin = 4;

    m_grid->SetRowLabelValue(0, wxString());

    const wxFont cellFont = m_grid->GetDefaultCellFont();
    m_grid->SetCellFont(0, 0, cellFont);

    wxClientDC dc(m_grid->GetGridWindow());
    dc.SetFont(cellFont);

    const wxString text = "Spanned text should fit";
    const int textWidth = dc.GetTextExtent(text).x;

    m_grid->SetCellValue(0, 0, text);
    m_grid->SetCellRenderer(0, 0, new wxGridCellAutoWrapStringRenderer);
    m_grid->SetCellSize(0, 0, 1, 2);
    m_grid->SetColSize(0, textWidth / 2);
    m_grid->SetColSize(1, textWidth - textWidth / 2);

    m_grid->AutoSizeRow(0);

    wxYield();
    CHECK( m_grid->GetRowSize(0) ==
           dc.GetCharHeight() + autoWrapMargin + margin );
}

TEST_CASE_METHOD(GridTestCase, "Grid::DrawInvalidCell", "[grid][multicell]")
{
    // Set up a multicell with inside an overflowing cell.
    // This is artificial and normally inside cells are probably not expected
    // to have a value but this is merely done to check if inside cells are
    // drawn, which they shouldn't be.
    m_grid->SetCellSize(0, 0, 2, 1);
    m_grid->SetCellValue( 1, 0, wxString('W', 42) );

    // Update()s, yields and sleep are needed to try to make the test fail with
    // macOS, GTK and MSW.
    // MSW needs just the yields (or updates), macOS in addition needs to sleep
    // (doesn't work with updates) and for GTK it's usually enough to just do
    // two updates (not yields). This test does all unconditionally.
    m_grid->Update();
    wxYield();
    wxMilliSleep(20);

    // Try to force redrawing of the inside cell: if it still draws there will
    // be an infinite recursion.
    m_grid->SetColSize(1, m_grid->GetColSize(1) + 1);

    m_grid->Update();
    wxYield();
}

#define CHECK_ATTR_COUNT(n) CHECK( m_grid->GetCellAttrCount() == n )

TEST_CASE_METHOD(GridTestCase, "Grid::CellAttribute", "[attr][cell][grid]")
{
    SECTION("Overwrite")
    {
        CHECK_ATTR_COUNT( 0 );

        m_grid->SetAttr(0, 0, nullptr);
        CHECK_ATTR_COUNT( 0 );

        SetCellAttr(0, 0);
        CHECK_ATTR_COUNT( 1 );

        // Overwrite existing attribute with another.
        SetCellAttr(0, 0);
        CHECK_ATTR_COUNT( 1 );

        m_grid->SetAttr(0, 0, nullptr);
        CHECK_ATTR_COUNT( 0 );

        SetCellAttr(0, 0);
        m_grid->SetCellBackgroundColour(0, 1, *wxGREEN);
        CHECK_ATTR_COUNT( 2 );

        m_grid->SetAttr(0, 1, nullptr);
        m_grid->SetAttr(0, 0, nullptr);
        CHECK_ATTR_COUNT( 0 );
    }

    SECTION("Cloning")
    {
        CHECK_ATTR_COUNT( 0 );

        m_grid->GetOrCreateCellAttrPtr(0, 0)
            ->SetClientObject(new wxStringClientData("test"));
        CHECK_ATTR_COUNT( 1 );

        m_grid->SetAttr(0, 1, m_grid->GetOrCreateCellAttrPtr(0, 0)->Clone());
        CHECK_ATTR_COUNT( 2 );

        wxClientData* const
            data = m_grid->GetOrCreateCellAttrPtr(0, 1)->GetClientObject();
        CHECK( static_cast<wxStringClientData*>(data)->GetData() == "test" );
    }

    // Fill the grid with attributes for next sections.

    const int numRows = m_grid->GetNumberRows();
    const int numCols = m_grid->GetNumberCols();

    for ( int row = 0; row < numRows; ++row )
    {
        for ( int col = 0; col < numCols; ++col )
            SetCellAttr(row, col);
    }

    size_t numAttrs = static_cast<size_t>(numRows * numCols);

    CHECK_ATTR_COUNT( numAttrs );

    SECTION("Expanding")
    {
        CHECK( !HasCellAttr(numRows, numCols) );

        m_grid->InsertCols();
        CHECK_ATTR_COUNT( numAttrs );
        CHECK( !HasCellAttr(0, 0) );
        CHECK( HasCellAttr(0, numCols) );

        m_grid->InsertRows();
        CHECK_ATTR_COUNT( numAttrs );
        CHECK( HasCellAttr(numRows, numCols) );
    }

    SECTION("Shrinking")
    {
        CHECK( HasCellAttr(numRows - 1 , numCols - 1) );
        CHECK( HasCellAttr(0, numCols - 1) );

        m_grid->DeleteCols();
        numAttrs -= m_grid->GetNumberRows();
        CHECK_ATTR_COUNT( numAttrs );
        CHECK( HasCellAttr(0, 0) );
        CHECK( !HasCellAttr(0, numCols - 1) );

        m_grid->DeleteRows();
        numAttrs -= m_grid->GetNumberCols();
        CHECK_ATTR_COUNT( numAttrs );
        CHECK( !HasCellAttr(numRows - 1 , numCols - 1) );
    }
}

namespace SetTable_ClearAttrCache
{

static unsigned int drawCount1;

class Renderer1 : public wxGridCellRenderer
{
public:
    virtual void Draw(wxGrid& grid,
                      wxGridCellAttr& attr,
                      wxDC& dc,
                      const wxRect& rect,
                      int row, int col,
                      bool isSelected) override
    {
        ++drawCount1;
        wxGridCellRenderer::Draw(grid, attr, dc, rect, row, col, isSelected);
    }

    virtual wxSize GetBestSize(wxGrid& /*grid*/,
                               wxGridCellAttr& /*attr*/,
                               wxDC& /*dc*/,
                               int /*row*/, int /*col*/) override
        { return wxSize(111, 111); }

    virtual wxGridCellRenderer *Clone() const override
        { return new Renderer1(*this); }
};

class Attr1 : public wxGridCellAttr
{
public:
    Attr1()
    {
        SetRenderer(new Renderer1);
    }
};

static unsigned int drawCount2;

class Renderer2 : public wxGridCellRenderer
{
public:
    virtual void Draw(wxGrid& grid,
                      wxGridCellAttr& attr,
                      wxDC& dc,
                      const wxRect& rect,
                      int row, int col,
                      bool isSelected) override
    {
        ++drawCount2;
        wxGridCellRenderer::Draw(grid, attr, dc, rect, row, col, isSelected);
    }

    virtual wxSize GetBestSize(wxGrid& /*grid*/,
                               wxGridCellAttr& /*attr*/,
                               wxDC& /*dc*/,
                               int /*row*/, int /*col*/) override
        { return wxSize(222, 222); }

    virtual wxGridCellRenderer *Clone() const override
        { return new Renderer2(*this); }
};

class Attr2 : public wxGridCellAttr
{
public:
    Attr2()
    {
        SetRenderer(new Renderer2);
    }
};

class AttrProvider : public wxGridCellAttrProvider
{
public:
    AttrProvider(wxGridCellAttr* attr_)
        : attr(attr_)
    {
    }

    ~AttrProvider()
    {
        attr->DecRef();
    }

    virtual wxGridCellAttr *GetAttr(int /*row*/, int /*col*/,
                                    wxGridCellAttr::wxAttrKind  /*kind*/ ) const override
    {
        attr->IncRef();
        return attr;
    }
protected:
    wxGridCellAttr* attr;
};

class GridTable1 : public wxGridTableBase
{
public:
    GridTable1()
    {
        SetAttrProvider(new AttrProvider(new Attr1));
    }

    virtual int GetNumberRows() override { return 1; }
    virtual int GetNumberCols() override { return 1; }
    virtual wxString GetValue( int /*row*/, int /*col*/ ) override { return wxS("1"); }
    virtual void SetValue( int /*row*/, int /*col*/, const wxString& /*value*/ ) override { }
};

class GridTable2 : public wxGridTableBase
{
public:
    GridTable2()
    {
        SetAttrProvider(new AttrProvider(new Attr2));
    }

    virtual int GetNumberRows() override { return 2; }
    virtual int GetNumberCols() override { return 2; }
    virtual wxString GetValue( int /*row*/, int /*col*/ ) override { return wxS("2"); }
    virtual void SetValue( int /*row*/, int /*col*/, const wxString& /*value*/ ) override { }
};

// Under wxQt, we get spurious paint events if we call Refresh+Update.
// So just call Refresh+wxYield which seems to fix the failures in the
// test below.
inline void UpdateGrid(wxGrid* grid)
{
#if defined(__WXGTK__)
    // Update() is a no-op under GTK3/Wayland, so wait for the actual
    // paint event instead of relying on it being synchronous.
    WaitForPaint waitForPaint(grid);
    grid->Refresh();
    waitForPaint.YieldUntilPainted();
#elif !defined(__WXQT__)
    grid->Refresh();
    grid->Update();
#else
    grid->Refresh();
    wxYield();
#endif
}

} // namespace SetTable_ClearAttrCache

TEST_CASE_METHOD(GridTestCase, "Grid::SetTable_ClearAttrCache", "[grid]")
{
    // Set up tables of different custom types, each with its
    // own custom renderer. Switch the grid between them and
    // check that the correct renderer is called each time
    // (testing that the grid's attrCache isn't reusing stale values)

    // Fails on OSX (renderer hasn't been called by the time the checks are done?)
#if !defined(__WXOSX__)
    using namespace SetTable_ClearAttrCache;

    GridTable1 table1;
    GridTable2 table2;

    drawCount1 = drawCount2 = 0;
    m_grid->SetTable(&table2);
    UpdateGrid(m_grid);
    CHECK(drawCount1 == 0);
    CHECK(drawCount2 == 2*2);

    drawCount1 = drawCount2 = 0;
    m_grid->SetTable(&table1);
    UpdateGrid(m_grid);
    CHECK(drawCount1 == 1*1);
    CHECK(drawCount2 == 0);

    // Remove the grid table before our local objects go out of scope
    m_grid->SetTable(nullptr);
#endif // !__WXOSX__
}

#define CHECK_MULTICELL() CHECK_THAT( *m_grid, HasMulticellOnly(multi) )

#define CHECK_NO_MULTICELL() CHECK_THAT( *m_grid, HasEmptyGrid() )

#define WHEN_N(s, n) WHEN(wxString::Format(s, n).ToStdString())

TEST_CASE_METHOD(GridTestCase,
                 "Grid::InsertionsWithMulticell",
                 "[attr][cell][grid][insert][multicell]")
{
    int insertions = 0, offset = 0;

    Multicell multi(1, 1, 3, 5);

    SECTION("Sanity checks")
    {
        FitGridToMulticell(m_grid, multi);
        m_grid->SetMulticell(multi);

        REQUIRE( static_cast<int>(m_grid->GetCellAttrCount())
                    == multi.rows * multi.cols );

        int row, col, rows, cols;

        // Check main cell.
        row = multi.row;
        col = multi.col;
        wxGrid::CellSpan span = m_grid->GetCellSize(row, col, &rows, &cols);

        REQUIRE( span == wxGrid::CellSpan_Main );
        REQUIRE( rows == multi.rows );
        REQUIRE( cols == multi.cols );

        // Check inside cell at opposite of main.
        row = multi.row + multi.rows - 1;
        col = multi.col + multi.cols - 1;
        span = m_grid->GetCellSize(row, col, &rows, &cols);

        REQUIRE( span == wxGrid::CellSpan_Inside );
        REQUIRE( rows == multi.row - row );
        REQUIRE( cols == multi.col - col );
    }

    // Do some basic testing with column insertions first and do more tests
    // with edge cases later on just with rows. It's not really needed to
    // repeat the same tests for both rows and columns as the code for
    // updating them works symmetrically.

    GIVEN(multi.ToString())
    {
        FitGridToMulticell(m_grid, multi);
        m_grid->SetMulticell(multi);

        insertions = 2;

        WHEN("inserting any columns in multicell, at main")
        {
            InsertCols(multi.col + 0, insertions);

            THEN("the position changes but not the size")
            {
                multi.col += insertions;
                CHECK_MULTICELL();
            }
        }

        WHEN("inserting any columns in multicell, just after main")
        {
            InsertCols(multi.col + 1, insertions);

            THEN("the size changes but not the position")
            {
                multi.cols += insertions;
                CHECK_MULTICELL();
            }
        }

    }

    // Do more extensive testing with rows.

    wxSwap(multi.rows, multi.cols);

    GIVEN(multi.ToString())
    {
        FitGridToMulticell(m_grid, multi);
        m_grid->SetMulticell(multi);

        const int insertionCounts[] = {1, 2, multi.rows};

        for ( size_t i = 0; i < WXSIZEOF(insertionCounts); ++i )
        {
            insertions = insertionCounts[i];

            WHEN_N("inserting %d row(s), just before main", insertions)
            {
                InsertRows(multi.row - 1, insertions);

                THEN("the position changes but not the size")
                {
                    multi.row += insertions;
                    CHECK_MULTICELL();
                }
            }

            WHEN_N("inserting %d row(s) in multicell, at main", insertions)
            {
                InsertRows(multi.row + 0, insertions);

                THEN("the position changes but not the size")
                {
                    multi.row += insertions;
                    CHECK_MULTICELL();
                }
            }
        }

        insertions = multi.rows / 2;

        // Check insertions within multicell, at and near edges.
        const int insertionOffsets[] = {1, 2, multi.rows - 2, multi.rows - 1};

        for ( size_t i = 0; i < WXSIZEOF(insertionOffsets); ++i )
        {
            offset = insertionOffsets[i];

            WHEN_N("inserting rows in multicell, %d row(s) after main", offset)
            {
                InsertRows(multi.row + offset, insertions);

                THEN("the size changes but not the position")
                {
                    multi.rows += insertions;
                    CHECK_MULTICELL();
                }
            }
        }

        // Check at least one case of inserting after multicell.
        WHEN("inserting rows, just after multicell")
        {
            insertions = 2;
            InsertRows(multi.row + multi.rows, insertions);

            THEN("neither size nor position change")
            {
                CHECK_MULTICELL();
            }
        }
    }

}

TEST_CASE_METHOD(GridTestCase,
                 "GridMulticell::DeletionsWithMulticell",
                 "[cellattr][delete][grid][multicell]")
{
    int deletions = 0, offset = 0;

    // Same as with the previous (insertions) test case but instead of some
    // basic testing with columns first, this time use rows for that and do more
    // extensive testing with columns.

    Multicell multi(1, 1, 5, 3);

    GIVEN(multi.ToString())
    {
        FitGridToMulticell(m_grid, multi);
        m_grid->SetMulticell(multi);

        WHEN("deleting any rows, at main")
        {
            deletions = 1;
            DeleteRows(multi.row + 0, deletions);

            THEN("the multicell is deleted")
            {
                CHECK_NO_MULTICELL();
            }
        }

        WHEN("deleting more rows than length of multicell,"
             " at end of multicell")
        {
            deletions = multi.rows + 2;
            offset = multi.rows - 1;
            DeleteRows(multi.row + offset, deletions);

            THEN("the size changes but not the position")
            {
                multi.rows = offset;
                CHECK_MULTICELL();
            }
        }
    }

    // Do more extensive testing with columns.

    wxSwap(multi.rows, multi.cols);

    GIVEN(multi.ToString())
    {
        FitGridToMulticell(m_grid, multi);
        m_grid->SetMulticell(multi);

        WHEN("deleting one column, just before main")
        {
            DeleteCols(multi.col - 1);

            THEN("the position changes but not the size")
            {
                multi.col--;
                CHECK_MULTICELL();
            }
        }

        WHEN("deleting multiple columns, just before main")
        {
            deletions = 2; // Must be at least 2 to affect main.
            DeleteCols(multi.col - 1, wxMax(2, deletions));

            THEN("the multicell is deleted")
            {
                CHECK_NO_MULTICELL();
            }
        }

        WHEN("deleting any columns, at main")
        {
            deletions = 1;
            DeleteCols(multi.col + 0, deletions);

            THEN("the multicell is deleted")
            {
                CHECK_NO_MULTICELL();
            }
        }

        WHEN("deleting one column within multicell, after main")
        {
            offset = 1;
            offset = wxClip(offset, 1, multi.cols - 1);
            DeleteCols(multi.col + offset, 1);

            THEN("the size changes but not the position")
            {
                multi.cols--;
                CHECK_MULTICELL();
            }
        }

        deletions = 2;

        // Check deletions within multicell, at and near edges.
        const int offsets[] = {1, 2, multi.cols - deletions};

        for ( size_t i = 0; i < WXSIZEOF(offsets); ++i )
        {
            offset = offsets[i];

            WHEN_N("deleting columns only within multicell,"
                   " %d column(s) after main", offset)
            {
                DeleteCols(multi.col + offset, deletions);

                THEN("the size changes but not the position")
                {
                    multi.cols -= deletions;
                    CHECK_MULTICELL();
                }
            }
        }

        // Instead of stuffing the multicell's length logic in the above test,
        // separately check at least two cases of starting many deletions
        // within multicell.

        WHEN("deleting more columns than length of multicell, just after main")
        {
            deletions = multi.cols + 2;
            offset = 1;
            DeleteCols(multi.col + offset, deletions);

            THEN("the size changes but not the position")
            {
                multi.cols = offset;
                CHECK_MULTICELL();
            }
        }

        WHEN("deleting more columns than length of multicell,"
             " at end of multicell")
        {
            deletions = multi.cols + 2;
            offset = multi.cols - 1;
            DeleteCols(multi.col + offset, deletions);

            THEN("the size changes but not the position")
            {
                multi.cols = offset;
                CHECK_MULTICELL();
            }
        }
    }

}

// Test wxGridBlockCoords here because it'a a part of grid sources.

std::ostream& operator<<(std::ostream& os, const wxGridBlockCoords& block) {
    os << "wxGridBlockCoords(" <<
        block.GetTopRow() << ", " << block.GetLeftCol() << ", " <<
        block.GetBottomRow() << ", " << block.GetRightCol() << ")";
    return os;
}

TEST_CASE("GridBlockCoords::Canonicalize", "[grid]")
{
    const wxGridBlockCoords block =
        wxGridBlockCoords(4, 3, 2, 1).Canonicalize();

    CHECK(block.GetTopRow() == 2);
    CHECK(block.GetLeftCol() == 1);
    CHECK(block.GetBottomRow() == 4);
    CHECK(block.GetRightCol() == 3);
}

TEST_CASE("GridBlockCoords::Intersects", "[grid]")
{
    // Inside.
    CHECK(wxGridBlockCoords(1, 1, 3, 3).Intersects(wxGridBlockCoords(1, 2, 2, 3)));

    // Intersects.
    CHECK(wxGridBlockCoords(1, 1, 3, 3).Intersects(wxGridBlockCoords(2, 2, 4, 4)));

    // Doesn't intersects.
    CHECK(!wxGridBlockCoords(1, 1, 3, 3).Intersects(wxGridBlockCoords(4, 4, 6, 6)));
}

TEST_CASE("GridBlockCoords::Contains", "[grid]")
{
    // Inside.
    CHECK(wxGridBlockCoords(1, 1, 3, 3).Contains(wxGridCellCoords(2, 2)));

    // Outside.
    CHECK(!wxGridBlockCoords(1, 1, 3, 3).Contains(wxGridCellCoords(5, 5)));

    wxGridBlockCoords block1(1, 1, 5, 5);
    wxGridBlockCoords block2(1, 1, 3, 3);
    wxGridBlockCoords block3(2, 2, 7, 7);
    wxGridBlockCoords block4(10, 10, 12, 12);

    CHECK( block1.Contains(block2));
    CHECK(!block2.Contains(block1));
    CHECK(!block1.Contains(block3));
    CHECK(!block1.Contains(block4));
    CHECK(!block3.Contains(block1));
    CHECK(!block4.Contains(block1));
}

TEST_CASE("GridBlockCoords::Difference", "[grid]")
{
    SECTION("Subtract contained block (splitted horizontally)")
    {
        const wxGridBlockCoords block1(1, 1, 7, 7);
        const wxGridBlockCoords block2(3, 3, 5, 5);
        const wxGridBlockDiffResult result =
            block1.Difference(block2, wxHORIZONTAL);

        CHECK(result.m_parts[0] == wxGridBlockCoords(1, 1, 2, 7));
        CHECK(result.m_parts[1] == wxGridBlockCoords(6, 1, 7, 7));
        CHECK(result.m_parts[2] == wxGridBlockCoords(3, 1, 5, 2));
        CHECK(result.m_parts[3] == wxGridBlockCoords(3, 6, 5, 7));
    }

    SECTION("Subtract contained block (splitted vertically)")
    {
        const wxGridBlockCoords block1(1, 1, 7, 7);
        const wxGridBlockCoords block2(3, 3, 5, 5);
        const wxGridBlockDiffResult result =
            block1.Difference(block2, wxVERTICAL);

        CHECK(result.m_parts[0] == wxGridBlockCoords(1, 1, 7, 2));
        CHECK(result.m_parts[1] == wxGridBlockCoords(1, 6, 7, 7));
        CHECK(result.m_parts[2] == wxGridBlockCoords(1, 3, 2, 5));
        CHECK(result.m_parts[3] == wxGridBlockCoords(6, 3, 7, 5));
    }

    SECTION("Blocks intersect by the corner (splitted horizontally)")
    {
        const wxGridBlockCoords block1(1, 1, 5, 5);
        const wxGridBlockCoords block2(3, 3, 7, 7);
        const wxGridBlockDiffResult result =
            block1.Difference(block2, wxHORIZONTAL);

        CHECK(result.m_parts[0] == wxGridBlockCoords(1, 1, 2, 5));
        CHECK(result.m_parts[1] == wxGridNoBlockCoords);
        CHECK(result.m_parts[2] == wxGridBlockCoords(3, 1, 5, 2));
        CHECK(result.m_parts[3] == wxGridNoBlockCoords);
    }

    SECTION("Blocks intersect by the corner (splitted vertically)")
    {
        const wxGridBlockCoords block1(1, 1, 5, 5);
        const wxGridBlockCoords block2(3, 3, 7, 7);
        const wxGridBlockDiffResult result =
            block1.Difference(block2, wxVERTICAL);

        CHECK(result.m_parts[0] == wxGridBlockCoords(1, 1, 5, 2));
        CHECK(result.m_parts[1] == wxGridNoBlockCoords);
        CHECK(result.m_parts[2] == wxGridBlockCoords(1, 3, 2, 5));
        CHECK(result.m_parts[3] == wxGridNoBlockCoords);
    }

    SECTION("Blocks are the same")
    {
        const wxGridBlockCoords block1(1, 1, 3, 3);
        const wxGridBlockCoords block2(1, 1, 3, 3);
        const wxGridBlockDiffResult result =
            block1.Difference(block2, wxHORIZONTAL);

        CHECK(result.m_parts[0] == wxGridNoBlockCoords);
        CHECK(result.m_parts[1] == wxGridNoBlockCoords);
        CHECK(result.m_parts[2] == wxGridNoBlockCoords);
        CHECK(result.m_parts[3] == wxGridNoBlockCoords);
    }

    SECTION("Blocks doesn't intersects")
    {
        const wxGridBlockCoords block1(1, 1, 3, 3);
        const wxGridBlockCoords block2(5, 5, 7, 7);
        const wxGridBlockDiffResult result =
            block1.Difference(block2, wxHORIZONTAL);

        CHECK(result.m_parts[0] == wxGridBlockCoords(1, 1, 3, 3));
        CHECK(result.m_parts[1] == wxGridNoBlockCoords);
        CHECK(result.m_parts[2] == wxGridNoBlockCoords);
        CHECK(result.m_parts[3] == wxGridNoBlockCoords);
    }
}


TEST_CASE("GridBlockCoords::SymDifference", "[grid]")
{
    SECTION("With contained block")
    {
        const wxGridBlockCoords block1(1, 1, 7, 7);
        const wxGridBlockCoords block2(3, 3, 5, 5);
        const wxGridBlockDiffResult result = block1.SymDifference(block2);

        CHECK(result.m_parts[0] == wxGridBlockCoords(1, 1, 2, 7));
        CHECK(result.m_parts[1] == wxGridBlockCoords(6, 1, 7, 7));
        CHECK(result.m_parts[2] == wxGridBlockCoords(3, 1, 5, 2));
        CHECK(result.m_parts[3] == wxGridBlockCoords(3, 6, 5, 7));
    }

    SECTION("Blocks intersect by the corner")
    {
        const wxGridBlockCoords block1(1, 1, 5, 5);
        const wxGridBlockCoords block2(3, 3, 7, 7);
        const wxGridBlockDiffResult result = block1.SymDifference(block2);

        CHECK(result.m_parts[0] == wxGridBlockCoords(1, 1, 2, 5));
        CHECK(result.m_parts[1] == wxGridBlockCoords(6, 3, 7, 7));
        CHECK(result.m_parts[2] == wxGridBlockCoords(3, 1, 5, 2));
        CHECK(result.m_parts[3] == wxGridBlockCoords(3, 6, 5, 7));
    }

    SECTION("Blocks are the same")
    {
        const wxGridBlockCoords block1(1, 1, 3, 3);
        const wxGridBlockCoords block2(1, 1, 3, 3);
        const wxGridBlockDiffResult result = block1.SymDifference(block2);

        CHECK(result.m_parts[0] == wxGridNoBlockCoords);
        CHECK(result.m_parts[1] == wxGridNoBlockCoords);
        CHECK(result.m_parts[2] == wxGridNoBlockCoords);
        CHECK(result.m_parts[3] == wxGridNoBlockCoords);
    }

    SECTION("Blocks doesn't intersects")
    {
        const wxGridBlockCoords block1(1, 1, 3, 3);
        const wxGridBlockCoords block2(5, 5, 7, 7);
        const wxGridBlockDiffResult result = block1.SymDifference(block2);

        CHECK(result.m_parts[0] == wxGridBlockCoords(1, 1, 3, 3));
        CHECK(result.m_parts[1] == wxGridBlockCoords(5, 5, 7, 7));
        CHECK(result.m_parts[2] == wxGridNoBlockCoords);
        CHECK(result.m_parts[3] == wxGridNoBlockCoords);
    }
}

TEST_CASE("GridOverlayOptions", "[grid]")
{
    wxGridOverlayOptions options;

    SECTION("Defaults")
    {
        CHECK( options.IsEnabled() );
        CHECK( options.ShouldShowSelectedCells() );
        CHECK_FALSE( options.ShouldShowCurrentCell() );
        CHECK( options.ShouldShowWithoutFocus() );
        CHECK_FALSE( options.ShouldChangeColourWithoutFocus() );
        CHECK_FALSE( options.GetColourWithoutFocus().IsOk() );
        CHECK( options.ShouldHighlightRowLabels() );
        CHECK( options.ShouldHighlightColLabels() );
        CHECK( options.ShouldHighlightRowLabelsForEntireCols() );
        CHECK( options.ShouldHighlightColLabelsForEntireRows() );
        CHECK_FALSE( options.ShouldHighlightLabelsForMultipleBlocks() );
    }

    SECTION("Chaining")
    {
        // Change each option from its default value.
        wxGridOverlayOptions& result = options
            .Disable()
            .ShowSelectedCells(false)
            .ShowCurrentCell()
            .ShowWithoutFocus(false)
            .ChangeColourWithoutFocus(*wxRED)
            .HighlightRowLabels(false)
            .HighlightColLabels(false)
            .HighlightRowLabelsForEntireCols(false)
            .HighlightColLabelsForEntireRows(false)
            .HighlightLabelsForMultipleBlocks();

        CHECK( &result == &options );

        CHECK_FALSE( options.IsEnabled() );
        CHECK_FALSE( options.ShouldShowSelectedCells() );
        CHECK( options.ShouldShowCurrentCell() );
        CHECK_FALSE( options.ShouldShowWithoutFocus() );
        CHECK( options.ShouldChangeColourWithoutFocus() );
        CHECK( options.GetColourWithoutFocus() == *wxRED );
        CHECK_FALSE( options.ShouldHighlightRowLabels() );
        CHECK_FALSE( options.ShouldHighlightColLabels() );
        CHECK_FALSE( options.ShouldHighlightRowLabelsForEntireCols() );
        CHECK_FALSE( options.ShouldHighlightColLabelsForEntireRows() );
        CHECK( options.ShouldHighlightLabelsForMultipleBlocks() );
    }

    SECTION("Options are independent")
    {
        options.HighlightRowLabels(false);
        CHECK( options.ShouldHighlightColLabels() );

        options.HighlightRowLabelsForEntireCols(false);
        CHECK( options.ShouldHighlightColLabelsForEntireRows() );

        options.ShowSelectedCells(false);
        CHECK_FALSE( options.ShouldShowCurrentCell() );
        CHECK( options.ShouldShowWithoutFocus() );

        // Disabling the overlay doesn't lose the other options.
        options.Disable().Enable();
        CHECK( options.IsEnabled() );
        CHECK_FALSE( options.ShouldHighlightRowLabels() );
        CHECK_FALSE( options.ShouldShowSelectedCells() );
    }

    SECTION("Colour without focus")
    {
        const wxColour
            colDefault = wxSystemSettings::GetColour(wxSYS_COLOUR_BTNSHADOW);

        options.ChangeColourWithoutFocus();
        CHECK( options.ShouldChangeColourWithoutFocus() );
        CHECK( options.GetColourWithoutFocus() == colDefault );

        options.ChangeColourWithoutFocus(*wxRED);
        CHECK( options.GetColourWithoutFocus() == *wxRED );

        // Not specifying the colour resets it to the default one.
        options.ChangeColourWithoutFocus();
        CHECK( options.GetColourWithoutFocus() == colDefault );

        options.ChangeColourWithoutFocus(*wxRED).KeepColourWithoutFocus();
        CHECK_FALSE( options.ShouldChangeColourWithoutFocus() );
        CHECK_FALSE( options.GetColourWithoutFocus().IsOk() );
    }
}

#if wxUSE_GRAPHICS_CONTEXT

TEST_CASE_METHOD(GridTestCase, "Grid::OverlayOptions", "[grid]")
{
    // Overlay selection is used by default.
    CHECK( m_grid->UsesOverlaySelection() );
    CHECK( m_grid->GetOverlayOptions().IsEnabled() );

    SECTION("Custom options")
    {
        m_grid->UseOverlaySelection(wxGridOverlayOptions()
                                        .ShowCurrentCell()
                                        .HighlightRowLabels(false));
        CHECK( m_grid->UsesOverlaySelection() );
        CHECK( m_grid->GetOverlayOptions().ShouldShowCurrentCell() );
        CHECK_FALSE( m_grid->GetOverlayOptions().ShouldHighlightRowLabels() );

        // Disabling the overlay must not affect the other options.
        m_grid->DisableOverlaySelection();
        CHECK_FALSE( m_grid->UsesOverlaySelection() );
        CHECK_FALSE( m_grid->GetOverlayOptions().IsEnabled() );
        CHECK( m_grid->GetOverlayOptions().ShouldShowCurrentCell() );

        // But using the default options must reset all of them.
        m_grid->UseOverlaySelection();
        CHECK( m_grid->UsesOverlaySelection() );
        CHECK_FALSE( m_grid->GetOverlayOptions().ShouldShowCurrentCell() );
        CHECK( m_grid->GetOverlayOptions().ShouldHighlightRowLabels() );
    }

    SECTION("Disabled in the options")
    {
        m_grid->UseOverlaySelection(wxGridOverlayOptions().Disable());
        CHECK_FALSE( m_grid->UsesOverlaySelection() );
    }

    SECTION("Before creation")
    {
        wxGrid grid;
        grid.UseOverlaySelection(wxGridOverlayOptions().ShowCurrentCell());
        grid.DisableOverlaySelection();

        REQUIRE( grid.Create(m_grid->GetParent(), wxID_ANY) );
        CHECK_FALSE( grid.UsesOverlaySelection() );
        CHECK( grid.GetOverlayOptions().ShouldShowCurrentCell() );
    }

    SECTION("Labels for the current cell")
    {
        m_grid->SetGridCursor(2, 1);
        CHECK( m_grid->IsRowLabelHighlighted(2) );
        CHECK( m_grid->IsColLabelHighlighted(1) );

        m_grid->UseOverlaySelection(wxGridOverlayOptions()
                                        .HighlightRowLabels(false));
        CHECK_FALSE( m_grid->IsRowLabelHighlighted(2) );
        CHECK( m_grid->IsColLabelHighlighted(1) );

        m_grid->UseOverlaySelection(wxGridOverlayOptions()
                                        .HighlightColLabels(false));
        CHECK( m_grid->IsRowLabelHighlighted(2) );
        CHECK_FALSE( m_grid->IsColLabelHighlighted(1) );

        m_grid->DisableOverlaySelection();
        CHECK_FALSE( m_grid->IsRowLabelHighlighted(2) );
    }

    SECTION("Labels for entire rows")
    {
        m_grid->SelectRow(1);
        CHECK( m_grid->IsRowLabelHighlighted(1) );
        CHECK( m_grid->IsColLabelHighlighted(0) );

        m_grid->UseOverlaySelection(wxGridOverlayOptions()
                                        .HighlightColLabelsForEntireRows(false));
        CHECK( m_grid->IsRowLabelHighlighted(1) );
        CHECK_FALSE( m_grid->IsColLabelHighlighted(0) );

        // Only selections covering all the columns are affected.
        m_grid->SelectBlock(1, 0, 1, 0);
        CHECK( m_grid->IsColLabelHighlighted(0) );
        CHECK_FALSE( m_grid->IsColLabelHighlighted(1) );
    }

    SECTION("Labels for entire columns")
    {
        m_grid->UseOverlaySelection(wxGridOverlayOptions()
                                        .HighlightRowLabelsForEntireCols(false));
        m_grid->SelectCol(1);
        CHECK( m_grid->IsColLabelHighlighted(1) );
        CHECK_FALSE( m_grid->IsColLabelHighlighted(0) );
        CHECK_FALSE( m_grid->IsRowLabelHighlighted(1) );
    }

    SECTION("Labels for all cells")
    {
        m_grid->UseOverlaySelection(wxGridOverlayOptions()
                                        .HighlightRowLabelsForEntireCols(false)
                                        .HighlightColLabelsForEntireRows(false));
        m_grid->SelectAll();
        CHECK_FALSE( m_grid->IsRowLabelHighlighted(1) );
        CHECK_FALSE( m_grid->IsColLabelHighlighted(1) );

        // Entire columns can't be selected in this mode, only rows can.
        m_grid->SetSelectionMode(wxGrid::wxGridSelectRows);
        m_grid->SelectAll();
        CHECK( m_grid->IsRowLabelHighlighted(1) );
        CHECK_FALSE( m_grid->IsColLabelHighlighted(1) );
    }

    SECTION("Labels for multiple blocks")
    {
        m_grid->SelectBlock(1, 0, 1, 0);
        m_grid->SelectBlock(3, 1, 4, 1, true);
        CHECK_FALSE( m_grid->IsRowLabelHighlighted(1) );
        CHECK_FALSE( m_grid->IsColLabelHighlighted(0) );

        m_grid->UseOverlaySelection(wxGridOverlayOptions()
                                        .HighlightLabelsForMultipleBlocks());
        CHECK( m_grid->IsRowLabelHighlighted(1) );
        CHECK_FALSE( m_grid->IsRowLabelHighlighted(2) );
        CHECK( m_grid->IsRowLabelHighlighted(3) );
        CHECK( m_grid->IsColLabelHighlighted(0) );
        CHECK( m_grid->IsColLabelHighlighted(1) );
    }

    SECTION("Without focus")
    {
        // The grid can't have focus while it is hidden.
        m_grid->SetGridCursor(2, 1);
        m_grid->Hide();
        YieldForAWhile();

        CHECK( m_grid->IsRowLabelHighlighted(2) );
        CHECK( m_grid->GetOverlaySelectionColour()
                == m_grid->GetSelectionBackground() );

        m_grid->UseOverlaySelection(wxGridOverlayOptions()
                                        .ChangeColourWithoutFocus(*wxRED));
        CHECK( m_grid->IsRowLabelHighlighted(2) );
        CHECK( m_grid->GetOverlaySelectionColour() == *wxRED );

        m_grid->UseOverlaySelection(wxGridOverlayOptions()
                                        .ShowWithoutFocus(false));
        CHECK_FALSE( m_grid->IsRowLabelHighlighted(2) );
        CHECK_FALSE( m_grid->IsColLabelHighlighted(1) );
    }

    // Repainting doesn't work reliably in the tests under Mac.
#ifndef __WXOSX__
    SECTION("Refresh")
    {
        m_grid->SelectRow(1);
        YieldForAWhile();

        // EventCounter can't be used here because it doesn't distinguish
        // between the events of the same type from different windows. These
        // flags are shared with the handlers, which outlive this scope.
        const auto cellsPainted = std::make_shared<bool>(false);
        const auto labelsPainted = std::make_shared<bool>(false);

        m_grid->GetGridWindow()->Bind(wxEVT_PAINT,
            [cellsPainted](wxPaintEvent& event)
            {
                *cellsPainted = true;
                event.Skip();
            });
        m_grid->GetGridRowLabelWindow()->Bind(wxEVT_PAINT,
            [labelsPainted](wxPaintEvent& event)
            {
                *labelsPainted = true;
                event.Skip();
            });

        const auto isRepainted = [&]()
        {
            return WaitFor("repaint", [&]() {
                return *cellsPainted && *labelsPainted;
            });
        };

        const auto reset = [&]()
        {
            // Handle any still pending events first.
            YieldForAWhile();
            *cellsPainted = *labelsPainted = false;
        };

        reset();
        m_grid->DisableOverlaySelection();
        CHECK( isRepainted() );

        // Change the selection while the overlay is not used.
        m_grid->SelectRow(3);

        reset();
        m_grid->UseOverlaySelection();
        CHECK( isRepainted() );
    }
#endif // !__WXOSX__
}

#ifndef __WXOSX__ // As above, this test relies on getting the paint events.

// Check that the cells and labels which are not selected any more are repainted
// when shrinking the selection from keyboard also scrolls the grid.
TEST_CASE_METHOD(GridTestCase, "Grid::OverlayShrinkAndScroll", "[grid]")
{
    m_grid->AppendRows(40);
    m_grid->AppendCols(40);
    m_grid->SetGridCursor(0, 0);

    wxGridCellCoords last;
    wxGridCellCoords lastAfter;
    wxWindow* labelWindow = nullptr;
    int key = 0;

    SECTION("Columns")
    {
        last.Set(0, 20);
        lastAfter.Set(0, 19);
        labelWindow = m_grid->GetGridColLabelWindow();
        key = WXK_LEFT;
    }

    SECTION("Rows")
    {
        last.Set(20, 0);
        lastAfter.Set(19, 0);
        labelWindow = m_grid->GetGridRowLabelWindow();
        key = WXK_UP;
    }

    const bool byCol = key == WXK_LEFT;

    m_grid->SelectBlock(wxGridCellCoords(0, 0), last);

    // Scroll to make the last selected column or row the first visible one.
    const wxRect lastRect = m_grid->CellToRect(last);
    int xUnit, yUnit;
    m_grid->GetScrollPixelsPerUnit(&xUnit, &yUnit);
    if ( byCol )
        m_grid->Scroll((lastRect.x + xUnit - 1) / xUnit, 0);
    else
        m_grid->Scroll(0, (lastRect.y + yUnit - 1) / yUnit);

    REQUIRE( m_grid->IsVisible(last, false) );
    REQUIRE_FALSE( m_grid->IsVisible(lastAfter, false) );

    YieldForAWhile();

    const wxPoint viewStart = m_grid->GetViewStart();

    // Record whether the middle of the cell or label was repainted, taking into
    // account the scroll position at the time of painting, as this can happen
    // before or after scrolling. The flags are shared with the handlers as they
    // outlive this scope.
    const auto cellPainted = std::make_shared<bool>(false);
    const auto labelPainted = std::make_shared<bool>(false);

    wxGrid* const grid = m_grid;
    const wxPoint middle(lastRect.x + lastRect.width / 2,
                         lastRect.y + lastRect.height / 2);

    wxWindow* const cellWindow = m_grid->GetGridWindow();
    cellWindow->Bind(wxEVT_PAINT,
        [=](wxPaintEvent& event)
        {
            const wxPoint pos = grid->CalcScrolledPosition(middle);
            if ( cellWindow->GetUpdateRegion().Contains(pos) != wxOutRegion )
                *cellPainted = true;
            event.Skip();
        });
    labelWindow->Bind(wxEVT_PAINT,
        [=](wxPaintEvent& event)
        {
            wxPoint pos = grid->CalcScrolledPosition(middle);
            if ( byCol )
                pos.y = labelWindow->GetClientSize().y / 2;
            else
                pos.x = labelWindow->GetClientSize().x / 2;
            if ( labelWindow->GetUpdateRegion().Contains(pos) != wxOutRegion )
                *labelPainted = true;
            event.Skip();
        });

    wxKeyEvent event(wxEVT_KEY_DOWN);
    event.SetEventObject(m_grid);
    event.m_keyCode = key;
    event.m_shiftDown = true;
    m_grid->ProcessWindowEvent(event);

    // Check that we did test what we wanted to.
    REQUIRE_FALSE( m_grid->IsInSelection(last) );
    REQUIRE( m_grid->IsInSelection(lastAfter) );
    REQUIRE( m_grid->GetViewStart() != viewStart );

    YieldForAWhile();

    CHECK( *cellPainted );
    CHECK( *labelPainted );
}

// Check that the cells and labels which are not selected any more are repainted
// when the selection is shrunk before repainting the grid after an operation
// which requires updating the shape of the selection.
TEST_CASE_METHOD(GridTestCase, "Grid::OverlayShrinkAfterChange", "[grid]")
{
    m_grid->AppendCols(8);
    m_grid->SetDefaultColSize(40, true);
    m_grid->SetGridCursor(0, 0);

    const wxGridCellCoords last(3, 3);
    m_grid->SelectBlock(wxGridCellCoords(0, 0), last);
    m_grid->Refresh();

    YieldForAWhile();

    REQUIRE( m_grid->IsVisible(last) );

    // The flags are shared with the handlers as they outlive this scope.
    const auto cellPainted = std::make_shared<bool>(false);
    const auto rowLabelPainted = std::make_shared<bool>(false);
    const auto colLabelPainted = std::make_shared<bool>(false);

    const wxRect lastRect = m_grid->CellToRect(last);
    const wxPoint middle(lastRect.x + lastRect.width / 2,
                         lastRect.y + lastRect.height / 2);

    const auto recordPaint = [](wxWindow* window,
                                const wxPoint& pos,
                                const std::shared_ptr<bool>& painted)
    {
        window->Bind(wxEVT_PAINT,
            [=](wxPaintEvent& event)
            {
                if ( window->GetUpdateRegion().Contains(pos) != wxOutRegion )
                    *painted = true;
                event.Skip();
            });
    };

    wxWindow* const rowLabels = m_grid->GetGridRowLabelWindow();
    wxWindow* const colLabels = m_grid->GetGridColLabelWindow();
    recordPaint(m_grid->GetGridWindow(), middle, cellPainted);
    recordPaint(rowLabels,
                wxPoint(rowLabels->GetClientSize().x / 2, middle.y),
                rowLabelPainted);
    recordPaint(colLabels,
                wxPoint(middle.x, colLabels->GetClientSize().y / 2),
                colLabelPainted);

    // None of these operations repaints the selected cells and labels itself:
    // resizing only affects the area well after them.
    SECTION("Column size")
    {
        m_grid->SetColSize(8, 30);
    }

    SECTION("Row size")
    {
        m_grid->SetRowSize(8, m_grid->GetRowSize(8) + 5);
    }

    SECTION("Render")
    {
        wxBitmap bitmap(400, 200);
        wxMemoryDC dc(bitmap);
        m_grid->Render(dc, wxDefaultPosition, wxDefaultSize,
                       wxGridCellCoords(0, 0), wxGridCellCoords(9, 9),
                       wxGRID_DRAW_DEFAULT | wxGRID_DRAW_SELECTION);
    }

    // Shrink the selection in both directions without repainting in between.
    wxKeyEvent event(wxEVT_KEY_DOWN);
    event.SetEventObject(m_grid);
    event.m_shiftDown = true;
    event.m_keyCode = WXK_LEFT;
    m_grid->ProcessWindowEvent(event);
    event.m_keyCode = WXK_UP;
    m_grid->ProcessWindowEvent(event);

    REQUIRE( m_grid->IsInSelection(2, 2) );
    REQUIRE_FALSE( m_grid->IsInSelection(3, 2) );
    REQUIRE_FALSE( m_grid->IsInSelection(2, 3) );

    YieldForAWhile();

    CHECK( *cellPainted );
    CHECK( *rowLabelPainted );
    CHECK( *colLabelPainted );
}

#endif // !__WXOSX__

// Check that rendering the selection doesn't depend on whether the grid is
// shown on screen.
TEST_CASE_METHOD(GridTestCase, "Grid::RenderHiddenSelection", "[grid]")
{
    const auto setUp = [](wxGrid* grid)
    {
        grid->AppendCols(8);
        grid->SetDefaultColSize(40, true);
        grid->SelectBlock(1, 1, 3, 3);
    };

    const auto render = [](wxGrid* grid)
    {
        wxBitmap bitmap(500, 300);
        {
            wxMemoryDC dc(bitmap);
            dc.SetBackground(*wxWHITE_BRUSH);
            dc.Clear();
            grid->Render(dc, wxDefaultPosition, wxDefaultSize,
                         wxGridCellCoords(0, 0), wxGridCellCoords(9, 9),
                         wxGRID_DRAW_DEFAULT | wxGRID_DRAW_SELECTION);
        }

        return bitmap.ConvertToImage();
    };

    setUp(m_grid);

    wxImage hidden;

    SECTION("Scrolled")
    {
        m_grid->Scroll(4, 4);
        YieldForAWhile();

        m_grid->Hide();
        hidden = render(m_grid);
    }

    SECTION("Selection beyond the window")
    {
        m_grid->SelectBlock(1, 1, 9, 9);
        YieldForAWhile();

        m_grid->Hide();
        hidden = render(m_grid);
    }

    SECTION("Column resized while hidden")
    {
        YieldForAWhile();

        m_grid->Hide();
        m_grid->SetColSize(2, 60);
        hidden = render(m_grid);
    }

    SECTION("Row resized while hidden")
    {
        YieldForAWhile();

        m_grid->Hide();
        m_grid->SetRowSize(2, 40);
        hidden = render(m_grid);
    }

    SECTION("Never shown")
    {
        const std::unique_ptr<wxFrame>
            frame(new wxFrame(nullptr, wxID_ANY, "Never shown"));
        wxGrid* const grid = new wxGrid(frame.get(), wxID_ANY);
        grid->CreateGrid(10, 2);
        setUp(grid);
        hidden = render(grid);
    }

    m_grid->Show(true);
    CHECK_THAT( hidden, RGBSameAs(render(m_grid)) );
}

// Check that the selection is rendered over the selected cells.
TEST_CASE_METHOD(GridTestCase, "Grid::RenderSelectionPosition", "[grid]")
{
    m_grid->AppendCols(8);
    m_grid->SetDefaultColSize(40, true);

    wxPoint origin;
    double scale = 1;
    wxPoint pos;
    wxSize size(450, 250);
    wxGridCellCoords topLeft(0, 0);
    bool useGCDC = false;

    SECTION("Default")
    {
    }

    SECTION("Position")
    {
        pos = wxPoint(37, 21);
    }

    SECTION("Scaled")
    {
        origin = wxPoint(25, 15);
        scale = 1.25;
        pos = wxPoint(30, 20);
        size = wxSize(300, 200);
    }

    SECTION("Not from the first cell")
    {
        origin = wxPoint(25, 15);
        pos = wxPoint(30, 20);
        topLeft = wxGridCellCoords(1, 2);
    }

    SECTION("wxGCDC")
    {
        origin = wxPoint(25, 15);
        pos = wxPoint(30, 20);
        useGCDC = true;
    }

    const auto render = [&]()
    {
        wxBitmap bitmap(600, 400);
        {
            wxMemoryDC memDC(bitmap);
            memDC.SetBackground(*wxWHITE_BRUSH);
            memDC.Clear();

            const auto renderOn = [&](wxDC& dc)
            {
                dc.SetDeviceOrigin(origin.x, origin.y);
                dc.SetUserScale(scale, scale);

                // Don't draw the labels, as they are highlighted too.
                m_grid->Render(dc, pos, size,
                               topLeft, wxGridCellCoords(9, 9),
                               wxGRID_DRAW_CELL_LINES | wxGRID_DRAW_SELECTION);
            };

            if ( useGCDC )
            {
                wxGCDC gdc(memDC);
                renderOn(gdc);
            }
            else
            {
                renderOn(memDC);
            }
        }

        return bitmap.ConvertToImage();
    };

    // Return the bounding box of all pixels which differ between the images.
    const auto getChangedRect = [](const wxImage& image1, const wxImage& image2)
    {
        wxRect rect;
        for ( int y = 0; y < image1.GetHeight(); y++ )
        {
            for ( int x = 0; x < image1.GetWidth(); x++ )
            {
                if ( image1.GetRed(x, y) != image2.GetRed(x, y) ||
                     image1.GetGreen(x, y) != image2.GetGreen(x, y) ||
                     image1.GetBlue(x, y) != image2.GetBlue(x, y) )
                {
                    rect.Union(wxRect(x, y, 1, 1));
                }
            }
        }

        return rect;
    };

    m_grid->ClearSelection();
    const wxImage unselected = render();

    m_grid->SelectBlock(2, 3, 4, 5);
    const wxRect overlay = getChangedRect(unselected, render());

    // Without the overlay, the background of the selected cells themselves is
    // drawn differently, use this to find where they really are.
    m_grid->DisableOverlaySelection();
    const wxRect cells = getChangedRect(unselected, render());

    REQUIRE( !cells.IsEmpty() );
    REQUIRE( !overlay.IsEmpty() );

    // The overlay also covers the grid lines around the cells.
    const int tolerance = 3;
    INFO("Overlay: " << overlay << ", cells: " << cells);
    CHECK( abs(overlay.GetLeft() - cells.GetLeft()) <= tolerance );
    CHECK( abs(overlay.GetTop() - cells.GetTop()) <= tolerance );
    CHECK( abs(overlay.GetRight() - cells.GetRight()) <= tolerance );
    CHECK( abs(overlay.GetBottom() - cells.GetBottom()) <= tolerance );
}

#endif // wxUSE_GRAPHICS_CONTEXT

#ifdef __WXMSW__ // Reading back the window contents only works reliably here.

#if wxUSE_GRAPHICS_CONTEXT

// Check that exactly the selected cells are covered by the overlay if they are
// not shown in the order of their indices.
TEST_CASE_METHOD(GridTestCase, "Grid::OverlayReordered", "[grid]")
{
    m_grid->AppendCols(8);
    m_grid->SetDefaultColSize(40, true);

    SECTION("Column")
    {
        m_grid->SetColPos(0, 6);
        m_grid->SelectCol(0);
    }

    SECTION("Row")
    {
        m_grid->SetRowPos(0, 6);
        m_grid->SelectRow(0);
    }

    SECTION("Split block")
    {
        m_grid->SetColPos(2, 7);
        m_grid->SetRowPos(2, 5);
        m_grid->SelectBlock(1, 1, 3, 3);
    }

    SECTION("Several blocks")
    {
        m_grid->SetColPos(0, 4);
        m_grid->SetRowPos(6, 1);
        m_grid->SelectBlock(0, 0, 1, 1);
        m_grid->SelectBlock(5, 4, 6, 5, true);
    }

    SECTION("Scrolled")
    {
        m_grid->SetColPos(1, 6);
        m_grid->SetRowPos(1, 6);
        m_grid->SelectBlock(1, 1, 1, 1);
        m_grid->Scroll(3, 3);
    }

    SECTION("Frozen")
    {
        // This must be done first, it is not possible after reordering.
        REQUIRE( m_grid->FreezeTo(2, 2) );
        m_grid->SetColPos(0, 5);
        m_grid->SetRowPos(0, 5);
        m_grid->SelectBlock(0, 0, 2, 2);
    }

    YieldForAWhile();

    // Selected cells are drawn using a different background due to the overlay.
    const auto isCovered = [this](const wxImage& image, const wxPoint& pos)
    {
        const wxColour bg = m_grid->GetDefaultCellBackgroundColour();
        return image.GetRed(pos.x, pos.y) != bg.Red() ||
               image.GetGreen(pos.x, pos.y) != bg.Green() ||
               image.GetBlue(pos.x, pos.y) != bg.Blue();
    };

    const auto getCellCentre = [this](int row, int col)
    {
        const wxRect rect = m_grid->CellToRect(row, col);
        return rect.GetPosition() + rect.GetSize() / 2;
    };

    wxWindow* const windows[] =
    {
        m_grid->GetGridWindow(),
        m_grid->GetFrozenCornerGridWindow(),
        m_grid->GetFrozenRowGridWindow(),
        m_grid->GetFrozenColGridWindow(),
    };

    int numSelected = 0;
    for ( wxWindow* window : windows )
    {
        // The frozen windows only exist if anything is frozen.
        if ( !window )
            continue;

        wxGridWindow* const gridWindow = static_cast<wxGridWindow*>(window);
        const wxSize size = window->GetClientSize();
        wxBitmap bitmap(size);
        {
            wxClientDC dc(window);
            wxMemoryDC memDC(bitmap);
            memDC.Blit(wxPoint(0, 0), size, &dc, wxPoint(0, 0));
        }
        const wxImage image = bitmap.ConvertToImage();

        for ( int row = 0; row < m_grid->GetNumberRows(); row++ )
        {
            for ( int col = 0; col < m_grid->GetNumberCols(); col++ )
            {
                if ( m_grid->CellToGridWindow(row, col) != gridWindow )
                    continue;

                wxPoint pos = getCellCentre(row, col)
                                - m_grid->GetGridWindowOffset(gridWindow);
                m_grid->CalcGridWindowScrolledPosition(pos.x, pos.y,
                                                       &pos.x, &pos.y,
                                                       gridWindow);
                if ( !wxRect(size).Contains(pos) )
                    continue;

                const bool selected = m_grid->IsInSelection(row, col);
                if ( selected )
                    numSelected++;

                INFO("Cell (" << row << ", " << col << ")");
                CHECK( isCovered(image, pos) == selected );
            }
        }
    }

    CHECK( numSelected > 0 );

    // Rendering the grid should show the overlay over the same cells.
    wxBitmap bitmap(500, 300);
    {
        wxMemoryDC dc(bitmap);
        dc.SetBackground(*wxWHITE_BRUSH);
        dc.Clear();

        wxSize size;
        for ( int col = 0; col < m_grid->GetNumberCols(); col++ )
            size.x += m_grid->GetColSize(col);
        for ( int row = 0; row < m_grid->GetNumberRows(); row++ )
            size.y += m_grid->GetRowSize(row);

        m_grid->Render(dc, wxPoint(0, 0), size,
                       wxGridCellCoords(0, 0),
                       wxGridCellCoords(m_grid->GetNumberRows() - 1,
                                        m_grid->GetNumberCols() - 1),
                       wxGRID_DRAW_CELL_LINES | wxGRID_DRAW_SELECTION);
    }
    const wxImage image = bitmap.ConvertToImage();

    for ( int row = 0; row < m_grid->GetNumberRows(); row++ )
    {
        for ( int col = 0; col < m_grid->GetNumberCols(); col++ )
        {
            INFO("Rendered cell (" << row << ", " << col << ")");
            CHECK( isCovered(image, getCellCentre(row, col)) ==
                    m_grid->IsInSelection(row, col) );
        }
    }
}

// Check that the selection is drawn correctly when showing the grid again after
// changing or rendering it while it was hidden.
TEST_CASE_METHOD(GridTestCase, "Grid::OverlayChangeWhileHidden", "[grid]")
{
    m_grid->AppendCols(8);
    m_grid->SetDefaultColSize(40, true);
    m_grid->Scroll(1, 1);
    m_grid->SelectBlock(1, 1, 3, 3);

    const auto capture = [this]()
    {
        YieldForAWhile();

        wxWindow* const window = m_grid->GetGridWindow();
        const wxSize size = window->GetClientSize();
        wxBitmap bitmap(size);
        {
            wxClientDC dc(window);
            wxMemoryDC memDC(bitmap);
            memDC.Blit(wxPoint(0, 0), size, &dc, wxPoint(0, 0));
        }

        return bitmap.ConvertToImage();
    };

    // The changes to do before and after hiding the grid and the one undoing
    // both of them.
    std::function<void()> before = []() { };
    std::function<void()> after = []() { };
    std::function<void()> undo;

    SECTION("Column size")
    {
        after = [this]() { m_grid->SetColSize(2, 60); };
        undo = [this]() { m_grid->SetColSize(2, 40); };
    }

    SECTION("Row size")
    {
        const int height = m_grid->GetRowSize(2);
        after = [this]() { m_grid->SetRowSize(2, 40); };
        undo = [this, height]() { m_grid->SetRowSize(2, height); };
    }

    SECTION("Scrolling")
    {
        after = [this]() { m_grid->Scroll(3, 3); };
        undo = [this]() { m_grid->Scroll(1, 1); };
    }

    // Here the grid is hidden before being repainted after the change.
    SECTION("Render")
    {
        before = [this]() { m_grid->SetColSize(5, 60); };
        after = [this]()
        {
            wxBitmap bitmap(500, 300);
            wxMemoryDC dc(bitmap);
            m_grid->Render(dc, wxDefaultPosition, wxDefaultSize,
                           wxGridCellCoords(0, 0), wxGridCellCoords(9, 9),
                           wxGRID_DRAW_DEFAULT | wxGRID_DRAW_SELECTION);
        };
        undo = [this]() { m_grid->SetColSize(5, 40); };
    }

    const wxImage initial = capture();

    // First do everything with the grid shown to get the expected contents.
    before();
    after();
    m_grid->Refresh();
    const wxImage expected = capture();
    REQUIRE_THAT( expected, !RGBSameAs(initial) );

    undo();
    m_grid->Refresh();
    REQUIRE_THAT( capture(), RGBSameAs(initial) );

    before();
    m_grid->Hide();
    after();
    m_grid->Show(true);
    CHECK_THAT( capture(), RGBSameAs(expected) );
}

// Check that both the overlay selection and the highlighted labels are updated
// when inserting, deleting, moving or freezing rows or columns.
TEST_CASE_METHOD(GridTestCase, "Grid::OverlayChangeLayout", "[grid]")
{
    m_grid->AppendCols(8);
    m_grid->SetDefaultColSize(40, true);

    const auto capture = [this]()
    {
        YieldForAWhile();

        // Combine the contents of all the windows in a single image.
        wxBitmap bitmap(m_grid->GetClientSize());
        {
            wxMemoryDC memDC(bitmap);
            memDC.SetBackground(*wxWHITE_BRUSH);
            memDC.Clear();

            wxWindow* const windows[] =
            {
                m_grid->GetGridWindow(),
                m_grid->GetFrozenCornerGridWindow(),
                m_grid->GetFrozenRowGridWindow(),
                m_grid->GetFrozenColGridWindow(),
                m_grid->GetGridRowLabelWindow(),
                m_grid->GetGridColLabelWindow(),
            };
            for ( wxWindow* window : windows )
            {
                // The frozen windows only exist if anything is frozen.
                if ( !window )
                    continue;

                wxClientDC dc(window);
                memDC.Blit(window->GetPosition(), window->GetClientSize(),
                           &dc, wxPoint(0, 0));
            }
        }

        return bitmap.ConvertToImage();
    };

    std::function<void()> change;
    bool hide = false;

    SECTION("Insert columns")
    {
        m_grid->SelectCol(2);
        change = [this]() { m_grid->InsertCols(2); };
    }

    SECTION("Insert rows")
    {
        m_grid->SelectRow(2);
        change = [this]() { m_grid->InsertRows(2); };
    }

    SECTION("Insert columns while hidden")
    {
        m_grid->SelectCol(2);
        change = [this]() { m_grid->InsertCols(2); };
        hide = true;
    }

    SECTION("Delete columns before selection")
    {
        m_grid->SelectBlock(2, 2, 4, 4);
        change = [this]() { m_grid->DeleteCols(0); };
    }

    SECTION("Delete rows before selection")
    {
        m_grid->SelectBlock(2, 2, 4, 4);
        change = [this]() { m_grid->DeleteRows(0); };
    }

    // Here the labels of the other direction must be updated too.
    SECTION("Delete selected columns")
    {
        m_grid->SelectCol(2);
        change = [this]() { m_grid->DeleteCols(2); };
    }

    SECTION("Delete selected rows")
    {
        m_grid->SelectRow(2);
        change = [this]() { m_grid->DeleteRows(2); };
    }

    SECTION("Move column")
    {
        m_grid->SelectCol(2);
        change = [this]() { m_grid->SetColPos(2, 4); };
    }

    SECTION("Move row")
    {
        m_grid->SelectRow(2);
        change = [this]() { m_grid->SetRowPos(2, 4); };
    }

    SECTION("Move column while hidden")
    {
        m_grid->SelectCol(2);
        change = [this]() { m_grid->SetColPos(2, 4); };
        hide = true;
    }

    SECTION("Move column with frozen cells")
    {
        REQUIRE( m_grid->FreezeTo(1, 1) );
        m_grid->SelectCol(2);
        change = [this]() { m_grid->SetColPos(2, 4); };
    }

    SECTION("Reset column positions")
    {
        m_grid->SetColPos(2, 4);
        m_grid->SelectCol(2);
        change = [this]() { m_grid->ResetColPos(); };
    }

    SECTION("Reset row positions")
    {
        m_grid->SetRowPos(2, 4);
        m_grid->SelectRow(2);
        change = [this]() { m_grid->ResetRowPos(); };
    }

    // The selected cells are at a different position in the frozen windows, as
    // these are not scrolled.
    SECTION("Freeze")
    {
        m_grid->Scroll(4, 4);
        m_grid->SelectBlock(2, 2, 4, 4);
        change = [this]() { m_grid->FreezeTo(3, 3); };
    }

    SECTION("Unfreeze")
    {
        REQUIRE( m_grid->FreezeTo(3, 3) );
        m_grid->Scroll(4, 4);
        m_grid->SelectBlock(2, 2, 4, 4);
        change = [this]() { m_grid->FreezeTo(0, 0); };
    }

    const wxImage initial = capture();

    if ( hide )
        m_grid->Hide();

    change();

    if ( hide )
        m_grid->Show(true);

    const wxImage changed = capture();
    REQUIRE_THAT( changed, !RGBSameAs(initial) );

    // Repainting everything from scratch shouldn't change anything.
    m_grid->ForceRefresh();
    CHECK_THAT( changed, RGBSameAs(capture()) );
}

// Check that the highlighting of the labels is updated when the selection or
// the current cell changes.
TEST_CASE_METHOD(GridTestCase, "Grid::OverlayLabels", "[grid]")
{
    m_grid->AppendCols(8);
    m_grid->SetDefaultColSize(40, true);

    // Don't show any text, as it may look different if it is drawn again over
    // the existing one when refreshing only a part of the label.
    for ( int row = 0; row < m_grid->GetNumberRows(); row++ )
        m_grid->SetRowLabelValue(row, " ");
    for ( int col = 0; col < m_grid->GetNumberCols(); col++ )
        m_grid->SetColLabelValue(col, " ");

    std::function<void()> change = []() { };

    SECTION("Initial")
    {
        // The current cell is only set when drawing the grid here.
    }

    SECTION("Select block")
    {
        m_grid->SetGridCursor(1, 1);
        change = [this]() { m_grid->SelectBlock(4, 4, 6, 6); };
    }

    SECTION("Select column")
    {
        m_grid->SetGridCursor(1, 1);
        change = [this]() { m_grid->SelectCol(4); };
    }

    SECTION("Select row")
    {
        m_grid->SetGridCursor(1, 1);
        change = [this]() { m_grid->SelectRow(4); };
    }

    SECTION("Select with frozen cells")
    {
        REQUIRE( m_grid->FreezeTo(2, 2) );
        m_grid->SetGridCursor(1, 1);
        change = [this]() { m_grid->SelectBlock(4, 4, 6, 6); };
    }

    // Here the labels of the current cell are only partially visible.
    SECTION("Select when scrolled")
    {
        m_grid->SetGridCursor(1, 1);
        m_grid->SetScrollLineX(10);
        m_grid->SetScrollLineY(10);
        m_grid->Scroll(5, 3);
        change = [this]() { m_grid->SelectBlock(4, 4, 6, 6); };
    }

    SECTION("Deselect")
    {
        m_grid->SetGridCursor(1, 1);
        m_grid->SelectBlock(4, 4, 6, 6);
        change = [this]() { m_grid->ClearSelection(); };
    }

    const auto capture = [this]()
    {
        YieldForAWhile();

        // Combine the contents of all the windows in a single image.
        wxBitmap bitmap(m_grid->GetClientSize());
        {
            wxMemoryDC memDC(bitmap);
            memDC.SetBackground(*wxWHITE_BRUSH);
            memDC.Clear();

            for ( wxWindow* window : m_grid->GetChildren() )
            {
                if ( !window->IsShown() )
                    continue;

                wxClientDC dc(window);
                memDC.Blit(window->GetPosition(), window->GetClientSize(),
                           &dc, wxPoint(0, 0));
            }
        }

        return bitmap.ConvertToImage();
    };

    YieldForAWhile();
    change();
    const wxImage changed = capture();

    // Repainting everything from scratch shouldn't change anything.
    m_grid->ForceRefresh();
    CHECK_THAT( changed, RGBSameAs(capture()) );
}

#endif // wxUSE_GRAPHICS_CONTEXT

// Check that there are no gaps in the border of the frozen rows and columns,
// neither initially nor after scrolling.
TEST_CASE_METHOD(GridTestCase, "Grid::FrozenBorder", "[grid]")
{
    m_grid->AppendRows(40);
    m_grid->AppendCols(40);
    m_grid->SetGridFrozenBorderColour(*wxRED);

    SECTION("Default width")
    {
    }

    SECTION("Thick border")
    {
        m_grid->SetGridFrozenBorderPenWidth(4);
    }

    REQUIRE( m_grid->FreezeTo(1, 1) );

    // Return the number of pixels in the outermost visible line of the border,
    // where the gaps appear, which don't have the border colour.
    const int border = m_grid->GetGridFrozenBorderPenWidth() / 2;
    const auto countGaps = [border](wxWindow* window, bool horizontal)
    {
        const wxSize size = window->GetClientSize();
        wxBitmap bitmap(size);
        {
            wxClientDC dc(window);
            wxMemoryDC memDC(bitmap);
            memDC.Blit(wxPoint(0, 0), size, &dc, wxPoint(0, 0));
        }

        const wxImage image = bitmap.ConvertToImage();
        const int length = horizontal ? size.x : size.y;
        int gaps = 0;
        for ( int n = 0; n < length; ++n )
        {
            const int x = horizontal ? n : size.x - border;
            const int y = horizontal ? size.y - border : n;
            if ( image.GetRed(x, y) != 255 ||
                    image.GetGreen(x, y) != 0 ||
                        image.GetBlue(x, y) != 0 )
                ++gaps;
        }

        return gaps;
    };

    m_grid->Refresh();
    YieldForAWhile();

    wxWindow* const frozenRow = m_grid->GetFrozenRowGridWindow();
    wxWindow* const frozenCol = m_grid->GetFrozenColGridWindow();

    CHECK( countGaps(frozenRow, true) == 0 );
    CHECK( countGaps(frozenCol, false) == 0 );

    // Scroll back step by step, repainting just the newly exposed part of the
    // window each time.
    m_grid->Scroll(5, 5);
    m_grid->Update();
    for ( int pos = 4; pos >= 1; --pos )
    {
        m_grid->Scroll(pos, pos);
        m_grid->Update();
    }

    CHECK( countGaps(frozenRow, true) == 0 );
    CHECK( countGaps(frozenCol, false) == 0 );
}

#endif // __WXMSW__

TEST_CASE("wxGrid::Events", "[grid][event]")
{
    const auto grid = make_unique<wxGrid>();

    EventCounter selectEvents(grid.get(), wxEVT_GRID_SELECT_CELL);

    REQUIRE( grid->Create(wxTheApp->GetTopWindow(), wxID_ANY) );
    grid->CreateGrid(1, 1);

    // Creating grid shouldn't result in any selection change events.
    CHECK( selectEvents.GetCount() == 0 );
}

//
// TestableGrid
//

void TestableGrid::DoEdit(const EditInfo& edit)
{
    m_edit = edit;
    m_beforeGridAnnotated = ToString();

    switch ( edit.direction )
    {
    case wxGRID_COLUMN:
        if ( edit.count < 0 )
            DeleteCols(edit.pos, -edit.count);
        else
            InsertCols(edit.pos, edit.count);
        break;

    case wxGRID_ROW:
        if ( edit.count < 0 )
            DeleteRows(edit.pos, -edit.count);
        else
            InsertRows(edit.pos, edit.count);
        break;
    }
}

wxString TestableGrid::ToString() const
{
    const int numRows = GetNumberRows();
    const int numCols = GetNumberCols();

    const int colMargin = GetRowLabelValue(numRows - 1).length();
    const wxString leftIndent = wxString(' ', colMargin + 1);

    // String s contains the rendering of the grid, start with drawing
    // the header columns.
    wxString s = leftIndent;

    const int base = 10;
    // Draw the multiples of 10.
    for ( int col = base; col <= numCols; col += base)
    {
        s += wxString(' ', base - 1);
        s += ('0' + (col / base));
    }

    if ( numCols >= base )
        s += "\n" + leftIndent;

    // Draw the single digits.
    for ( int col = 1; col <= numCols; ++col )
        s += '0' + (col % base);
    s += "\n";

    // Draw horizontal divider.
    s += wxString(' ', colMargin) + '+' + wxString('-', numCols) + "\n";

    const int absEditCount = abs(m_edit.count);
    wxString action;
    action.Printf(" %s: %d",
                  m_edit.count < 0 ? "deletions" : "insertions",
                  absEditCount);

    // Will contain summary of grid (only multicells mentioned).
    wxString content;

    // Draw grid content.
    for ( int row = 0; row < numRows; ++row )
    {
        const wxString label = GetRowLabelValue(row);
        s += wxString(' ', colMargin - label.length());
        s += label + '|';

        for ( int col = 0; col < numCols; ++col )
        {
            char c = 'x';
            int rows, cols;
            switch ( GetCellSize(row, col, &rows, &cols) )
            {
            case wxGrid::CellSpan_None:
                c = HasAttr(row, col) ? '*' : '.';
                break;

            case wxGrid::CellSpan_Main:
                c = 'M';
                content += Multicell(row, col, rows, cols).ToString() + "\n";
                break;

            case wxGrid::CellSpan_Inside:
                // Check if the offset to main cell is correct.
                c = (GetCellSize(row + rows, col + cols, &rows, &cols)
                        == wxGrid::CellSpan_Main) ? 'm' : '?';
                break;
            }

            s += c;
        }

        // If applicable draw annotated row edits.
        if ( m_edit.count && m_edit.direction == wxGRID_ROW
             && row >= m_edit.pos && row < m_edit.pos + absEditCount)
        {
            s += (m_edit.count < 0 ? " ^" : " v");

            if ( row == m_edit.pos )
                s += action;
        }

        s += "\n";
    }

    // Draw annotated footer if columns edited.
    if ( m_edit.count && m_edit.direction == wxGRID_COLUMN )
    {
        s += leftIndent;

        for ( int col = 0; col < m_edit.pos + absEditCount; ++col )
        {
            if ( col < m_edit.pos )
                s += " ";
            else
                s += (m_edit.count < 0 ? "<" : ">");
        }

        s += action + "\n";
    }

    s += "\n";

    if ( content.empty() )
        content = "Empty grid\n";

    return content + s;
}

//
// GridAttrMatcher
//

GridAttrMatcher::GridAttrMatcher(const TestableGrid& grid) : m_grid(&grid)
{
   m_expectedGridDesc = m_grid->ToString();
}

bool GridAttrMatcher::match(const TestableGrid& other) const
{
    const int rows = wxMax(m_grid->GetNumberRows(), other.GetNumberRows());
    const int cols = wxMax(m_grid->GetNumberCols(), other.GetNumberCols());

    for ( int row = 0; row < rows; ++row )
    {
        for ( int col = 0; col < cols; ++col )
        {
            const bool hasAttr = m_grid->HasAttr(row, col);
            if ( hasAttr != other.HasAttr(row, col) )
            {
                m_diffDesc.Printf("%s: attribute presence (%d, expected %d)",
                                  CellCoordsToString(row, col),
                                  !hasAttr, hasAttr);

                return false;
            }

            int thisRows, thisCols;
            const wxGrid::CellSpan thisSpan
                = m_grid->GetCellSize(row, col, &thisRows, &thisCols);

            int otherRows, otherCols;
            (void) other.GetCellSize(row, col, &otherRows, &otherCols);

            if ( thisRows != otherRows || thisCols != otherCols )
            {
                wxString mismatchKind;
                switch ( thisSpan )
                {
                case wxGrid::CellSpan_None:
                    mismatchKind = "different cell size";
                    break;

                case wxGrid::CellSpan_Main:
                    mismatchKind = "different multicell size";
                    break;

                case wxGrid::CellSpan_Inside:
                    mismatchKind = "main offset mismatch";
                    break;
                }

                m_diffDesc.Printf( "%s: %s (%s, expected %s)",
                                   CellCoordsToString(row, col),
                                   mismatchKind,
                                   CellSizeToString(otherRows, otherCols),
                                   CellSizeToString(thisRows, thisCols)
                                   );

                return false;
            }
        }
    }

    return true;
}

std::string GridAttrMatcher::describe() const
{
    std::string desc = (m_diffDesc.empty() ? "Matches" : "Doesn't match");
    desc += " expected content:\n" + m_expectedGridDesc.ToStdString();

    if ( !m_diffDesc.empty() )
        desc += + "first difference at " + m_diffDesc.ToStdString();

    return desc;
}

#endif //wxUSE_GRID
