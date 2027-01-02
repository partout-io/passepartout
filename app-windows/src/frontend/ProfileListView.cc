// SPDX-FileCopyrightText: 2027 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "ProfileListView.h"
#include "resources/Resources.h"

namespace Passepartout {
HWND ProfileListView::Create(HWND parent) {
    const INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_LISTVIEW_CLASSES};
    if (!InitCommonControlsEx(&controls)) return nullptr;
    return CWindowImpl::Create(parent, rcDefault, nullptr, WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN);
}

int ProfileListView::OnCreate(LPCREATESTRUCT) {
    constexpr DWORD List = WS_TABSTOP | LVS_REPORT | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER;
    constexpr DWORD Child = WS_CHILD | WS_VISIBLE;
    constexpr DWORD Icon = WS_CHILD | SS_CENTER | SS_CENTERIMAGE;
    if (!magnifier_.Create(m_hWnd, rcDefault, Localized(IDS_SEARCH_ICON).c_str(), Icon | WS_VISIBLE) ||
        !clear_.Create(m_hWnd, rcDefault, Localized(IDS_CLEAR_ICON).c_str(), Icon | SS_NOTIFY, 0, ClearId) ||
        !search_.Create(m_hWnd, rcDefault, nullptr, Child | WS_TABSTOP | WS_CLIPSIBLINGS | ES_AUTOHSCROLL,
                        WS_EX_CLIENTEDGE, SearchId) ||
        !list_.Create(m_hWnd, rcDefault, Localized(IDS_PROFILES).c_str(), Child | List, WS_EX_CLIENTEDGE, ListId)) return -1;

    search_.SetCueBannerText(Localized(IDS_SEARCH).c_str(), TRUE);
    list_.SetExtendedListViewStyle(LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
    if (list_.InsertColumn(0, Localized(IDS_NAME).c_str(), LVCFMT_LEFT, 230) == -1 ||
        list_.InsertColumn(1, Localized(IDS_STATUS).c_str(), LVCFMT_LEFT, 140) == -1 ||
        list_.InsertColumn(2, L"", LVCFMT_LEFT, 190) == -1) return -1;

    names_ = {L"Home", L"Office", L"Travel", L"London", L"Tokyo"};
    RenderRows();
    return 0;
}

void ProfileListView::UpdateFont(HFONT font, int dpi) {
    search_.SetFont(font);
    list_.SetFont(font);
    LOGFONT metrics{};
    if (::GetObject(font, sizeof(metrics), &metrics)) {
        LoadStringW(GetModuleHandleW(nullptr), IDS_ICON_FONT, metrics.lfFaceName, ARRAYSIZE(metrics.lfFaceName));
        WTL::CFont icons;
        icons.CreateFontIndirect(&metrics);
        magnifier_.SetFont(icons);
        clear_.SetFont(icons);
        icons_.Attach(icons.Detach());
    }

    if (dpi == column_dpi_) return;
    for (int i = 0; i < 3; ++i) {
        list_.SetColumnWidth(i, MulDiv(list_.GetColumnWidth(i), dpi, column_dpi_));
    }
    column_dpi_ = dpi;
}

void ProfileListView::OnSize(UINT, SIZE size) {
    if (!list_.IsWindow() || !size.cx || !size.cy) return;
    const int dpi = GetDpiForWindow(m_hWnd);
    const auto dip = [dpi](int value) { return MulDiv(value, dpi, USER_DEFAULT_SCREEN_DPI); };
    const int height = dip(24);
    const int top = height + dip(12);
    search_.MoveWindow(0, 0, size.cx, height);
    search_.SetMargins(height, height);
    const int inset = dip(2);
    const int icon = height - 2 * inset;
    magnifier_.MoveWindow(inset, inset, icon, icon);
    clear_.MoveWindow(size.cx - height + inset, inset, icon, icon);
    list_.MoveWindow(0, top, size.cx, size.cy - top);
}

void ProfileListView::OnSetFocus(HWND) {
    if (search_.IsWindow()) search_.SetFocus();
}

HBRUSH ProfileListView::OnStaticColor(HDC dc, HWND control) {
    if (control != magnifier_ && control != clear_) {
        SetMsgHandled(FALSE);
        return nullptr;
    }
    SetTextColor(dc, GetSysColor(COLOR_GRAYTEXT));
    SetBkColor(dc, GetSysColor(COLOR_WINDOW));
    return GetSysColorBrush(COLOR_WINDOW);
}

BOOL ProfileListView::PreTranslateMessage(MSG *message) {
    if (message->message != WM_KEYDOWN || (message->hwnd != search_ && message->hwnd != list_)) return FALSE;
    if (message->wParam == VK_TAB) {
        if (message->hwnd == search_) list_.SetFocus();
        else search_.SetFocus();
    } else if (message->wParam == VK_ESCAPE && message->hwnd == search_) {
        search_.SetWindowText(L"");
    } else {
        return FALSE;
    }
    return TRUE;
}

LRESULT ProfileListView::OnSearch(WORD, WORD, HWND, BOOL &) {
    clear_.ShowWindow(search_.GetWindowTextLength() ? SW_SHOWNA : SW_HIDE);
    RenderRows();
    return 0;
}

LRESULT ProfileListView::OnClear(WORD, WORD, HWND, BOOL &) {
    search_.SetWindowText(L"");
    search_.SetFocus();
    return 0;
}

void ProfileListView::RenderRows() {
    std::wstring query(search_.GetWindowTextLength(), L'\0');
    search_.GetWindowText(query.data(), static_cast<int>(query.size()) + 1);
    std::vector<bool> selected(names_.size());
    for (int row = list_.GetNextItem(-1, LVNI_SELECTED); row != -1; row = list_.GetNextItem(row, LVNI_SELECTED)) {
        selected[list_.GetItemData(row)] = true;
    }
    list_.SetRedraw(FALSE);
    list_.DeleteAllItems();
    for (size_t i = 0; i < names_.size(); ++i) {
        const auto &name = names_[i];
        if (!query.empty() && FindStringOrdinal(FIND_FROMSTART, name.c_str(), -1, query.c_str(), -1, TRUE) < 0)
            continue;
        const int row = list_.InsertItem(list_.GetItemCount(), name.c_str());
        if (row == -1) break;
        list_.SetItemData(row, i);
        if (selected[i]) list_.SetItemState(row, LVIS_SELECTED, LVIS_SELECTED);
    }
    list_.SetRedraw(TRUE);
    list_.Invalidate();
}

LRESULT ProfileListView::OnEmptyMarkup(int, LPNMHDR notification, BOOL &) {
    auto *empty = reinterpret_cast<NMLVEMPTYMARKUP *>(notification);
    UINT message = names_.empty() ? IDS_NO_PROFILES : IDS_NO_MATCHES;
    empty->dwFlags = EMF_CENTERED;
    LoadStringW(GetModuleHandleW(nullptr), message, empty->szMarkup, ARRAYSIZE(empty->szMarkup));
    return TRUE;
}
} // namespace Passepartout
