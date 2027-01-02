// SPDX-FileCopyrightText: 2026 Davide De Rosa
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include <partout/models/TunnelSnapshotEnvironment.h>
#include <optional>
#include <winrt/base.h>

namespace Passepartout::Agent {
bool SameProfileName(const winrt::hstring &lhs, const winrt::hstring &rhs);
std::optional<Partout::Models::TunnelSnapshotEnvironment> InterfaceEnvironment(const winrt::hstring &name);
} // namespace Passepartout::Agent
