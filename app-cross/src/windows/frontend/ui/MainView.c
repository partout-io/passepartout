// SPDX-FileCopyrightText: 2027 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "MainView.h"
#include "ProfileListView.h"

static LRESULT CALLBACK MainViewProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    HWND list = (HWND)GetWindowLongPtrW(window, GWLP_USERDATA);
    switch (message) {
        case WM_CREATE:
            list = ProfileListViewCreate(window, ((CREATESTRUCTW *)lParam)->hInstance);
            if (!list) return -1;
            SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)list);
            return 0;
        case WM_SIZE:
            if (list) MoveWindow(list, 0, 0, LOWORD(lParam), HIWORD(lParam), TRUE);
            return 0;
        case WM_SETFOCUS:
            if (list) SetFocus(list);
            return 0;
        case WM_GETMINMAXINFO: {
            MINMAXINFO *limits = (MINMAXINFO *)lParam;
            const int dpi = (int)GetDpiForWindow(window);
            limits->ptMinTrackSize.x = MulDiv(640, dpi, USER_DEFAULT_SCREEN_DPI);
            limits->ptMinTrackSize.y = MulDiv(360, dpi, USER_DEFAULT_SCREEN_DPI);
            return 0;
        }
        case WM_DPICHANGED: {
            const RECT *bounds = (const RECT *)lParam;
            SetWindowPos(window, NULL, bounds->left, bounds->top,
                bounds->right - bounds->left, bounds->bottom - bounds->top, SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

int MainViewRun(HINSTANCE instance, LPCWSTR title, int show) {
    WNDCLASSW cls = {0};
    cls.lpfnWndProc = MainViewProc;
    cls.hInstance = instance;
    cls.hCursor = LoadCursorW(NULL, IDC_ARROW);
    cls.lpszClassName = L"Passepartout.MainView";
    if (!RegisterClassW(&cls)) return (int)GetLastError();

    RECT work;
    if (!SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0)) return (int)GetLastError();
    const int dpi = (int)GetDpiForSystem();
    const int width = MulDiv(720, dpi, USER_DEFAULT_SCREEN_DPI);
    const int height = MulDiv(480, dpi, USER_DEFAULT_SCREEN_DPI);
    HWND window = CreateWindowExW(0, cls.lpszClassName, title, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        work.left + (work.right - work.left - width) / 2, work.top + (work.bottom - work.top - height) / 2,
        width, height, NULL, NULL, instance, NULL);
    if (!window) return (int)GetLastError();
    ShowWindow(window, show);
    // Packaged activation can override the first ShowWindow with SW_HIDE.
    if (!IsWindowVisible(window)) ShowWindow(window, SW_SHOWNORMAL);

    MSG msg;
    BOOL result;
    while ((result = GetMessageW(&msg, NULL, 0, 0)) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return result == -1 ? (int)GetLastError() : (int)msg.wParam;
}
