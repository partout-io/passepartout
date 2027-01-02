// SPDX-FileCopyrightText: 2027 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include <partout.h>
#include <string_view>
#include <winrt/base.h>

namespace Passepartout {
inline void Log(const char *message) {
    constexpr partout_log_context context{nullptr, "Frontend"};
    partout_log_append(PartoutLogLevelNotice, &context, message);
}

inline void Log(std::wstring_view message) {
    Log(winrt::to_string(message).c_str());
}
} // namespace Passepartout
