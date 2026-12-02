/////////////////////////////////////////////////////////////////////////////
// Name:        src/common/artstd.cpp
// Purpose:     stock wxArtProvider instance with default wxWin art
// Author:      Vaclav Slavik
// Created:     18/03/2002
// Copyright:   (c) Vaclav Slavik
// Licence:     wxWindows licence
/////////////////////////////////////////////////////////////////////////////

// ---------------------------------------------------------------------------
// headers
// ---------------------------------------------------------------------------

// For compilers that support precompilation, includes "wx.h".
#include "wx/wxprec.h"


#if wxUSE_ARTPROVIDER_STD

#ifndef WX_PRECOMP
    #include "wx/image.h"
#endif

#include "wx/artprov.h"

#ifdef wxHAS_SVG

#ifndef WX_PRECOMP
    #include "wx/window.h"
#endif

// ============================================================================
// wxDefaultSVGArtProvider: the default art as SVGs
// ============================================================================

// The SVGs in the headers in art/svg are vector redraws of the XPMs in art
// used by wxDefaultArtProvider below when SVG is not available: they keep the
// look of the XPMs, but scale cleanly to any size. Their canvas is square,
// 16x16 (or 32x32 or 48x48 like the corresponding XPMs), and an XPM smaller
// than its canvas is drawn on it unscaled, at the position where wxArtProvider
// puts it when padding it to that size.

namespace
{

class wxDefaultSVGArtProvider : public wxArtProvider
{
public:
    wxDefaultSVGArtProvider() = default;

protected:
    virtual wxBitmap CreateBitmap(const wxArtID& id,
                                  const wxArtClient& client,
                                  const wxSize& size) override;

    virtual wxBitmapBundle CreateBitmapBundle(const wxArtID& id,
                                              const wxArtClient& client,
                                              const wxSize& size) override;

private:
    wxDECLARE_NO_COPY_CLASS(wxDefaultSVGArtProvider);
};

} // anonymous namespace

// ----------------------------------------------------------------------------
// wxArtProvider::InitStdProvider
// ----------------------------------------------------------------------------

/*static*/ void wxArtProvider::InitStdProvider()
{
    wxArtProvider::PushBack(new wxDefaultSVGArtProvider);
}

// ----------------------------------------------------------------------------
// SVGs with the art
// ----------------------------------------------------------------------------

#ifndef __WXUNIVERSAL__
    #if defined(__WXGTK__)
        #include "../../art/svg/gtk/info.h"
        #include "../../art/svg/gtk/error.h"
        #include "../../art/svg/gtk/warning.h"
        #include "../../art/svg/gtk/question.h"
    #endif
#endif // !__WXUNIVERSAL__

#if wxUSE_HTML
    #include "../../art/svg/htmsidep.h"
    #include "../../art/svg/htmoptns.h"
    #include "../../art/svg/htmbook.h"
    #include "../../art/svg/htmfoldr.h"
    #include "../../art/svg/htmpage.h"
#endif // wxUSE_HTML

#include "../../art/svg/missimg.h"
#include "../../art/svg/addbookm.h"
#include "../../art/svg/delbookm.h"
#include "../../art/svg/back.h"
#include "../../art/svg/forward.h"
#include "../../art/svg/up.h"
#include "../../art/svg/down.h"
#include "../../art/svg/toparent.h"
#include "../../art/svg/fileopen.h"
#include "../../art/svg/print.h"
#include "../../art/svg/helpicon.h"
#include "../../art/svg/tipicon.h"
#include "../../art/svg/home.h"
#include "../../art/svg/first.h"
#include "../../art/svg/last.h"
#include "../../art/svg/repview.h"
#include "../../art/svg/listview.h"
#include "../../art/svg/new_dir.h"
#include "../../art/svg/harddisk.h"
#include "../../art/svg/cdrom.h"
#include "../../art/svg/floppy.h"
#include "../../art/svg/removable.h"
#include "../../art/svg/folder.h"
#include "../../art/svg/folder_open.h"
#include "../../art/svg/dir_up.h"
#include "../../art/svg/exefile.h"
#include "../../art/svg/deffile.h"
#include "../../art/svg/tick.h"
#include "../../art/svg/cross.h"

#include "../../art/svg/filesave.h"
#include "../../art/svg/filesaveas.h"
#include "../../art/svg/copy.h"
#include "../../art/svg/cut.h"
#include "../../art/svg/paste.h"
#include "../../art/svg/delete.h"
#include "../../art/svg/new.h"
#include "../../art/svg/undo.h"
#include "../../art/svg/redo.h"
#include "../../art/svg/plus.h"
#include "../../art/svg/minus.h"
#include "../../art/svg/close.h"
#include "../../art/svg/quit.h"
#include "../../art/svg/find.h"
#include "../../art/svg/findrepl.h"
#include "../../art/svg/fullscreen.h"
#include "../../art/svg/edit.h"

#include "../../art/wxlogo_svg.cpp"

// ----------------------------------------------------------------------------
// CreateBitmap and CreateBitmapBundle routines
// ----------------------------------------------------------------------------

wxBitmap
wxDefaultSVGArtProvider::CreateBitmap(const wxArtID& id,
                                      const wxArtClient& client,
                                      const wxSize& size)
{
    // wxArtProvider::GetBitmap() and GetIcon() use the bundle's default size,
    // which is in DIPs, when no size is given. Return the art at this size
    // scaled by the DPI of the primary monitor instead, so that it doesn't
    // become smaller at high DPI. For the clients with a size hint, this is
    // the size the XPMs had too, but the XPMs weren't scaled for the others.
    if ( size != wxDefaultSize )
        return wxNullBitmap;

    const wxBitmapBundle bb = CreateBitmapBundle(id, client, size);
    if ( !bb.IsOk() )
        return wxNullBitmap;

    return bb.GetBitmap(wxWindow::FromDIP(bb.GetDefaultSize(), nullptr));
}

wxBitmapBundle
wxDefaultSVGArtProvider::CreateBitmapBundle(const wxArtID& id,
                                            const wxArtClient& client,
                                            const wxSize& size)
{
    // ART(id, name, size) is an entry for the SVG in art/svg/name.h, with its
    // canvas size used when neither the caller nor the client specify any.
    #define ART(artId, name, size) \
        { artId, name ## _svg_data, sizeof(name ## _svg_data), size }

    static const struct ArtEntry
    {
        const char* id;
        const unsigned char* data;
        size_t len;
        int size;
    } s_allArt[] =
    {
#if !defined(__WXUNIVERSAL__) && defined(__WXGTK__)
        // wxMessageBox icons:
        ART(wxART_ERROR,                    error,          48),
        ART(wxART_INFORMATION,              info,           48),
        ART(wxART_WARNING,                  warning,        48),
        ART(wxART_QUESTION,                 question,       48),
#endif

        // standard icons:
#if wxUSE_HTML
        ART(wxART_HELP_SIDE_PANEL,          htmsidep,       16),
        ART(wxART_HELP_SETTINGS,            htmoptns,       16),
        ART(wxART_HELP_BOOK,                htmbook,        16),
        ART(wxART_HELP_FOLDER,              htmfoldr,       16),
        ART(wxART_HELP_PAGE,                htmpage,        16),
#endif // wxUSE_HTML
        ART(wxART_MISSING_IMAGE,            missimg,        32),
        ART(wxART_ADD_BOOKMARK,             addbookm,       16),
        ART(wxART_DEL_BOOKMARK,             delbookm,       16),
        ART(wxART_GO_BACK,                  back,           16),
        ART(wxART_GO_FORWARD,               forward,        16),
        ART(wxART_GO_UP,                    up,             16),
        ART(wxART_GO_DOWN,                  down,           16),
        ART(wxART_GO_TO_PARENT,             toparent,       16),
        ART(wxART_GO_HOME,                  home,           16),
        ART(wxART_GOTO_FIRST,               first,          16),
        ART(wxART_GOTO_LAST,                last,           16),
        ART(wxART_FILE_OPEN,                fileopen,       16),
        ART(wxART_PRINT,                    print,          16),
        ART(wxART_HELP,                     helpicon,       32),
        ART(wxART_TIP,                      tipicon,        32),
        ART(wxART_REPORT_VIEW,              repview,        16),
        ART(wxART_LIST_VIEW,                listview,       16),
        ART(wxART_NEW_DIR,                  new_dir,        16),
        ART(wxART_HARDDISK,                 harddisk,       16),
        ART(wxART_FLOPPY,                   floppy,         16),
        ART(wxART_CDROM,                    cdrom,          16),
        ART(wxART_REMOVABLE,                removable,      16),
        ART(wxART_FOLDER,                   folder,         16),
        ART(wxART_FOLDER_OPEN,              folder_open,    16),
        ART(wxART_GO_DIR_UP,                dir_up,         16),
        ART(wxART_EXECUTABLE_FILE,          exefile,        16),
        ART(wxART_NORMAL_FILE,              deffile,        16),
        ART(wxART_TICK_MARK,                tick,           16),
        ART(wxART_CROSS_MARK,               cross,          16),

        ART(wxART_FILE_SAVE,                filesave,       16),
        ART(wxART_FILE_SAVE_AS,             filesaveas,     16),
        ART(wxART_COPY,                     copy,           16),
        ART(wxART_CUT,                      cut,            16),
        ART(wxART_PASTE,                    paste,          16),
        ART(wxART_DELETE,                   delete,         16),
        ART(wxART_UNDO,                     undo,           16),
        ART(wxART_REDO,                     redo,           16),
        ART(wxART_PLUS,                     plus,           16),
        ART(wxART_MINUS,                    minus,          16),
        ART(wxART_CLOSE,                    close,          16),
        ART(wxART_QUIT,                     quit,           16),
        ART(wxART_FIND,                     find,           16),
        ART(wxART_FIND_AND_REPLACE,         findrepl,       16),
        ART(wxART_FULL_SCREEN,              fullscreen,     16),
        ART(wxART_NEW,                      new,            16),
        ART(wxART_EDIT,                     edit,           16),

        ART(wxART_WX_LOGO,                  wxlogo,         16),
    };

    #undef ART

    for ( const auto& entry : s_allArt )
    {
        if ( id != entry.id )
            continue;

        wxSize sizeDef = size != wxDefaultSize ? size : GetDIPSizeHint(client);
        if ( sizeDef == wxDefaultSize )
            sizeDef = wxSize(entry.size, entry.size);

        return wxBitmapBundle::FromSVG(entry.data, entry.len, sizeDef);
    }

    return wxBitmapBundle();
}

#else // !wxHAS_SVG

// ============================================================================
// wxDefaultArtProvider: the default art as XPMs
// ============================================================================

class wxDefaultArtProvider : public wxArtProvider
{
protected:
    virtual wxBitmap CreateBitmap(const wxArtID& id, const wxArtClient& client,
                                  const wxSize& size) override;
};

// ----------------------------------------------------------------------------
// wxArtProvider::InitStdProvider
// ----------------------------------------------------------------------------

/*static*/ void wxArtProvider::InitStdProvider()
{
    wxArtProvider::PushBack(new wxDefaultArtProvider);
}

// ----------------------------------------------------------------------------
// helper macros
// ----------------------------------------------------------------------------

// Standard macro for getting a resource from XPM file:
#define ART(artId, xpmRc) \
    if ( id == artId ) return wxBitmap(xpmRc##_xpm);

// ----------------------------------------------------------------------------
// XPMs with the art
// ----------------------------------------------------------------------------

#ifndef __WXUNIVERSAL__
    #if defined(__WXGTK__)
        #include "../../art/gtk/info.xpm"
        #include "../../art/gtk/error.xpm"
        #include "../../art/gtk/warning.xpm"
        #include "../../art/gtk/question.xpm"
    #endif
#endif // !__WXUNIVERSAL__

#if wxUSE_HTML
    #include "../../art/htmsidep.xpm"
    #include "../../art/htmoptns.xpm"
    #include "../../art/htmbook.xpm"
    #include "../../art/htmfoldr.xpm"
    #include "../../art/htmpage.xpm"
#endif // wxUSE_HTML

#include "../../art/missimg.xpm"
#include "../../art/addbookm.xpm"
#include "../../art/delbookm.xpm"
#include "../../art/back.xpm"
#include "../../art/forward.xpm"
#include "../../art/up.xpm"
#include "../../art/down.xpm"
#include "../../art/toparent.xpm"
#include "../../art/fileopen.xpm"
#include "../../art/print.xpm"
#include "../../art/helpicon.xpm"
#include "../../art/tipicon.xpm"
#include "../../art/home.xpm"
#include "../../art/first.xpm"
#include "../../art/last.xpm"
#include "../../art/repview.xpm"
#include "../../art/listview.xpm"
#include "../../art/new_dir.xpm"
#include "../../art/harddisk.xpm"
#include "../../art/cdrom.xpm"
#include "../../art/floppy.xpm"
#include "../../art/removable.xpm"
#include "../../art/folder.xpm"
#include "../../art/folder_open.xpm"
#include "../../art/dir_up.xpm"
#include "../../art/exefile.xpm"
#include "../../art/deffile.xpm"
#include "../../art/tick.xpm"
#include "../../art/cross.xpm"

#include "../../art/filesave.xpm"
#include "../../art/filesaveas.xpm"
#include "../../art/copy.xpm"
#include "../../art/cut.xpm"
#include "../../art/paste.xpm"
#include "../../art/delete.xpm"
#include "../../art/new.xpm"
#include "../../art/undo.xpm"
#include "../../art/redo.xpm"
#include "../../art/plus.xpm"
#include "../../art/minus.xpm"
#include "../../art/close.xpm"
#include "../../art/quit.xpm"
#include "../../art/find.xpm"
#include "../../art/findrepl.xpm"
#include "../../art/fullscreen.xpm"
#include "../../art/edit.xpm"

wxBitmap wxDefaultArtProvider_CreateBitmap(const wxArtID& id)
{
#if !defined(__WXUNIVERSAL__) && defined(__WXGTK__)
    // wxMessageBox icons:
    ART(wxART_ERROR,                               error)
    ART(wxART_INFORMATION,                         info)
    ART(wxART_WARNING,                             warning)
    ART(wxART_QUESTION,                            question)
#endif

    // standard icons:
#if wxUSE_HTML
    ART(wxART_HELP_SIDE_PANEL,                     htmsidep)
    ART(wxART_HELP_SETTINGS,                       htmoptns)
    ART(wxART_HELP_BOOK,                           htmbook)
    ART(wxART_HELP_FOLDER,                         htmfoldr)
    ART(wxART_HELP_PAGE,                           htmpage)
#endif // wxUSE_HTML
    ART(wxART_MISSING_IMAGE,                       missimg)
    ART(wxART_ADD_BOOKMARK,                        addbookm)
    ART(wxART_DEL_BOOKMARK,                        delbookm)
    ART(wxART_GO_BACK,                             back)
    ART(wxART_GO_FORWARD,                          forward)
    ART(wxART_GO_UP,                               up)
    ART(wxART_GO_DOWN,                             down)
    ART(wxART_GO_TO_PARENT,                        toparent)
    ART(wxART_GO_HOME,                             home)
    ART(wxART_GOTO_FIRST,                          first)
    ART(wxART_GOTO_LAST,                           last)
    ART(wxART_FILE_OPEN,                           fileopen)
    ART(wxART_PRINT,                               print)
    ART(wxART_HELP,                                helpicon)
    ART(wxART_TIP,                                 tipicon)
    ART(wxART_REPORT_VIEW,                         repview)
    ART(wxART_LIST_VIEW,                           listview)
    ART(wxART_NEW_DIR,                             new_dir)
    ART(wxART_HARDDISK,                            harddisk)
    ART(wxART_FLOPPY,                              floppy)
    ART(wxART_CDROM,                               cdrom)
    ART(wxART_REMOVABLE,                           removable)
    ART(wxART_FOLDER,                              folder)
    ART(wxART_FOLDER_OPEN,                         folder_open)
    ART(wxART_GO_DIR_UP,                           dir_up)
    ART(wxART_EXECUTABLE_FILE,                     exefile)
    ART(wxART_NORMAL_FILE,                         deffile)
    ART(wxART_TICK_MARK,                           tick)
    ART(wxART_CROSS_MARK,                          cross)

    ART(wxART_FILE_SAVE,                           filesave)
    ART(wxART_FILE_SAVE_AS,                        filesaveas)
    ART(wxART_COPY,                                copy)
    ART(wxART_CUT,                                 cut)
    ART(wxART_PASTE,                               paste)
    ART(wxART_DELETE,                              delete)
    ART(wxART_UNDO,                                undo)
    ART(wxART_REDO,                                redo)
    ART(wxART_PLUS,                                plus)
    ART(wxART_MINUS,                               minus)
    ART(wxART_CLOSE,                               close)
    ART(wxART_QUIT,                                quit)
    ART(wxART_FIND,                                find)
    ART(wxART_FIND_AND_REPLACE,                    findrepl)
    ART(wxART_FULL_SCREEN,                         fullscreen)
    ART(wxART_NEW,                                 new)
    ART(wxART_EDIT,                                edit)


    return wxNullBitmap;
}

// ----------------------------------------------------------------------------
// CreateBitmap routine
// ----------------------------------------------------------------------------

wxBitmap wxDefaultArtProvider::CreateBitmap(const wxArtID& id,
                                            const wxArtClient& client,
                                            const wxSize& reqSize)
{
    wxBitmap bmp = wxDefaultArtProvider_CreateBitmap(id);

    if (bmp.IsOk())
    {
        // fit into transparent image with desired size hint from the client
        if (reqSize == wxDefaultSize)
        {
            // find out if there is a desired size for this client
            RescaleOrResizeIfNeeded(bmp, GetSizeHint(client));
        }
    }

    return bmp;
}

#endif // wxHAS_SVG/!wxHAS_SVG

#endif // wxUSE_ARTPROVIDER_STD
