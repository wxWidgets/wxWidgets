///////////////////////////////////////////////////////////////////////////////
// Name:        wx/msw/calpos.h
// Purpose:     Calendar control date cell position.
// Author:      Steve Cornett
// Created:     2026-11-30
// Copyright:   (c) 2026 wxWidgets development team
// Licence:     wxWindows licence
///////////////////////////////////////////////////////////////////////////////

#ifndef _WX_MSW_CALPOS_H_
#define _WX_MSW_CALPOS_H_

// Position of a date cell within the Windows calendar control.
class wxCalPos
{
public:
    wxCalPos() = default;
    wxCalPos(int cal, int col, int row)
    {
        m_cal = cal;
        m_col = col;
        m_row = row;
    }

    bool Equals(const wxCalPos& pos) const
    {
        return
            m_cal == pos.m_cal &&
            m_col == pos.m_col &&
            m_row == pos.m_row;
    }

    int m_cal = -1;
    int m_col = -1;
    int m_row = -1;
};

#endif // _WX_MSW_CALPOS_H_
