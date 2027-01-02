// SPDX-FileCopyrightText: 2027 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "PackageConstants.h"
#include <windows.h>

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    DWORD sandboxed = 0;
    DWORD size = 0;
    if (!GetTokenInformation(GetCurrentProcessToken(), TokenIsAppContainer, &sandboxed, sizeof(sandboxed), &size)) {
        OutputDebugStringW(L"Warning: Unable to determine AppContainer status.\n");
    } else if (!sandboxed) {
        OutputDebugStringW(L"Warning: Passepartout is running outside AppContainer.\n");
    }

    using namespace Passepartout::PackageConstants;
    return MessageBoxW(nullptr, VersionText, AppName, MB_OK) ? 0 : 1;
}
