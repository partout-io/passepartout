// SPDX-FileCopyrightText: 2027 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "PackageConstants.h"
#include <windows.h>
#include <winrt/base.h>

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    // Refuse direct launches without the package's AppContainer token.
    DWORD sandboxed = 0;
    DWORD size = 0;
    if (!GetTokenInformation(GetCurrentProcessToken(), TokenIsAppContainer, &sandboxed, sizeof(sandboxed), &size)) {
        return static_cast<int>(GetLastError());
    }
    if (!sandboxed) return ERROR_ACCESS_DENIED;

    try {
        winrt::init_apartment(winrt::apartment_type::single_threaded);
    } catch (const winrt::hresult_error &error) {
        return error.code().value;
    }
    using namespace Passepartout::PackageConstants;
    const int result = MessageBoxW(nullptr, VersionText, AppName, MB_OK);
    winrt::uninit_apartment();
    return result ? 0 : 1;
}
