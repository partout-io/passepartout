// SPDX-FileCopyrightText: 2027 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "MainView.h"

namespace Passepartout {
int MainView::Run(const wchar_t *title, int show) {
    const INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_LISTVIEW_CLASSES};
    if (!InitCommonControlsEx(&controls)) return ERROR_DLL_INIT_FAILED;

    const int dpi = static_cast<int>(GetDpiForSystem());
    RECT bounds{0, 0, MulDiv(720, dpi, USER_DEFAULT_SCREEN_DPI), MulDiv(480, dpi, USER_DEFAULT_SCREEN_DPI)};
    if (!Create(nullptr, bounds, title, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN)) return ERROR_CANNOT_MAKE;
    CenterWindow();
    ShowWindow(show);
    // Packaged activation can override the first ShowWindow with SW_HIDE.
    if (!IsWindowVisible()) ShowWindow(SW_SHOWNORMAL);
    return WTL::CMessageLoop().Run();
}

int MainView::OnCreate(LPCREATESTRUCT) {
    return profiles_.Create(m_hWnd) ? 0 : -1;
}

void MainView::OnSize(UINT, SIZE size) {
    if (profiles_.IsWindow()) profiles_.MoveWindow(0, 0, size.cx, size.cy);
}

void MainView::OnSetFocus(HWND) {
    if (profiles_.IsWindow()) profiles_.SetFocus();
}

void MainView::OnGetMinMaxInfo(LPMINMAXINFO limits) {
    const int dpi = static_cast<int>(GetDpiForWindow(m_hWnd));
    limits->ptMinTrackSize.x = MulDiv(640, dpi, USER_DEFAULT_SCREEN_DPI);
    limits->ptMinTrackSize.y = MulDiv(360, dpi, USER_DEFAULT_SCREEN_DPI);
}

LRESULT MainView::OnDpiChanged(UINT, WPARAM, LPARAM bounds, BOOL &) {
    SetWindowPos(nullptr, reinterpret_cast<const RECT *>(bounds), SWP_NOZORDER | SWP_NOACTIVATE);
    return 0;
}

void MainView::OnDestroy() {
    PostQuitMessage(0);
}
} // namespace Passepartout
