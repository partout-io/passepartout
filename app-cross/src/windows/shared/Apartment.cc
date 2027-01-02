// SPDX-FileCopyrightText: 2026 Davide De Rosa
// SPDX-License-Identifier: GPL-3.0
#include "Apartment.h"
#include <windows.h>
#include <roapi.h>
#include <winrt/base.h>

namespace Passepartout::WinRT {
void Apartment::EnsureMultithreaded() {
    // Activation factories on daemon and Go threads outlive individual sessions.
    static const auto apartment = [] {
        CO_MTA_USAGE_COOKIE cookie{};
        winrt::check_hresult(CoIncrementMTAUsage(&cookie));
        return cookie;
    }();
    (void)apartment;
}

Apartment::Apartment(bool allow_sta) {
    EnsureMultithreaded();
    const auto hr = RoInitialize(RO_INIT_MULTITHREADED);
    if (allow_sta && hr == RPC_E_CHANGED_MODE) return;
    winrt::check_hresult(hr);
    initialized_ = true;
}

Apartment::~Apartment() {
    if (initialized_) RoUninitialize();
}
} // namespace Passepartout::WinRT
