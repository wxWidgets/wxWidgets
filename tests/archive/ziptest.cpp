///////////////////////////////////////////////////////////////////////////////
// Name:        tests/archive/ziptest.cpp
// Purpose:     Test the zip classes
// Author:      Mike Wetherell
// Copyright:   (c) 2004 Mike Wetherell
// Licence:     wxWindows licence
///////////////////////////////////////////////////////////////////////////////

#include "testprec.h"

#ifndef WX_PRECOMP
#   include "wx/wx.h"
#endif

#if wxUSE_STREAMS && wxUSE_ZIPSTREAM

#include "archivetest.h"
#include "wx/mstream.h"
#include "wx/zipstrm.h"

#include <memory>

using std::string;


///////////////////////////////////////////////////////////////////////////////
// ArchiveTestCase<wxZipClassFactory> could be used directly, but instead this
// derived class is used so that zip specific features can be tested.

class ZipTestCase : public ArchiveTestCase<wxZipClassFactory>
{
public:
    ZipTestCase(string name,
                int options,
                const wxString& archiver = wxEmptyString,
                const wxString& unarchiver = wxEmptyString)
    :
        ArchiveTestCase<wxZipClassFactory>(name, new wxZipClassFactory,
                                           options, archiver, unarchiver),
        m_count(0)
    { }

protected:
    void OnCreateArchive(wxZipOutputStream& zip) override;

    void OnArchiveExtracted(wxZipInputStream& zip, int expectedTotal) override;

    void OnCreateEntry(wxZipOutputStream& zip,
                       TestEntry& testEntry,
                       wxZipEntry *entry) override;

    void OnEntryExtracted(wxZipEntry& entry,
                          const TestEntry& testEntry,
                          wxZipInputStream *arc) override;

    void OnSetNotifier(EntryT& entry) override;

    int m_count;
    wxString m_comment;
};

void ZipTestCase::OnCreateArchive(wxZipOutputStream& zip)
{
    m_comment << wxT("Comment for test ") << m_id;
    zip.SetComment(m_comment);
}

void ZipTestCase::OnArchiveExtracted(wxZipInputStream& zip, int expectedTotal)
{
    CHECK(zip.GetComment() == m_comment);
    CHECK(zip.GetTotalEntries() == expectedTotal);
}

void ZipTestCase::OnCreateEntry(wxZipOutputStream& zip,
                                TestEntry& testEntry,
                                wxZipEntry *entry)
{
    zip.SetLevel((m_id + m_count) % 10);

    if (entry) {
        switch ((m_id + m_count) % 5) {
            case 0:
            {
                wxString comment = wxT("Comment for ") + entry->GetName();
                entry->SetComment(comment);
                // lowercase the expected result, and the notifier should do
                // the same for the zip entries when ModifyArchive() runs
                testEntry.SetComment(comment.Lower());
                break;
            }
            case 2:
                entry->SetMethod(wxZIP_METHOD_STORE);
                break;
            case 4:
                entry->SetMethod(wxZIP_METHOD_DEFLATE);
                break;
        }
        entry->SetIsText(testEntry.IsText());
    }

    m_count++;
}

void ZipTestCase::OnEntryExtracted(wxZipEntry& entry,
                                   const TestEntry& testEntry,
                                   wxZipInputStream *arc)
{
    // provide some context for the error message so that we know which
    // iteration of the loop we were on
    wxString name = wxT(" '") + entry.GetName() + wxT("'");
    string error_entry(name.mb_str());
    string error_context(" failed for entry" + error_entry);

    INFO("GetComment" + error_context);
    CHECK(entry.GetComment() == testEntry.GetComment());

    // for seekable streams, GetNextEntry() doesn't read the local header so
    // call OpenEntry() to do it
    if (arc && (m_options & PipeIn) == 0 && entry.IsDir())
        arc->OpenEntry(entry);

    INFO("IsText" + error_context);
    CHECK(entry.IsText() == testEntry.IsText());

    INFO("Extra/LocalExtra mismatch for entry" + error_entry);
    if ( entry.GetExtraLen() )
        CHECK( entry.GetLocalExtraLen() != 0 );
    else
        CHECK( entry.GetLocalExtraLen() == 0 );
}

// check the notifier mechanism by using it to fold the entry comments to
// lowercase
//
class ZipNotifier : public wxZipNotifier
{
public:
    void OnEntryUpdated(wxZipEntry& entry) override;
};

void ZipNotifier::OnEntryUpdated(wxZipEntry& entry)
{
    entry.SetComment(entry.GetComment().Lower());
}

void ZipTestCase::OnSetNotifier(EntryT& entry)
{
    static ZipNotifier notifier;
    entry.SetNotifier(notifier);
}


///////////////////////////////////////////////////////////////////////////////
// 'zip - -' produces local headers without the size field set. This is a
// case not covered by all the other tests, so this class tests it as a
// special case

class ZipPipeTestCase : public ArchiveTest
{
public:
    ZipPipeTestCase(string name, int options) :
        ArchiveTest(name),
        m_options(options),
        m_id(TestId::GetId())
    { }

    void RunTest() override;

protected:
    int m_options;
    int m_id;
};

void ZipPipeTestCase::RunTest()
{
    TestOutputStream out(m_options);

    wxString testdata = wxT("test data to pipe through zip");
    wxString cmd = wxT("echo ") + testdata + wxT(" | zip -q - -");

    {
        PFileInputStream in(cmd);
        if (in.IsOk())
            out.Write(in);
    }

    TestInputStream in(out, m_id % ((m_options & PipeIn) ? 4 : 3));
    wxZipInputStream zip(in);

    std::unique_ptr<wxZipEntry> entry(zip.GetNextEntry());
    CHECK(entry.get() != nullptr);

    if ((m_options & PipeIn) == 0)
        CHECK(entry->GetSize() != wxInvalidOffset);

    char buf[64];
    size_t len = zip.Read(buf, sizeof(buf) - 1).LastRead();

    while (len > 0 && buf[len - 1] <= 32)
        --len;
    buf[len] = 0;

    CHECK(zip.Eof());
    CHECK(wxString(buf, *wxConvCurrent) == testdata);
}


///////////////////////////////////////////////////////////////////////////////
// Zip suite

class ziptest : public ArchiveTestSuite
{
public:
    ziptest();

protected:
    ArchiveTest *makeTest(string descr, int options,
                          bool genericInterface, const wxString& archiver,
                          const wxString& unarchiver) override;
};

ziptest::ziptest()
  : ArchiveTestSuite("zip")
{
    AddArchiver(wxT("zip -qr \"%s\" *"));
    AddUnArchiver(wxT("unzip -q \"%s\""));
}

ArchiveTest *ziptest::makeTest(
    string descr,
    int   options,
    bool  genericInterface,
    const wxString& archiver,
    const wxString& unarchiver)
{
    // unzip doesn't support piping in the zip
    if ((options & PipeIn) && !unarchiver.empty())
        return nullptr;

    if (genericInterface)
    {
        return new ArchiveTestCase<wxArchiveClassFactory>(
                            descr, new wxZipClassFactory,
                            options, archiver, unarchiver);
    }

    return new ZipTestCase(descr, options, archiver, unarchiver);
}

TEST_CASE("Zip::Archive", "[zip][archive]")
{
    ziptest().RunAll();
}

// This tests the special case of 'zip - -' which produces local headers
// without the size field set and is not covered by the tests above.
//
// Note that this test used to be never run at all (it was defined but never
// added to the test suite) and it currently fails: reading the entry data back
// returns nothing, even though the archive created by zip itself is valid. It
// is hence disabled by default until this is fixed, run it explicitly using
//
//      test Zip::Pipe
//
TEST_CASE("Zip::Pipe", "[zip][archive][.]")
{
    if ( !IsInPath("zip") )
    {
        WARN("Skipping the test as \"zip\" is not available.");
        return;
    }

    for (int options = 0; options <= PipeIn; options += PipeIn)
    {
        ZipPipeTestCase test("ZipPipeTestCase", options);

        INFO("Running " << test.GetName());

        test.RunTest();
    }
}

TEST_CASE("Zip::BadZip64ExtraField", "[zip][error]")
{
    // wxZipEntry::LoadExtraInfo() used to handle a ZIP64 extra field (Header
    // ID = 1) that was too short to provide the 64-bit values the surrounding
    // header had asked for by calling wxZipHeader::Read64() anyway. Read64()
    // does not bounds-check against m_size, so it returned uninitialised
    // bytes from the wxZipHeader stack object's 64-byte m_data array, which
    // then ended up in m_Size, m_CompressedSize or m_Offset and was exposed
    // to callers through GetSize() / GetCompressedSize() / GetOffset().
    //
    // The central directory entry below sets compressed size and uncompressed
    // size to the ZIP64 sentinel 0xffffffff but pairs them with a zero-length
    // ZIP64 extra field. After the fix the size fields are left at the
    // sentinel value rather than overwritten with whatever Read64() happened
    // to scrape off the stack.
    static const unsigned char data[] = {
        // Local file header for entry "a"
        'P','K',0x03,0x04, 0x14,0x00, 0x00,0x00, 0x00,0x00,
        0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00,
        0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00,
        0x01,0x00, 0x00,0x00, 'a',
        // Central directory entry
        'P','K',0x01,0x02, 0x14,0x00, 0x14,0x00, 0x00,0x00, 0x00,0x00,
        0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00,
        0xff,0xff,0xff,0xff, 0xff,0xff,0xff,0xff,
        0x01,0x00, 0x04,0x00, 0x00,0x00, 0x00,0x00, 0x00,0x00,
        0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00,
        'a',
        // Extra field: ID=1 (ZIP64), fieldLen=0
        0x01,0x00, 0x00,0x00,
        // End of central directory record
        'P','K',0x05,0x06, 0x00,0x00, 0x00,0x00, 0x01,0x00, 0x01,0x00,
        0x33,0x00,0x00,0x00, 0x1f,0x00,0x00,0x00,
        0x00,0x00,
    };

    wxMemoryInputStream mis(data, sizeof(data));
    wxZipInputStream zip(mis);
    std::unique_ptr<wxZipEntry> entry(zip.GetNextEntry());
    REQUIRE( entry );
    // Without the validation in LoadExtraInfo() the eight bytes returned by
    // Read64() are uninitialised: assert the ZIP64 sentinel is left alone so
    // that the malformed extra field cannot poison the entry's size fields.
    CHECK( entry->GetSize() == wxFileOffset(0xffffffff) );
    CHECK( entry->GetCompressedSize() == wxFileOffset(0xffffffff) );
}

TEST_CASE("Zip::Symlink", "[zip]")
{
    // The Unix file type stored in the external attributes of an entry used
    // to be replaced with "regular file" when reading it back, as SetName()
    // called from ReadCentral() reset it, so symlinks were not recognizable.
    const wxUint32 symlinkAttrs = 0xA1FF0000; // S_IFLNK | 0777

    wxMemoryOutputStream mos;
    {
        wxZipOutputStream zip(mos);

        wxZipEntry* entry = new wxZipEntry("link");
        entry->SetSystemMadeBy(wxZIP_SYSTEM_UNIX);
        entry->SetExternalAttributes(symlinkAttrs);
        REQUIRE( zip.PutNextEntry(entry) );
        zip.Write("target", 6);

        // Check that the type of regular files and directories is still set.
        entry = new wxZipEntry("file");
        entry->SetSystemMadeBy(wxZIP_SYSTEM_UNIX);
        REQUIRE( zip.PutNextEntry(entry) );

        entry = new wxZipEntry("dir/");
        entry->SetSystemMadeBy(wxZIP_SYSTEM_UNIX);
        REQUIRE( zip.PutNextEntry(entry) );

        REQUIRE( zip.Close() );
    }

    wxMemoryInputStream mis(mos);
    wxZipInputStream zip(mis);

    std::unique_ptr<wxZipEntry> entry(zip.GetNextEntry());
    REQUIRE( entry );
    CHECK( entry->GetName() == "link" );
    CHECK( entry->GetExternalAttributes() == symlinkAttrs );
    CHECK( !entry->IsDir() );
    CHECK( entry->GetMode() == 0777 );

    entry.reset(zip.GetNextEntry());
    REQUIRE( entry );
    CHECK( !entry->IsDir() );
    CHECK( (entry->GetExternalAttributes() & 0xF0000000) == 0x80000000 );

    entry.reset(zip.GetNextEntry());
    REQUIRE( entry );
    CHECK( entry->IsDir() );
    CHECK( (entry->GetExternalAttributes() & 0xF0000000) == 0x40000000 );
}

#endif // wxUSE_STREAMS && wxUSE_ZIPSTREAM
