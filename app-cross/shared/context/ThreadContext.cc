// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "ThreadContext.h"
#ifdef _WIN32
#include <roapi.h>
#include <winrt/base.h>
#endif

namespace Passepartout {
ThreadContext::ThreadContext([[maybe_unused]] Mode mode) {
#ifdef _WIN32
    auto type = RO_INIT_MULTITHREADED;
#if WINAPI_FAMILY_PARTITION(WINAPI_PARTITION_DESKTOP)
    if (mode == Mode::ui) type = RO_INIT_SINGLETHREADED;
#endif
    const auto result = RoInitialize(type);
    if (mode == Mode::any && result == RPC_E_CHANGED_MODE) return;
    winrt::check_hresult(result);
    initialized_ = true;
#endif
}

ThreadContext::~ThreadContext() {
#ifdef _WIN32
    if (initialized_) RoUninitialize();
#endif
}
}
