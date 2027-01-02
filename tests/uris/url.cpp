///////////////////////////////////////////////////////////////////////////////
// Name:        tests/uris/url.cpp
// Purpose:     wxURL unit test
// Author:      Francesco Montorsi
// Created:     2009-5-31
// Copyright:   (c) 2009 Francesco Montorsi
///////////////////////////////////////////////////////////////////////////////

// ----------------------------------------------------------------------------
// headers
// ----------------------------------------------------------------------------

#include "testprec.h"


#if wxUSE_URL

#ifndef WX_PRECOMP
    #include "wx/wx.h"
#endif // WX_PRECOMP

#include "wx/url.h"
#include "wx/mstream.h"
#include "wx/protocol/http.h"
#include "wx/thread.h"
#include "wx/utils.h"

#include <memory>

// ----------------------------------------------------------------------------
// test class
// ----------------------------------------------------------------------------

TEST_CASE("wxURL::GetInputStream", "[url]")
{
    if (!IsNetworkAvailable())      // implemented in test.cpp
    {
        WARN("No network connectivity; skipping the wxURL::GetInputStream test unit.");
        return;
    }

    wxSocketInitializer socketInit;

    // We need a site never redirecting to HTTPs and this one seems better than
    // the other alternatives such as Microsoft's www.msftconnecttest.com or
    // Apple's captive.apple.com. IANAs example.com might be another good
    // choice but it's not clear if it's never going to redirect to HTTPs.
    wxURL url("http://detectportal.firefox.com/");
    CHECK(url.GetError() == wxURL_NOERR);

    std::unique_ptr<wxInputStream> in_stream(url.GetInputStream());
    if ( !in_stream && IsAutomaticTest() )
    {
        // Sometimes the connection fails during CI runs, don't consider this
        // as a fatal error because it happens from time to time and there is
        // nothing we can do about it.
        WARN("Connection to HTTP URL failed, skipping the test.");
        return;
    }

    REQUIRE(in_stream);
    CHECK(in_stream->IsOk());

    wxMemoryOutputStream ostream;
    CHECK(in_stream->Read(ostream).GetLastError() == wxSTREAM_EOF);

    CHECK(ostream.GetSize() == strlen("success\n"));
}

TEST_CASE("wxURL::CopyAndAssignment", "[url]")
{
    wxURL url1("http://www.example.org/");
    wxURL url2;
    wxURI *puri = &url2;        // downcast

    { // Copy constructor
        wxURL url3(url1);
        CHECK(url1 == url3);
    }
    { // Constructor for string
        wxURL url3(url1.GetURL());
        CHECK(url1 == url3);
    }
    { // 'Copy' constructor for uri
        wxURL url3(*puri);
        CHECK(url2 == url3);
    }

    // assignment for uri
    *puri = url1;
    CHECK(url1 == url2);

    // assignment to self through base pointer
    *puri = url2;

    // Assignment of string
    url1 = wxS("http://www.example2.org/index.html");
    *puri = wxS("http://www.example2.org/index.html");
    CHECK(url1 == url2);

    // Assignment
    url1 = wxS("");
    url2 = url1;
    CHECK(url1 == url2);

    // assignment to self
    wxCLANG_WARNING_SUPPRESS(self-assign-overloaded)
    url2 = url2;
    wxCLANG_WARNING_RESTORE(self-assign-overloaded)

    // check for destructor (with base pointer!)
    puri = new wxURL();
    delete puri;
}

#if wxUSE_PROTOCOL_HTTP && wxUSE_THREADS

namespace
{

// Minimal local HTTP server remembering the single request it receives.
class FakeHTTPServer : public wxThread
{
public:
    FakeHTTPServer()
        : wxThread(wxTHREAD_JOINABLE)
    {
        wxIPV4address addr;
        addr.Hostname("127.0.0.1");
        addr.Service(0);

        m_server.reset(new wxSocketServer(addr, wxSOCKET_BLOCK));

        // Don't use the default timeout of 10 minutes to avoid hanging if
        // something goes wrong.
        m_server->SetTimeout(TIMEOUT);
    }

    bool IsOk() const { return m_server->IsOk(); }

    unsigned short GetPort() const
    {
        wxIPV4address addr;
        m_server->GetLocal(addr);
        return addr.Service();
    }

    // Return everything received by the server, must be only called after the
    // thread terminated.
    const wxString& GetRequest() const { return m_request; }

    virtual void* Entry() override
    {
        std::unique_ptr<wxSocketBase> sock(m_server->Accept(true));
        if ( !sock )
            return nullptr;

        sock->SetTimeout(TIMEOUT);

        while ( !m_request.EndsWith("\r\n\r\n") )
        {
            char ch;
            sock->Read(&ch, 1);
            if ( sock->Error() || sock->LastCount() != 1 )
                return nullptr;

            m_request += ch;
        }

        const char* const reply = "HTTP/1.0 200 OK\r\n\r\n";
        sock->Write(reply, strlen(reply));

        return nullptr;
    }

private:
    // Timeout for all socket operations, in seconds.
    static constexpr long TIMEOUT = 10;

    std::unique_ptr<wxSocketServer> m_server;

    wxString m_request;
};

} // anonymous namespace

TEST_CASE("wxHTTP::HeaderInjection", "[net]")
{
    wxSocketInitializer socketInit;

    FakeHTTPServer server;
    REQUIRE( server.IsOk() );
    REQUIRE( server.Run() == wxTHREAD_NO_ERROR );

    bool valid = false;

    {
        wxHTTP http;
        REQUIRE( http.Connect("127.0.0.1", server.GetPort()) );

        wxString path = "/foo";

        SECTION("Valid")
        {
            http.SetHeader("X-Test", "value");
            valid = true;
        }

        SECTION("Path")
        {
            path += " HTTP/1.0\r\nX-Injected: 1\r\nX-Rest:";
        }

        SECTION("Path with LF only")
        {
            path += " HTTP/1.0\nX-Injected: 1\nX-Rest:";
        }

        SECTION("Method")
        {
            http.SetMethod("GET / HTTP/1.0\r\nX-Injected: 1\r\nX-Rest:");
        }

        SECTION("Header name")
        {
            http.SetHeader("X-Injected: 1\r\nX-Test", "value");
        }

        SECTION("Header value")
        {
            http.SetHeader("X-Test", "value\r\nX-Injected: 1");
        }

        SECTION("Content type")
        {
            http.SetPostText("text/plain\r\nX-Injected: 1", "data");
        }

        std::unique_ptr<wxInputStream> in(http.GetInputStream(path));
        if ( valid )
        {
            CHECK( in );
        }
        else
        {
            CHECK( !in );
            CHECK( http.GetError() == wxPROTO_INVVAL );
        }
    }

    CHECK( server.Wait() == nullptr );

    const wxString& request = server.GetRequest();
    INFO( "Request received: " << request );
    if ( valid )
    {
        CHECK( request.StartsWith("GET /foo HTTP/1.0\r\n") );
        CHECK( request.Contains("\r\nX-Test: value\r\n") );
    }
    else
    {
        CHECK( request.empty() );
    }
}

#endif // wxUSE_PROTOCOL_HTTP && wxUSE_THREADS

#endif // wxUSE_URL
