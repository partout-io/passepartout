// SPDX-FileCopyrightText: 2027 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include <partout/models/TaggedProfile.h>
#include <winrt/base.h>

namespace Passepartout::ProfileConfiguration {
winrt::hstring Encode(const Partout::Models::TaggedProfile &profile);
Partout::Models::TaggedProfile Decode(const winrt::hstring &configuration);
}
