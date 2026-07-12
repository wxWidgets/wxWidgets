///////////////////////////////////////////////////////////////////////////////
// Name:        tests/controls/dialogtest.cpp
// Purpose:     wxWindow unit test
// Author:      Vaclav Slavik
// Created:     2012-08-30
// Copyright:   (c) 2012 Vaclav Slavik
///////////////////////////////////////////////////////////////////////////////

#include "testprec.h"

#ifndef WX_PRECOMP
    #include "wx/app.h"
    #include "wx/textctrl.h"
#endif

#include "wx/testing.h"

#include "wx/msgdlg.h"
#include "wx/filedlg.h"
#include "wx/timer.h"

#if wxUSE_WIZARDDLG
    #include "wx/sizer.h"
    #include "wx/stattext.h"
    #include "wx/wizard.h"
#endif // wxUSE_WIZARDDLG

// This test suite tests helpers from wx/testing.h intended for testing of code
// that calls modal dialogs. It does not test the implementation of wxWidgets'
// dialogs.

TEST_CASE("Modal::MessageDialog", "[modal]")
{
    int rc;

#if wxUSE_FILEDLG
    #define FILE_DIALOG_TEST ,\
        wxExpectModal<wxFileDialog>(wxGetCwd() + "/test.txt").Optional()
#else
    #define FILE_DIALOG_TEST
#endif

    wxTEST_DIALOG
    (
        rc = wxMessageBox("Should I fail?", "Question", wxYES|wxNO),
        wxExpectModal<wxMessageDialog>(wxNO)
        FILE_DIALOG_TEST
    );

    CHECK( rc == wxNO );
}

#if wxUSE_FILEDLG
TEST_CASE("Modal::FileDialog", "[modal]")
{
#if defined(__WXQT__) && defined(__WINDOWS__)
    WARN("Skipping test known to fail under wxQt for Windows");
    return;
#else
    wxFileDialog dlg(nullptr);
    int rc;

    wxTEST_DIALOG
    (
        rc = dlg.ShowModal(),
        wxExpectModal<wxFileDialog>(wxGetCwd() + "/test.txt")
    );

    CHECK( rc == wxID_OK );

    CHECK( dlg.GetFilename() == "test.txt" );

#ifdef __WXGTK3__
    // The native file dialog in GTK+ 3 launches an async operation which tries
    // to dereference the already deleted dialog object if we don't let it to
    // complete before leaving this function.
    wxYield();
#endif
#endif
}
#endif

class MyDialog : public wxDialog
{
public:
    MyDialog(wxWindow *parent) : wxDialog(parent, wxID_ANY, "Entry"), m_value(-1)
    {
        // Dummy. Imagine it's a real dialog that shows some number-entry
        // controls.
    }

    int m_value;
};


template<>
class wxExpectModal<MyDialog> : public wxExpectModalBase<MyDialog>
{
public:
    wxExpectModal(int valueToSet) : m_valueToSet(valueToSet) {}

protected:
    virtual int OnInvoked(MyDialog *dlg) const override
    {
        // Simulate the user entering the expected number:
        dlg->m_value = m_valueToSet;
        return wxID_OK;
    }

    int m_valueToSet;
};

TEST_CASE("Modal::CustomDialog", "[modal]")
{
    MyDialog dlg(nullptr);

    wxTEST_DIALOG
    (
        dlg.ShowModal(),
        wxExpectModal<MyDialog>(42)
    );

    CHECK( dlg.m_value == 42 );
}


class MyModalDialog : public wxDialog
{
public:
    MyModalDialog() : wxDialog (nullptr, wxID_ANY, "Modal Dialog")
    {
        Bind( wxEVT_INIT_DIALOG, &MyModalDialog::OnInit, this );
    }

    void OnInit(wxInitDialogEvent& WXUNUSED(event))
    {
        m_wasModal = IsModal();

        if ( m_endModalDuringInit )
            EndModal(wxID_YES);
        else
            CallAfter( &MyModalDialog::EndModal, wxID_OK );
    }

    bool WasModal() const
    {
        return m_wasModal;
    }

    void SetEndModalDuringInit()
    {
        m_endModalDuringInit = true;
    }

private:
    bool m_wasModal = false;
    bool m_endModalDuringInit = false;
};

TEST_CASE("Modal::InitDialog", "[modal]")
{
    MyModalDialog dlg;
    dlg.ShowModal();
    CHECK_FALSE( dlg.WasModal() );
}

TEST_CASE("Modal::EndModalDuringInit", "[modal]")
{
    MyModalDialog dlg;
    dlg.SetEndModalDuringInit();

    int timerCalls = 0;

    wxTimer watchdog;
    watchdog.Bind(wxEVT_TIMER,
                    [&dlg, &timerCalls](wxTimerEvent&)
                    {
                        ++timerCalls;
                        dlg.EndModal(wxID_ABORT);
                    });

    watchdog.StartOnce(1000);
    const int result = dlg.ShowModal();
    watchdog.Stop();

    CHECK( result == wxID_YES );
    CHECK( timerCalls == 0 );       // timer's handler shouldn't be called
    CHECK_FALSE( dlg.WasModal() );
    CHECK_FALSE( dlg.IsModal() );
    CHECK_FALSE( dlg.IsShown() );
}

TEST_CASE("Modal::ShowModalTwice", "[modal]")
{
    wxDialog dlg(nullptr, wxID_ANY, "Modal Dialog");

    int timerCalls = 0;

    wxTimer watchdog;
    watchdog.Bind(wxEVT_TIMER,
                    [&dlg, &timerCalls](wxTimerEvent&)
                    {
                        ++timerCalls;
                        dlg.EndModal(timerCalls == 1 ? wxID_OK : wxID_CANCEL);
                    });

    for ( int i = 0; i < 2; ++i )
    {
        watchdog.StartOnce(10);
        const int result = dlg.ShowModal();

        switch ( timerCalls )
        {
            case 1:
                CHECK( result == wxID_OK );
                break;

            case 2:
                CHECK( result == wxID_CANCEL );
                break;

            default:
                FAIL("Unexpected number of timer calls");
        }
    }
}

#if wxUSE_WIZARDDLG && defined(__WXMSW__)

TEST_CASE("wxWizard::EmptyPageFocus", "[wizard][focus][msw]")
{
    if ( IsAutomaticTest() )
        return;

    wxWizard wizard(wxTheApp->GetTopWindow(), wxID_ANY, "Wizard");
    wxWizardPageSimple *page1 = new wxWizardPageSimple(&wizard);
    wxWizardPageSimple *page2 = new wxWizardPageSimple(&wizard);
    wxWizardPageSimple::Chain(page1, page2);

    wxBoxSizer *sizer = new wxBoxSizer(wxVERTICAL);
    wxWindow *expectedFocus = nullptr;

    SECTION("Empty page")
    {
        expectedFocus = wizard.FindWindow(wxID_FORWARD);
    }

    SECTION("Static-only page")
    {
        sizer->Add(new wxStaticText(page1, wxID_ANY, "No focusable controls"));
        expectedFocus = wizard.FindWindow(wxID_FORWARD);
    }

    SECTION("Focusable control")
    {
        expectedFocus = new wxTextCtrl(page1, wxID_ANY);
        sizer->Add(expectedFocus);
    }

    page1->SetSizer(sizer);

    wizard.Show();
    wizard.Raise();
    wxYield();

    REQUIRE( wizard.ShowPage(page1) );
    wxYield();

    CHECK(wxWindow::FindFocus() == expectedFocus);

    REQUIRE(wizard.ShowPage(page2));
    wxYield();

    CHECK( wxWindow::FindFocus() == wizard.FindWindow(wxID_FORWARD) );
}

#endif // wxUSE_WIZARDDLG && __WXMSW__
