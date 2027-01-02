// SPDX-FileCopyrightText: 2027 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "ProfileListView.h"

namespace Passepartout {
HWND ProfileListView::Create(HWND parent) {
    constexpr DWORD Style = WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER;
    if (!CWindowImpl::Create(parent, rcDefault, L"Profiles", Style)) return nullptr;
    SetExtendedListViewStyle(LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);

    const int dpi = static_cast<int>(GetDpiForWindow(parent));
    const auto scale = [dpi](int value) { return MulDiv(value, dpi, USER_DEFAULT_SCREEN_DPI); };
    if (InsertColumn(0, L"Name", LVCFMT_LEFT, scale(230)) == -1 ||
        InsertColumn(1, L"", LVCFMT_LEFT, scale(140)) == -1 ||
        InsertColumn(2, L"", LVCFMT_LEFT, scale(190)) == -1) {
        DestroyWindow();
        return nullptr;
    }

    static constexpr const wchar_t *names[] = {L"Home", L"Office", L"Travel", L"London", L"Tokyo"};
    for (int i = 0; i < ARRAYSIZE(names); ++i) {
        if (InsertItem(i, names[i]) == -1) {
            DestroyWindow();
            return nullptr;
        }
    }
    return m_hWnd;
}
} // namespace Passepartout
