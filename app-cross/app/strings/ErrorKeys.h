// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include "StringKey.h"
#include <partout/models/OpenVPNErrorCode.h>
#include <partout/models/WireGuardErrorCode.h>
#include <optional>

namespace Passepartout::Strings {
std::optional<StringKey> OpenVPNConnectionKey(const std::optional<Partout::Models::OpenVPNErrorCode> &code);
StringKey WireGuardParsingKey(const Partout::Models::WireGuardErrorCode &code);
}
