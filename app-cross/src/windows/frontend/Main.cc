// SPDX-FileCopyrightText: 2027 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "PackageConstants.h"
#include <windows.h>

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    // Refuse direct launches without the package's AppContainer token.
    DWORD sandboxed = 0;
    DWORD size = 0;
    if (!GetTokenInformation(GetCurrentProcessToken(), TokenIsAppContainer, &sandboxed, sizeof(sandboxed), &size)) {
        return static_cast<int>(GetLastError());
    }
    if (!sandboxed) return ERROR_ACCESS_DENIED;

    using namespace Passepartout::PackageConstants;
    return MessageBoxW(nullptr, VersionText, AppName, MB_OK) ? 0 : 1;
}
