// SPDX-FileCopyrightText: 2027 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "MainView.h"

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int show) {
    DWORD sandboxed = 0;
    DWORD size = 0;
    if (!GetTokenInformation(GetCurrentProcessToken(), TokenIsAppContainer, &sandboxed, sizeof(sandboxed), &size)) {
        OutputDebugStringW(Passepartout::Localized(IDS_UNKNOWN_CONTAINER).c_str());
    } else if (!sandboxed) {
        OutputDebugStringW(Passepartout::Localized(IDS_OUTSIDE_CONTAINER).c_str());
    }
    Passepartout::MainView window;
    return window.Run(show);
}
