// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include "shared/Helpers.h"
#include <partout/shared/TunnelCredentials.h>
#include <winrt/Windows.Networking.Vpn.h>
#include <chrono>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace Passepartout::Agent {
// Construct, use, and destroy each instance on the same thread.
// Async operations may outlive the instance.
class VpnProfiles final {
public:
    using NativeProfile = winrt::Windows::Networking::Vpn::VpnPlugInProfile;
    using Operation = winrt::Windows::Foundation::IAsyncOperation<winrt::Windows::Networking::Vpn::VpnManagementErrorStatus>;

    VpnProfiles(const std::wstring &package_family, std::chrono::steady_clock::time_point deadline);

    static bool SameProfileName(const winrt::hstring &lhs, const winrt::hstring &rhs);
    void Refresh();
    const std::map<std::string, NativeProfile> &Profiles() const { return owned_; }

    // A null operation means no change was necessary.
    void Wait(const Operation &operation) const;
    void Save(const std::string &name, const std::string &uri, bool visible, const winrt::hstring &configuration);
    Operation ConnectAsync(const std::string &name, const std::optional<Partout::TunnelCredentials> &credentials);
    Operation DisconnectAsync(const std::string &name);
    void Remove(const std::string &name);

private:
    void CheckDeadline() const;
    template <typename Async> auto WaitForResult(const Async &operation) const -> decltype(operation.GetResults());

    const std::chrono::steady_clock::time_point deadline_;
    Partout::WinRT::Apartment apartment_;
    const winrt::hstring package_family_;
    winrt::Windows::Networking::Vpn::VpnManagementAgent agent_;
    std::vector<winrt::hstring> other_names_;
    std::map<std::string, NativeProfile> owned_;
};
} // namespace Passepartout::Agent
