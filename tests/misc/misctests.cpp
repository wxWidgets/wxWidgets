///////////////////////////////////////////////////////////////////////////////
// Name:        tests/misc/misctests.cpp
// Purpose:     test miscellaneous stuff
// Author:      Peter Most, Vadim Zeitlin
// Created:     2008-07-10
// Copyright:   (c) 2008 Peter Most
//              (c) 2009 Vadim Zeitlin
//              (c) 2026 wxWidgets development team
///////////////////////////////////////////////////////////////////////////////

// ----------------------------------------------------------------------------
// headers
// ----------------------------------------------------------------------------

#include "testprec.h"


#include "wx/defs.h"

#include "wx/iconloc.h"
#include "wx/math.h"
#include "wx/mimetype.h"
#include "wx/secretstore.h"
#include "wx/versioninfo.h"
#include "wx/utils.h"

#include "wx/private/extensionhook.h"
#include "wx/private/wordwrap.h"

// just some classes using wxRTTI for wxStaticCast() test
#include "wx/tarstrm.h"
#include "wx/zipstrm.h"

#include <memory>

#ifdef __WINDOWS__
    // Needed for wxMulDivInt32().
    #include "wx/msw/wrapwin.h"
#endif

// ----------------------------------------------------------------------------
// tests
// ----------------------------------------------------------------------------

namespace
{

bool AssertIfOdd(int n)
{
    wxCHECK_MSG( !(n % 2), false, "parameter must be even" );

    return true;
}

} // anonymous namespace

TEST_CASE("wxAssertHandler", "[assert]")
{
    AssertIfOdd(0);
    WX_ASSERT_FAILS_WITH_ASSERT(AssertIfOdd(1));

    // doesn't fail any more
    wxAssertHandler_t oldHandler = wxSetAssertHandler(nullptr);
    AssertIfOdd(17);
    wxSetAssertHandler(oldHandler);
}

TEST_CASE("wxCALL_FOR_EACH", "[misc]")
{
    #define MY_MACRO(pos, str) s += str;

    wxString s;
    wxCALL_FOR_EACH(MY_MACRO, "foo", "bar", "baz");

    CHECK( s == "foobarbaz" );

    #undef MY_MACRO
}

TEST_CASE("wxDELETE", "[misc]")
{
    // Allocate some arbitrary memory to get a valid pointer:
    long *pointer = new long;
    CHECK( pointer != nullptr );

    // Check that wxDELETE sets the pointer to nullptr:
    wxDELETE( pointer );
    CHECK( pointer == nullptr );

    // Allocate some arbitrary array to get a valid pointer:
    long *array = new long[ 3 ];
    CHECK( array != nullptr );

    // Check that wxDELETEA sets the pointer to nullptr:
    wxDELETEA( array );
    CHECK( array == nullptr );

    // this results in compilation error, as it should
#if 0
    struct SomeUnknownStruct *p = nullptr;
    wxDELETE(p);
#endif
}

namespace
{

#ifdef __WXDEBUG__

// helper function used just to avoid warnings about value computed not being
// used in WX_ASSERT_FAILS_WITH_ASSERT() in StaticCast() below
bool IsNull(void *p)
{
    return p == nullptr;
}

#endif // __WXDEBUG__

} // anonymous namespace

TEST_CASE("wxStaticCast", "[rtti]")
{
#if wxUSE_TARSTREAM
    wxTarEntry tarEntry;
    CHECK( wxStaticCast(&tarEntry, wxArchiveEntry) );

    wxArchiveEntry *entry = &tarEntry;
    CHECK( wxStaticCast(entry, wxTarEntry) );

#if wxUSE_ZIPSTREAM
    wxZipEntry zipEntry;
    entry = &zipEntry;
    CHECK( wxStaticCast(entry, wxZipEntry) );
    WX_ASSERT_FAILS_WITH_ASSERT( IsNull(wxStaticCast(&zipEntry, wxTarEntry)) );
#endif // wxUSE_ZIPSTREAM

    WX_ASSERT_FAILS_WITH_ASSERT( IsNull(wxStaticCast(entry, wxTarEntry)) );
#endif // wxUSE_TARSTREAM
}

TEST_CASE("RTTI::ClassInfo", "[rtti]")
{
    wxObject obj;
    CHECK( obj.GetClassInfo()->IsKindOf(wxCLASSINFO(wxObject)) );
    CHECK( !obj.GetClassInfo()->IsKindOf(wxCLASSINFO(wxArchiveEntry)) );

#if wxUSE_ZIPSTREAM
    wxZipEntry zipEntry;
    CHECK( zipEntry.GetClassInfo()->IsKindOf(wxCLASSINFO(wxArchiveEntry)) );
#endif // wxUSE_ZIPSTREAM
}

// ----------------------------------------------------------------------------
// extension hooks test
// ----------------------------------------------------------------------------

// Use ids not used by the library itself.
constexpr wxExtensionHookId TestHookId = static_cast<wxExtensionHookId>(-1);
constexpr wxExtensionHookId TestHookId2 = static_cast<wxExtensionHookId>(-2);

template <>
struct wxExtensionHookTraits<TestHookId>
{
    struct Data
    {
        // Name of the handler which handled the hook.
        wxString handledBy;

        // If true, HookDerived handler doesn't handle the hook.
        bool derivedDeclines = false;
    };
};

template <>
struct wxExtensionHookTraits<TestHookId2> : wxExtensionHookTraits<TestHookId>
{
};

namespace
{

using TestHookData = wxExtensionHookTraits<TestHookId>::Data;

class HookBase : public wxObject
{
    wxDECLARE_CLASS(HookBase);
};

class HookDerived : public HookBase
{
    wxDECLARE_CLASS(HookDerived);
};

// This class doesn't have its own class info, as would be typically the case
// for the classes defined in the application code.
class HookNoClassInfo : public HookDerived
{
};

// And this one overrides the hook function itself.
class HookOverride : public HookNoClassInfo
{
public:
    virtual bool WXExtensionHook(int id, void* data) override
    {
        m_called = true;

        return HookNoClassInfo::WXExtensionHook(id, data);
    }

    bool m_called = false;
};

bool HandleBase(HookBase*, TestHookData& data)
{
    data.handledBy = "base";
    return true;
}

bool HandleDerived(HookDerived*, TestHookData& data)
{
    if ( data.derivedDeclines )
        return false;

    data.handledBy = "derived";
    return true;
}

bool HandleBase2(HookBase*, TestHookData& data)
{
    data.handledBy = "base2";
    return true;
}

} // anonymous namespace

wxIMPLEMENT_CLASS(HookBase, wxObject);
wxIMPLEMENT_CLASS(HookDerived, HookBase);

wxREGISTER_EXTENSION_HOOK(TestHookId, HookBase, HandleBase);
wxREGISTER_EXTENSION_HOOK(TestHookId, HookDerived, HandleDerived);

TEST_CASE("wxObject::WXExtensionHook", "[rtti][extensionhook]")
{
    TestHookData data;

    SECTION("No handler")
    {
        wxObject obj;
        CHECK( !wxCallExtensionHook<TestHookId>(&obj, data) );
        CHECK( data.handledBy.empty() );
    }

    SECTION("Base")
    {
        HookBase obj;
        CHECK( wxCallExtensionHook<TestHookId>(&obj, data) );
        CHECK( data.handledBy == "base" );
    }

    SECTION("Derived")
    {
        HookDerived obj;
        CHECK( wxCallExtensionHook<TestHookId>(&obj, data) );
        CHECK( data.handledBy == "derived" );

        // Base class handler is used if the derived one doesn't handle it.
        data.handledBy.clear();
        data.derivedDeclines = true;
        CHECK( wxCallExtensionHook<TestHookId>(&obj, data) );
        CHECK( data.handledBy == "base" );
    }

    SECTION("No class info")
    {
        HookNoClassInfo obj;
        CHECK( wxCallExtensionHook<TestHookId>(&obj, data) );
        CHECK( data.handledBy == "derived" );
    }

    SECTION("Override")
    {
        HookOverride obj;
        CHECK( wxCallExtensionHook<TestHookId>(&obj, data) );
        CHECK( obj.m_called );
        CHECK( data.handledBy == "derived" );
    }

    SECTION("Registration")
    {
        HookDerived obj;
        CHECK( !wxCallExtensionHook<TestHookId2>(&obj, data) );

        {
            wxExtensionHookRegistrar registrar
            (
                wxCLASSINFO(HookBase),
                TestHookId2,
                &wxExtensionHookTrampoline<TestHookId2, HookBase, HandleBase2>
            );

            CHECK( wxCallExtensionHook<TestHookId2>(&obj, data) );
            CHECK( data.handledBy == "base2" );
        }

        // The handler must have been unregistered now.
        data.handledBy.clear();
        CHECK( !wxCallExtensionHook<TestHookId2>(&obj, data) );
        CHECK( data.handledBy.empty() );
    }
}

TEST_CASE("wxObjectDataPtr", "[ptr]")
{
    struct Foo : wxObjectRefData
    {
        explicit Foo(int value) : m_value{value} {}
        int m_value;
    };

    wxObjectDataPtr<Foo> p1, p2;
    CHECK( p1 == p2 );

    p1 = new Foo(1);
    CHECK( p1 != p2 );

    p2 = new Foo(2);
    CHECK( p1 != p2 );
}

TEST_CASE("wxCTZ", "[math]")
{
    CHECK( wxCTZ(1) == 0 );
    CHECK( wxCTZ(4) == 2 );
    CHECK( wxCTZ(17) == 0 );
    CHECK( wxCTZ(0x80000000) == 31 );

    WX_ASSERT_FAILS_WITH_ASSERT( wxCTZ(0) );
}

TEST_CASE("wxRound", "[math]")
{
    CHECK( wxRound(2.3) == 2 );
    CHECK( wxRound(3.7) == 4 );
    CHECK( wxRound(-0.5f) == -1 );

    WX_ASSERT_FAILS_WITH_ASSERT( wxRound(2.0*INT_MAX) );
    WX_ASSERT_FAILS_WITH_ASSERT( wxRound(1.1*INT_MIN) );

    // For compatibility reasons, we allow using wxRound() with integer types
    // as well, even if this doesn't really make sense/
#if WXWIN_COMPATIBILITY_3_0
    wxWARNING_SUPPRESS_DEPRECATED()

    CHECK( wxRound(-9) == -9 );
    CHECK( wxRound((size_t)17) == 17 );
    CHECK( wxRound((short)289) == 289 );

    wxWARNING_RESTORE_DEPRECATED()
#endif // WXWIN_COMPATIBILITY_3_0
}

TEST_CASE("wxMulDivInt32", "[math]")
{
    // Check that it rounds correctly.
    CHECK( wxMulDivInt32(15, 3, 2) == 23 );

    // Check that it doesn't overflow.
    CHECK( wxMulDivInt32((INT_MAX - 1)/2, 200, 100) == INT_MAX - 1 );
}

#if wxUSE_MIMETYPE
TEST_CASE("wxFileTypeInfo", "[mime]")
{
    SECTION("no extensions")
    {
        wxFileTypeInfo fti("binary/*", "", wxString{}, L"plain binary");
        REQUIRE( fti.GetExtensionsCount() == 0 );
    }

    SECTION("extension without null at the end")
    {
        wxFileTypeInfo fti("image/png", "", wxEmptyString, "PNG image", "png");
        REQUIRE( fti.GetExtensionsCount() == 1 );
        CHECK( fti.GetExtensions()[0] == "png" );
    }

    SECTION("two extensions with null at the end")
    {
        wxFileTypeInfo fti("image/jpeg", "", "", "JPEG image",
                           "jpg", L"jpeg", nullptr);
        REQUIRE( fti.GetExtensionsCount() == 2 );
        CHECK( fti.GetExtensions()[0] == "jpg" );
        CHECK( fti.GetExtensions()[1] == "jpeg" );
    }
}

TEST_CASE("wxFileType::ExpandCommand", "[mime]")
{
    const wxFileType::MessageParameters params("file.txt", "text/plain");

    CHECK( wxFileType::ExpandCommand("view %s", params) == "view file.txt" );

    // A command ending with a bare '%' used to read past the end of the
    // string; check that the trailing '%' is just copied verbatim instead.
    CHECK( wxFileType::ExpandCommand("show %s %", params) == "show file.txt %" );
}

#ifdef __WINDOWS__
TEST_CASE("wxFileType::ExecutableIcon", "[mime][msw]")
{
    std::unique_ptr<wxFileType> fileType(
        wxTheMimeTypesManager->GetFileTypeFromExtension("exe"));
    REQUIRE( fileType );

    wxIconLocation iconLoc;
    REQUIRE( fileType->GetIcon(&iconLoc) );

    CHECK( iconLoc.IsOk() );
    CHECK( iconLoc.GetFileName() != "%1" );
    CHECK( iconLoc.GetFileName() != "%L" );
}
#endif // __WINDOWS__
#endif // wxUSE_MIMETYPE

TEST_CASE("wxVersionInfo", "[version]")
{
    wxVersionInfo ver120("test", 1, 2);
    CHECK( ver120.AtLeast(1, 2) );
    CHECK( ver120.AtLeast(1, 0) );
    CHECK( ver120.AtLeast(0, 9) );

    CHECK_FALSE( ver120.AtLeast(1, 2, 1) );
    CHECK_FALSE( ver120.AtLeast(1, 3) );
    CHECK_FALSE( ver120.AtLeast(2, 0) );
}

TEST_CASE("wxGetLibraryVersionInfo", "[libraryversion]")
{
    // We especially want to ensure that wxGetLibraryVersionInfo()
    // is available in wxBase, and successfully links, too.
    wxVersionInfo libver = wxGetLibraryVersionInfo();
    CHECK( libver.GetNumericVersionString().starts_with("3.") );
}

TEST_CASE("wxWordWrap", "[wordwrap]")
{
    // Use artificially small max width to make the tests shorter and simpler.
    constexpr int N = 8;

    CHECK( wxWordWrap("", N).empty() );

    CHECK_THAT( wxWordWrap("foo", N),
                Catch::Equals<wxString>({"foo"}) );
    CHECK_THAT( wxWordWrap("foo bar", N),
                Catch::Equals<wxString>({"foo bar"}) );
    CHECK_THAT( wxWordWrap("foo quux", N),
                Catch::Equals<wxString>({"foo quux"}) );
    CHECK_THAT( wxWordWrap("foo bar baz", N),
                Catch::Equals<wxString>({"foo bar", "baz"}) );
    CHECK_THAT( wxWordWrap("foo barbaz", N),
                Catch::Equals<wxString>({"foo", "barbaz"}) );
    CHECK_THAT( wxWordWrap("foobarbaz", N),
                Catch::Equals<wxString>({"foobarba", "z"}) );

    CHECK_THAT( wxWordWrap("some more realistic text is wrapped correctly", 15),
                Catch::Equals<wxString>({
                    "some more",
                    "realistic text",
                    "is wrapped",
                    "correctly"
                }) );
}

#if wxUSE_SECRETSTORE

TEST_CASE("wxSecretValue::Compare", "[secretstore]")
{
    const wxSecretValue empty;
    CHECK( empty == wxSecretValue() );
    CHECK( empty != wxSecretValue("") );

    const wxSecretValue secret("hunter2");
    CHECK( secret == wxSecretValue("hunter2") );
    CHECK( secret != empty );

    // Check that differences are found wherever they are, including in the
    // very last byte only.
    CHECK( secret != wxSecretValue("Hunter2") );
    CHECK( secret != wxSecretValue("hunter3") );
    CHECK( secret != wxSecretValue("hunter") );
    CHECK( secret != wxSecretValue("hunter22") );

    // Binary secrets may contain NUL bytes and are compared in full too.
    const unsigned char data[] = { 0, 1, 0, 2 };
    const unsigned char same[] = { 0, 1, 0, 2 };
    const unsigned char diff[] = { 0, 1, 0, 3 };

    CHECK( wxSecretValue(sizeof(data), data) ==
                wxSecretValue(sizeof(same), same) );
    CHECK( wxSecretValue(sizeof(data), data) !=
                wxSecretValue(sizeof(diff), diff) );
}

#endif // wxUSE_SECRETSTORE
