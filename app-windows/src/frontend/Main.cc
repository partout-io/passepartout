// SPDX-FileCopyrightText: 2027 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "MainView.h"
#include "../shared/Log.h"

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int show) {
    using namespace Passepartout;
    partout_log_options options{};
    options.level = PartoutLogLevelInfo;
    partout_log_init(&options);

    DWORD sandboxed = 0;
    DWORD size = 0;
    if (!GetTokenInformation(GetCurrentProcessToken(), TokenIsAppContainer, &sandboxed, sizeof(sandboxed), &size)) {
        Log(Localized(IDS_UNKNOWN_CONTAINER));
    } else if (!sandboxed) {
        Log(Localized(IDS_OUTSIDE_CONTAINER));
    }
    MainView window;
    return window.Run(show);
}
