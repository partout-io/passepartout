// SPDX-FileCopyrightText: 2027 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "MainView.h"
#include <vector>

namespace Passepartout {
namespace {
std::wstring KeyName(UINT key) {
    const UINT scan = MapVirtualKeyW(key, MAPVK_VK_TO_VSC_EX);
    const LONG bits = MAKELONG(0, LOBYTE(scan)) | (HIBYTE(scan) == 0xE0 ? (1L << 24) : 0);
    wchar_t name[64];
    const int length = GetKeyNameTextW(bits, name, ARRAYSIZE(name));
    return std::wstring(name, length);
}

void AppendShortcutLabels(WTL::CMenu &menu, WTL::CAcceleratorHandle accelerators) {
    std::vector<ACCEL> shortcuts(accelerators.GetEntriesCount());
    const int count = accelerators.CopyAcceleratorTable(shortcuts.data(), static_cast<int>(shortcuts.size()));
    for (int i = 0; i < count; ++i) {
        const auto &shortcut = shortcuts[i];
        MENUITEMINFOW item{sizeof(item)};
        item.fMask = MIIM_STRING;
        if (!menu.GetMenuItemInfo(shortcut.cmd, FALSE, &item)) continue;
        std::wstring text(item.cch, L'\0');
        item.dwTypeData = text.data();
        ++item.cch;
        if (!menu.GetMenuItemInfo(shortcut.cmd, FALSE, &item)) continue;
        text += L'\t';
        if (shortcut.fVirt & FCONTROL) text += KeyName(VK_CONTROL) + L'+';
        if (shortcut.fVirt & FALT) text += KeyName(VK_MENU) + L'+';
        if (shortcut.fVirt & FSHIFT) text += KeyName(VK_SHIFT) + L'+';
        if (shortcut.fVirt & FVIRTKEY) text += KeyName(shortcut.key);
        else text += static_cast<wchar_t>(shortcut.key);
        item.dwTypeData = text.data();
        menu.SetMenuItemInfo(shortcut.cmd, FALSE, &item);
    }
}
} // namespace

int MainView::Run(int show) {
    const int dpi = static_cast<int>(GetDpiForSystem());
    RECT bounds{0, 0, MulDiv(720, dpi, USER_DEFAULT_SCREEN_DPI), MulDiv(480, dpi, USER_DEFAULT_SCREEN_DPI)};
    if (!Create(nullptr, bounds, Localized(IDS_APP_NAME).c_str(), WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN)) return ERROR_CANNOT_MAKE;
    CenterWindow();
    ShowWindow(show);
    // Packaged activation can override the first ShowWindow with SW_HIDE.
    if (!IsWindowVisible()) ShowWindow(SW_SHOWNORMAL);
    WTL::CMessageLoop loop;
    loop.AddMessageFilter(this);
    loop.AddMessageFilter(&profiles_);
    return loop.Run();
}

int MainView::OnCreate(LPCREATESTRUCT) {
    WTL::CMenu menu;
    if (!menu.LoadMenu(IDR_MAIN) || !accelerators_.LoadAccelerators(IDR_MAIN)) return -1;
    AppendShortcutLabels(menu, accelerators_);
    if (!SetMenu(menu)) return -1;
    menu.Detach();

    constexpr DWORD Child = WS_CHILD | WS_VISIBLE;
    if (!profiles_.Create(m_hWnd) ||
        !import_.Create(m_hWnd, rcDefault, Localized(IDS_IMPORT_FILE).c_str(), Child | WS_DISABLED) ||
        !remove_.Create(m_hWnd, rcDefault, Localized(IDS_DELETE_PROFILE).c_str(), Child | WS_DISABLED)) return -1;
    UpdateFonts();
    return 0;
}

void MainView::UpdateFonts() {
    const UINT dpi = GetDpiForWindow(m_hWnd);
    NONCLIENTMETRICS metrics{sizeof(metrics)};
    if (!SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0, dpi)) return;
    WTL::CFont font;
    font.CreateFontIndirect(&metrics.lfMessageFont);
    profiles_.UpdateFont(font, dpi);
    import_.SetFont(font);
    remove_.SetFont(font);
    font_.Attach(font.Detach());
}

BOOL MainView::PreTranslateMessage(MSG *message) {
    return accelerators_.TranslateAccelerator(m_hWnd, message);
}

LRESULT MainView::OnExit(WORD, WORD, HWND, BOOL &) {
    PostMessage(WM_CLOSE);
    return 0;
}

void MainView::OnSize(UINT, SIZE size) {
    if (!remove_.IsWindow() || !size.cx || !size.cy) return;
    const int dpi = GetDpiForWindow(m_hWnd);
    const auto dip = [dpi](int value) { return MulDiv(value, dpi, USER_DEFAULT_SCREEN_DPI); };
    const int gap = dip(12);
    const int width = size.cx - 2 * gap;
    const int height = dip(24);
    const int bottom = size.cy - gap - height;
    profiles_.MoveWindow(gap, gap, width, bottom - 2 * gap);
    import_.MoveWindow(gap, bottom, dip(80), height);
    remove_.MoveWindow(2 * gap + dip(80), bottom, dip(80), height);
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
    UpdateFonts();
    SetWindowPos(nullptr, reinterpret_cast<const RECT *>(bounds), SWP_NOZORDER | SWP_NOACTIVATE);
    return 0;
}

void MainView::OnDestroy() {
    PostQuitMessage(0);
}
} // namespace Passepartout
