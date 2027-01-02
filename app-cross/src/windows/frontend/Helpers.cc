// SPDX-FileCopyrightText: 2026 Davide De Rosa
// SPDX-License-Identifier: GPL-3.0
#include <ws2tcpip.h>
#include "Helpers.h"
#include <iphlpapi.h>
#include <netioapi.h>
#include <limits>

namespace Passepartout::Agent {
bool SameProfileName(const winrt::hstring &lhs, const winrt::hstring &rhs) {
    return CompareStringOrdinal(lhs.c_str(), -1, rhs.c_str(), -1, TRUE) == CSTR_EQUAL;
}

std::optional<Partout::Models::TunnelSnapshotEnvironment> InterfaceEnvironment(const winrt::hstring &name) {
    MIB_IF_ROW2 row{};
    if (ConvertInterfaceAliasToLuid(name.c_str(), &row.InterfaceLuid) != NO_ERROR || GetIfEntry2(&row) != NO_ERROR) return {};
    if (row.OperStatus != IfOperStatusUp || (row.Type != IF_TYPE_PPP && row.Type != IF_TYPE_TUNNEL)) return {};
    constexpr auto limit = static_cast<ULONG64>(std::numeric_limits<int64_t>::max());
    if (row.InOctets > limit || row.OutOctets > limit) return {};
    Partout::Models::TunnelSnapshotEnvironment result{};
    result.connectionStatus.value = Partout::Models::ConnectionStatus::connected;
    result.dataCount.sent = static_cast<int64_t>(row.OutOctets);
    result.dataCount.received = static_cast<int64_t>(row.InOctets);
    return result;
}
} // namespace Passepartout::Agent
