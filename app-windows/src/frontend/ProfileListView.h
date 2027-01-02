// SPDX-FileCopyrightText: 2027 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include <atlbase.h>
#include <atlapp.h>
#include <atlwin.h>
#include <atlctrls.h>
#include <atlmisc.h>
#include <atlcrack.h>
#include <string>
#include <vector>

namespace Passepartout {
class ProfileListView final : public ATL::CWindowImpl<ProfileListView>, public WTL::CMessageFilter {
public:
    DECLARE_WND_CLASS_EX(L"Passepartout.ProfileListView", 0, COLOR_BTNFACE)

    HWND Create(HWND parent);
    void UpdateFont(HFONT font, int dpi);

    BEGIN_MSG_MAP(ProfileListView)
        MSG_WM_CREATE(OnCreate)
        MSG_WM_SIZE(OnSize)
        MSG_WM_SETFOCUS(OnSetFocus)
        MSG_WM_CTLCOLORSTATIC(OnStaticColor)
        COMMAND_HANDLER(SearchId, EN_CHANGE, OnSearch)
        COMMAND_HANDLER(ClearId, STN_CLICKED, OnClear)
        NOTIFY_HANDLER(ListId, LVN_GETEMPTYMARKUP, OnEmptyMarkup)
    END_MSG_MAP()

private:
    enum { SearchId = 100, ClearId, ListId };
    BOOL PreTranslateMessage(MSG *message) override;
    int OnCreate(LPCREATESTRUCT);
    void OnSize(UINT, SIZE size);
    void OnSetFocus(HWND);
    HBRUSH OnStaticColor(HDC dc, HWND control);
    LRESULT OnSearch(WORD, WORD, HWND, BOOL &);
    LRESULT OnClear(WORD, WORD, HWND, BOOL &);

    LRESULT OnEmptyMarkup(int, LPNMHDR notification, BOOL &);
    void RenderRows();

    WTL::CFont icons_;
    WTL::CStatic magnifier_, clear_;
    WTL::CEdit search_;
    WTL::CListViewCtrl list_;
    std::vector<std::wstring> names_;
    int column_dpi_ = USER_DEFAULT_SCREEN_DPI;
};
} // namespace Passepartout
