/////////////////////////////////////////////////////////////////////////////
// Name:        src/html/m_layout.cpp
// Purpose:     wxHtml module for basic paragraphs/layout handling
// Author:      Vaclav Slavik
// Copyright:   (c) 1999 Vaclav Slavik
//              (c) 2026 wxWidgets development team
// Licence:     wxWindows licence
/////////////////////////////////////////////////////////////////////////////

// For compilers that support precompilation, includes "wx.h".
#include "wx/wxprec.h"


#if wxUSE_HTML && wxUSE_STREAMS

#ifndef WX_PRECOMP
    #include "wx/brush.h"
    #include "wx/image.h"
#endif

#include "wx/html/forcelnk.h"
#include "wx/html/m_templ.h"

#include "wx/html/htmlwin.h"
#include "wx/filename.h"
#include "wx/mstream.h"
#include "wx/uri.h"

#include "wx/private/htmlsvg.h"

FORCE_LINK_ME(m_layout)

#include <stdlib.h>                     // bsearch()

//-----------------------------------------------------------------------------
// wxHtmlPageBreakCell
//-----------------------------------------------------------------------------

// Since html isn't a page-layout language, it doesn't support page
// page breaks directly--that requires CSS2 support. But a page-break
// facility is handy, and has been requested more than once on the
// mailing lists. This wxHtml tag handler implements just enough of
// CSS2 to support a page break by recognizing only
//   <div style="page-break-before:always">
//
// wxHtml maintains page breaks in wxHtmlPrintout::m_PageBreaks. The
// tag handler below adds appropriate offsets to that array member.
// wxHtmlDCRenderer::Render() accesses that array and makes a new page
// begin after each page-break tag.

// The page-break handler does all its work in AdjustPagebreak(). For
// all tag handlers, that function adjusts the page-break position.
// For other tags, it determines whether the html element can fit on
// the remainder of the page; if it cannot fit, but must not be split,
// then the function moves the page break provided in the argument up,
// and returns 'true' to inform the caller that the argument was
// modified.
//
// Due to its special purpose, the page-break facility differs from
// other tags. It takes up no space, but it behaves as though there is
// never enough room to fit it on the remainder of the page--it always
// forces a page break. Therefore, unlike other elements that trigger
// a page break, it would never 'fit' on the following page either.
// Therefore it's necessary to compare each pagebreak candidate to the
// array wxHtmlPrintout::m_PageBreaks of pagebreaks already set, and
// set a new one only if it's not in that array.

class wxHtmlPageBreakCell : public wxHtmlCell
{
public:
    explicit wxHtmlPageBreakCell(const wxHtmlTag& tag) : wxHtmlCell(tag) {}

    bool AdjustPagebreak(int* pagebreak, int pageHeight) const override;

    void Draw(wxDC& WXUNUSED(dc),
              int WXUNUSED(x), int WXUNUSED(y),
              int WXUNUSED(view_y1), int WXUNUSED(view_y2),
              wxHtmlRenderingInfo& WXUNUSED(info)) override {}

private:
    wxDECLARE_NO_COPY_CLASS(wxHtmlPageBreakCell);
};

bool
wxHtmlPageBreakCell::AdjustPagebreak(int* pagebreak, int pageHeight) const
{
    // Request a page break at the position of this cell if it's on the current
    // page. Note that it's important not to do it unconditionally or we could
    // end up in an infinite number of page breaks at this cell position.
    if ( m_PosY < *pagebreak && m_PosY > *pagebreak - pageHeight )
    {
        *pagebreak = m_PosY;
        return true;
    }

    return false;
}

class wxHtmlLineBreakCell : public wxHtmlCell
{
public:
    wxHtmlLineBreakCell(const wxHtmlTag& tag, int height) : wxHtmlCell(tag)
        { m_Height = height; }

    void Draw(wxDC& WXUNUSED(dc),
              int WXUNUSED(x), int WXUNUSED(y),
              int WXUNUSED(view_y1), int WXUNUSED(view_y2),
              wxHtmlRenderingInfo& WXUNUSED(info)) override {}

private:
    wxDECLARE_NO_COPY_CLASS(wxHtmlLineBreakCell);
};

static bool HasLayoutContent(wxHtmlContainerCell *c)
{
    for ( wxHtmlCell *cell = c->GetFirstChild(); cell; cell = cell->GetNext() )
    {
        if ( !cell->IsTerminalCell() || !cell->IsFormattingCell() )
            return true;
    }

    return false;
}

TAG_HANDLER_BEGIN(P, "P")
    TAG_HANDLER_CONSTR(P) { }

    TAG_HANDLER_PROC(tag)
    {
        if (m_WParser->GetContainer()->GetFirstChild() != nullptr ||
                m_WParser->GetContainer()->HasId())
        {
            m_WParser->CloseContainer();
            m_WParser->OpenContainer();
        }
        m_WParser->GetContainer()->CopyId(tag);
        m_WParser->GetContainer()->SetIndent(m_WParser->GetCharHeight(), wxHTML_INDENT_TOP);
        m_WParser->GetContainer()->SetAlign(tag);
        return false;
    }

TAG_HANDLER_END(P)



TAG_HANDLER_BEGIN(BR, "BR")
    TAG_HANDLER_CONSTR(BR) { }

    TAG_HANDLER_PROC(tag)
    {
        int al = m_WParser->GetContainer()->GetAlignHor();
        wxHtmlContainerCell *c = m_WParser->GetContainer();

        if ( !HasLayoutContent(c) && !c->HasId() )
        {
            c->CopyId(tag);
            c->SetAlignHor(al);
            c->SetAlign(tag);
            c->InsertCell(
                new wxHtmlLineBreakCell(tag, m_WParser->GetCharHeight()));

            m_WParser->CloseContainer();
            c = m_WParser->OpenContainer();
        }
        else
        {
            m_WParser->CloseContainer();
            c = m_WParser->OpenContainer();
            c->CopyId(tag);
            c->SetMinHeight(m_WParser->GetCharHeight());
        }

        c->SetAlignHor(al);
        c->SetAlign(tag);
        return false;
    }

TAG_HANDLER_END(BR)



TAG_HANDLER_BEGIN(CENTER, "CENTER")
    TAG_HANDLER_CONSTR(CENTER) { }

    TAG_HANDLER_PROC(tag)
    {
        int old = m_WParser->GetAlign();
        wxHtmlContainerCell *c = m_WParser->GetContainer();

        m_WParser->SetAlign(wxHTML_ALIGN_CENTER);
        if (c->GetFirstChild() != nullptr || c->HasId())
        {
            m_WParser->CloseContainer();
            m_WParser->OpenContainer();
        }
        else
            c->SetAlignHor(wxHTML_ALIGN_CENTER);

        if (tag.HasEnding())
        {
            ParseInner(tag);

            m_WParser->SetAlign(old);
            if (c->GetFirstChild() != nullptr || c->HasId())
            {
                m_WParser->CloseContainer();
                m_WParser->OpenContainer();
            }
            else
                c->SetAlignHor(old);

            return true;
        }
        else return false;
    }

TAG_HANDLER_END(CENTER)



TAG_HANDLER_BEGIN(DIV, "DIV")
    TAG_HANDLER_CONSTR(DIV) { }

    TAG_HANDLER_PROC(tag)
    {
        wxString style;
        if(tag.GetParamAsString(wxT("STYLE"), &style))
        {
            if(style.IsSameAs(wxT("PAGE-BREAK-BEFORE:ALWAYS"), false))
            {
                m_WParser->CloseContainer();
                m_WParser->OpenContainer()->InsertCell(new wxHtmlPageBreakCell(tag));
                m_WParser->CloseContainer();
                m_WParser->OpenContainer();
                return false;
            }
            else if(style.IsSameAs(wxT("PAGE-BREAK-INSIDE:AVOID"), false))
            {
                // As usual, reuse the current container if it's empty.
                wxHtmlContainerCell *c = m_WParser->GetContainer();
                if (c->GetFirstChild() != nullptr || c->HasId())
                {
                    // If not, open a new one.
                    m_WParser->CloseContainer();
                    c = m_WParser->OpenContainer();
                }

                c->CopyId(tag);
                // Force this container to live entirely on the same page.
                c->SetCanLiveOnPagebreak(false);

                // Use a nested container so that nested tags that close and
                // reopen a container again close this one, but still remain
                // inside the outer "unbreakable" container.
                m_WParser->OpenContainer();

                ParseInner(tag);

                // Close both the inner and the outer containers and reopen the
                // new current one.
                m_WParser->CloseContainer();
                m_WParser->CloseContainer();
                m_WParser->OpenContainer();

                return true;
            }
            else
            {
                // Treat other STYLE parameters here when they're supported.
                return false;
            }
        }
        else if(tag.HasParam(wxT("ALIGN")))
        {
            int old = m_WParser->GetAlign();
            wxHtmlContainerCell *c = m_WParser->GetContainer();
            if (c->GetFirstChild() != nullptr || c->HasId())
            {
                m_WParser->CloseContainer();
                m_WParser->OpenContainer();
                c = m_WParser->GetContainer();
                c->SetAlign(tag);
                m_WParser->SetAlign(c->GetAlignHor());
            }
            else
            {
                c->SetAlign(tag);
                m_WParser->SetAlign(c->GetAlignHor());
            }
            c->CopyId(tag);

            ParseInner(tag);

            m_WParser->SetAlign(old);
            if (c->GetFirstChild() != nullptr || c->HasId())
            {
                m_WParser->CloseContainer();
                m_WParser->OpenContainer();
            }
            else
                c->SetAlignHor(old);

            return true;
        }
        else
        {
            // Same as BR
            int al = m_WParser->GetContainer()->GetAlignHor();
            wxHtmlContainerCell *c;

            m_WParser->CloseContainer();
            c = m_WParser->OpenContainer();
            c->CopyId(tag);
            c->SetAlignHor(al);
            c->SetAlign(tag);
            c->SetMinHeight(m_WParser->GetCharHeight());
            return false;
        }
    }

TAG_HANDLER_END(DIV)

static wxString wxHtmlResolveBaseHref(wxFileSystem *fs, const wxString& href)
{
    wxURI hrefUri(href);
    if ( hrefUri.IsRelative() )
    {
        const wxString basepath = fs->GetPath();
        wxURI base(basepath);

        if ( !base.IsReference() )
        {
            hrefUri.Resolve(base);
            return hrefUri.BuildUnescapedURI();
        }

        return basepath + href;
    }

    return href;
}

TAG_HANDLER_BEGIN(BASE, "BASE")
    TAG_HANDLER_CONSTR(BASE) { }

    TAG_HANDLER_PROC(tag)
    {
        wxString href;
        wxFileSystem *fs = m_WParser->GetFS();

        if ( fs && tag.GetParamAsString(wxT("HREF"), &href) && !href.empty() )
            fs->ChangePathTo(wxHtmlResolveBaseHref(fs, href));

        return false;
    }

TAG_HANDLER_END(BASE)

TAG_HANDLER_BEGIN(TITLE, "TITLE")
    TAG_HANDLER_CONSTR(TITLE) { }

    TAG_HANDLER_PROC(tag)
    {
        wxHtmlWindowInterface *winIface = m_WParser->GetWindowInterface();
        if (winIface)
        {
            wxString title(tag.GetBeginIter(), tag.GetEndIter1());
            title = m_WParser->GetEntitiesParser()->Parse(title);

            winIface->SetHTMLWindowTitle(title);
        }
        return true;
    }

TAG_HANDLER_END(TITLE)




TAG_HANDLER_BEGIN(BODY, "BODY")
    TAG_HANDLER_CONSTR(BODY) { }

    TAG_HANDLER_PROC(tag)
    {
        wxColour clr;

        if (tag.GetParamAsColour(wxT("TEXT"), &clr))
        {
            m_WParser->SetActualColor(clr);
            m_WParser->GetContainer()->InsertCell(new wxHtmlColourCell(clr));
        }

        if (tag.GetParamAsColour(wxT("LINK"), &clr))
            m_WParser->SetLinkColor(clr);

        const bool hasBgColour = tag.GetParamAsColour("BGCOLOR", &clr);
        if ( hasBgColour )
        {
            m_WParser->SetActualBackgroundColor(clr);
            m_WParser->SetActualBackgroundMode(wxBRUSHSTYLE_TRANSPARENT);
            m_WParser->GetContainer()->InsertCell(
                new wxHtmlColourCell(clr, wxHTML_CLR_TRANSPARENT_BACKGROUND));
        }

        wxHtmlWindowInterface *winIface = m_WParser->GetWindowInterface();
        if ( winIface )
        {
            if ( hasBgColour )
                winIface->SetHTMLBackgroundColour(clr);

            wxString bg;
            if (tag.GetParamAsString("BACKGROUND", &bg))
            {
                wxFSFile *fileBgImage =
                    m_WParser->OpenURL(wxHTML_URL_IMAGE, bg);
                if ( fileBgImage )
                {
                    wxInputStream *is = fileBgImage->GetStream();
                    if ( is )
                    {
                        // SVG background image path
                        const wxString ext = wxFileName(fileBgImage->GetLocation()).GetExt().Lower();

                        wxBitmapBundle svgBundle;
                        if ( wxHtmlLoadSVGBundle(*is, ext, svgBundle) )
                        {
                            if ( svgBundle.IsOk() )
                                winIface->SetHTMLBackgroundImage(svgBundle);
                        }
                        else
                        {
                            wxImage image(*is);
                            if ( image.IsOk() )
                                winIface->SetHTMLBackgroundImage(image);
                        }
                    }

                    delete fileBgImage;
                }
            }
        }

        return false;
    }

TAG_HANDLER_END(BODY)



TAG_HANDLER_BEGIN(BLOCKQUOTE, "BLOCKQUOTE")
    TAG_HANDLER_CONSTR(BLOCKQUOTE) { }

    TAG_HANDLER_PROC(tag)
    {
        wxHtmlContainerCell *c;

        m_WParser->CloseContainer();
        c = m_WParser->OpenContainer();

        c->CopyId(tag);
        if (c->GetAlignHor() == wxHTML_ALIGN_RIGHT)
            c->SetIndent(5 * m_WParser->GetCharWidth(), wxHTML_INDENT_RIGHT);
        else
            c->SetIndent(5 * m_WParser->GetCharWidth(), wxHTML_INDENT_LEFT);

        c->SetIndent(m_WParser->GetCharHeight(), wxHTML_INDENT_TOP);
        m_WParser->OpenContainer();
        ParseInner(tag);
        c = m_WParser->CloseContainer();
        c->SetIndent(m_WParser->GetCharHeight(), wxHTML_INDENT_BOTTOM);
        m_WParser->CloseContainer();
        m_WParser->OpenContainer();
        return true;
    }

TAG_HANDLER_END(BLOCKQUOTE)



TAG_HANDLER_BEGIN(SUBSUP, "SUB,SUP")

    TAG_HANDLER_PROC(tag)
    {
        bool issub = (tag.GetName() == wxT("SUB"));
        wxHtmlScriptMode oldmode = m_WParser->GetScriptMode();
        int oldbase = m_WParser->GetScriptBaseline();
        int oldsize = m_WParser->GetFontSize();

        wxHtmlContainerCell *cont = m_WParser->GetContainer();
        wxHtmlCell *c = cont->GetLastChild();

        m_WParser->SetScriptMode(issub ? wxHTML_SCRIPT_SUB : wxHTML_SCRIPT_SUP);
        m_WParser->SetScriptBaseline(
                oldbase + (c ? c->GetScriptBaseline() : 0));

        // select smaller font
        m_WParser->SetFontSize(m_WParser->GetFontSize()-2);
        cont->InsertCell(new wxHtmlFontCell(m_WParser->CreateCurrentFont()));

        ParseInner(tag);

        // restore font size
        m_WParser->SetFontSize(oldsize);
        m_WParser->GetContainer()->InsertCell(
            new wxHtmlFontCell(m_WParser->CreateCurrentFont()));

        // restore base and alignment
        m_WParser->SetScriptBaseline(oldbase);
        m_WParser->SetScriptMode(oldmode);

        return true;
    }

TAG_HANDLER_END(SUBSUP)


// Tag handler for tags that we have to ignore, otherwise non-text data
// would show up as text:
TAG_HANDLER_BEGIN(DoNothing, "SCRIPT")
    TAG_HANDLER_CONSTR(DoNothing) { }

    TAG_HANDLER_PROC(WXUNUSED(tag))
    {
        return true;
    }
TAG_HANDLER_END(DoNothing)





TAGS_MODULE_BEGIN(Layout)

    TAGS_MODULE_ADD(P)
    TAGS_MODULE_ADD(BR)
    TAGS_MODULE_ADD(CENTER)
    TAGS_MODULE_ADD(DIV)
    TAGS_MODULE_ADD(BASE)
    TAGS_MODULE_ADD(TITLE)
    TAGS_MODULE_ADD(BODY)
    TAGS_MODULE_ADD(BLOCKQUOTE)
    TAGS_MODULE_ADD(SUBSUP)
    TAGS_MODULE_ADD(DoNothing)

TAGS_MODULE_END(Layout)

#endif
