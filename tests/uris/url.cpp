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
#include "wx/socket.h"
#include "wx/thread.h"
#include "wx/utils.h"

#include "wx/protocol/http.h"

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

// Minimal local HTTP server replying with the given headers and body to any
// request it receives.
class FakeHTTPServer : public wxThread
{
public:
    FakeHTTPServer(const wxString& headers, const wxString& body)
        : wxThread(wxTHREAD_JOINABLE),
          m_reply(headers + "\r\n" + body)
    {
        wxIPV4address addr;
        addr.Hostname("127.0.0.1");
        addr.Service(0);

        m_server.reset(new wxSocketServer(addr, wxSOCKET_BLOCK));

        // Don't use the default timeout of 10 minutes: if the client doesn't
        // connect or stops talking to us, the test should fail quickly instead
        // of hanging.
        m_server->SetTimeout(TIMEOUT);
    }

    bool IsOk() const { return m_server->IsOk(); }

    unsigned short GetPort() const
    {
        wxIPV4address addr;
        m_server->GetLocal(addr);
        return addr.Service();
    }

    virtual void* Entry() override
    {
        std::unique_ptr<wxSocketBase> conn(m_server->Accept(true));
        if ( !conn )
            return nullptr;

        conn->SetTimeout(TIMEOUT);

        // Read the request, which ends with an empty line.
        wxString request;
        while ( !request.EndsWith("\r\n\r\n") )
        {
            char ch;
            conn->Read(&ch, 1);
            if ( conn->Error() || conn->LastCount() != 1 )
                return nullptr;

            request += ch;
        }

        const wxScopedCharBuffer buf = m_reply.utf8_str();
        conn->Write(buf.data(), buf.length());

        return nullptr;
    }

private:
    // Timeout for all socket operations, in seconds.
    static constexpr long TIMEOUT = 10;

    std::unique_ptr<wxSocketServer> m_server;

    const wxString m_reply;
};

} // anonymous namespace

TEST_CASE("wxHTTP::ContentLength", "[url][http]")
{
    wxSocketInitializer socketInit;

    static const char* const body = "hello";

    // Value of the Content-Length header, empty if it shouldn't be sent at all.
    wxString contentLength;

    // The size the stream is expected to report: 0 means "unknown" and this is
    // what must be used for all the invalid values below, as returning the
    // special value used internally for the unknown size from GetSize() would
    // be understood as a really huge size by the code allocating the buffers
    // for reading the data.
    size_t expectedSize = 0;

    SECTION("Valid")
    {
        contentLength = "5";
        expectedSize = 5;
    }

    SECTION("Negative")
    {
        contentLength = "-1";
    }

    SECTION("Out of range")
    {
        contentLength = "99999999999999999999";
    }

    SECTION("Not a number")
    {
        contentLength = "none";
    }

    SECTION("Absent")
    {
        // Nothing to do, don't send the header at all.
    }

    wxString headers = "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\n";
    if ( !contentLength.empty() )
        headers << "Content-Length: " << contentLength << "\r\n";

    FakeHTTPServer server(headers, body);
    REQUIRE( server.IsOk() );
    REQUIRE( server.Run() == wxTHREAD_NO_ERROR );

    {
        wxHTTP http;
        REQUIRE( http.Connect("127.0.0.1", server.GetPort()) );

        std::unique_ptr<wxInputStream> in(http.GetInputStream("/"));
        REQUIRE( in );

        CHECK( in->GetSize() == expectedSize );
    }

    CHECK( server.Wait() == nullptr );
}

#endif // wxUSE_PROTOCOL_HTTP && wxUSE_THREADS

#endif // wxUSE_URL
