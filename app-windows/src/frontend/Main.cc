// SPDX-FileCopyrightText: 2027 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "MainView.h"
#include "../shared/Log.h"
#include "../shared/LogFlusher.h"

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int show) {
    using namespace Passepartout;
    winrt::handle instance{CreateMutexW(nullptr, FALSE, L"Passepartout.Frontend")};
    if (!instance) return GetLastError();
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (const HWND window = FindWindowW(MainView::ClassName, nullptr)) {
            if (IsIconic(window)) ShowWindowAsync(window, SW_RESTORE);
            SetForegroundWindow(window);
        }
        return 0;
    }

    winrt::init_apartment(winrt::apartment_type::single_threaded);
    partout_log_options options{};
    options.level = PartoutLogLevelInfo;
    options.format = "%t - %c %m";
    options.max_file_bytes = 500000;
    options.max_age_seconds = 86400;
    partout_log_init(&options);

    DWORD sandboxed = 0;
    DWORD size = 0;
    if (!GetTokenInformation(GetCurrentProcessToken(), TokenIsAppContainer, &sandboxed, sizeof(sandboxed), &size)) {
        Log(Localized(IDS_UNKNOWN_CONTAINER));
    } else if (!sandboxed) {
        Log(Localized(IDS_OUTSIDE_CONTAINER));
    }
    LogFlusher logs{"app.txt", std::chrono::seconds(5)};
    logs.Start();
    MainView window;
    return window.Run(show);
}
