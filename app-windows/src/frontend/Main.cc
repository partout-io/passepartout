// SPDX-FileCopyrightText: 2027 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "PackageConstants.h"
#include "ui/MainView.h"

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int show) {
    DWORD sandboxed = 0;
    DWORD size = 0;
    if (!GetTokenInformation(GetCurrentProcessToken(), TokenIsAppContainer, &sandboxed, sizeof(sandboxed), &size)) {
        OutputDebugStringW(L"Warning: Unable to determine AppContainer status.\n");
    } else if (!sandboxed) {
        OutputDebugStringW(L"Warning: Passepartout is running outside AppContainer.\n");
    }
    Passepartout::MainView window;
    return window.Run(Passepartout::PackageConstants::AppName, show);
}
