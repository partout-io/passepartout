// SPDX-FileCopyrightText: 2027 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "ProfileListView.h"
#include <commctrl.h>

HWND ProfileListViewCreate(HWND parent, HINSTANCE instance) {
    const INITCOMMONCONTROLSEX controls = {sizeof(controls), ICC_LISTVIEW_CLASSES};
    if (!InitCommonControlsEx(&controls)) return NULL;

    HWND list = CreateWindowExW(0, WC_LISTVIEWW, L"Profiles",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER,
        0, 0, 0, 0, parent, NULL, instance, NULL);
    if (!list) return NULL;
    ListView_SetExtendedListViewStyle(list, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);

    const int widths[] = {230, 140, 190};
    const int dpi = (int)GetDpiForWindow(parent);
    for (int i = 0; i < ARRAYSIZE(widths); ++i) {
        LVCOLUMNW column = {0};
        column.mask = LVCF_TEXT | LVCF_WIDTH;
        column.pszText = i == 0 ? L"Name" : L"";
        column.cx = MulDiv(widths[i], dpi, USER_DEFAULT_SCREEN_DPI);
        if (ListView_InsertColumn(list, i, &column) == -1) goto failed;
    }

    static LPWSTR const names[] = {L"Home", L"Office", L"Travel", L"London", L"Tokyo"};
    for (int i = 0; i < ARRAYSIZE(names); ++i) {
        LVITEMW item = {0};
        item.mask = LVIF_TEXT;
        item.iItem = i;
        item.pszText = names[i];
        if (ListView_InsertItem(list, &item) == -1) goto failed;
    }
    return list;

failed:
    DestroyWindow(list);
    return NULL;
}
