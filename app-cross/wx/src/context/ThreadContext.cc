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
    winrt::check_hresult(RoInitialize(type));
#endif
}

ThreadContext::~ThreadContext() {
#ifdef _WIN32
    RoUninitialize();
#endif
}
}
