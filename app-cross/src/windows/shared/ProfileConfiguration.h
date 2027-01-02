// SPDX-FileCopyrightText: 2027 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include <string>
#include <string_view>
#include <winrt/base.h>

namespace Passepartout::ProfileConfiguration {
winrt::hstring Encode(std::string_view text);
std::string Decode(const winrt::hstring &configuration);
}
