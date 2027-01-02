// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "VpnProfiles.h"
#include <windows.h>
#include <partout/shared/PartoutError.h>
#include <stdexcept>
#include <partout/shared/Log.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Security.Credentials.h>

namespace {
void CheckResult(winrt::Windows::Networking::Vpn::VpnManagementErrorStatus result) {
    using Code = Partout::Models::PartoutErrorCode;
    using Error = winrt::Windows::Networking::Vpn::VpnManagementErrorStatus;
    switch (result) {
        case Error::Ok: return;
        case Error::AccessDenied: throw winrt::hresult_access_denied();
        case Error::CertificateFailure:
        case Error::SmartCardFailure:
        case Error::EapFailure:
        case Error::GeneralAuthenticationFailure:
        case Error::UserNamePassword: throw Partout::PartoutError({Code::authentication});
        case Error::DnsNotResolvable: throw Partout::PartoutError({Code::dnsFailure});
        case Error::NoConnection: throw Partout::PartoutError({Code::linkNotActive});
        case Error::InvalidXmlSyntax: throw Partout::PartoutError({Code::encoding});
        case Error::ProfileInvalidAppId:
        case Error::ProfileNameTooLong:
        case Error::InvalidIP:
        case Error::CannotFindProfile: throw Partout::PartoutError({Code::invalidValue});
        default:
            throw Partout::PartoutError({Code::ioFailure}, {}, std::make_exception_ptr(
                std::runtime_error("VpnManagementErrorStatus " + std::to_string(static_cast<int>(result)))
            ));
    }
}
} // namespace

namespace Passepartout::Agent {
using Status = winrt::Windows::Networking::Vpn::VpnManagementConnectionStatus;
using Code = Partout::Models::PartoutErrorCode;

VpnProfiles::VpnProfiles(const std::wstring &package_family,
                         std::chrono::steady_clock::time_point deadline)
    : deadline_(deadline), package_family_(package_family) {
    if (package_family_.empty()) throw Partout::PartoutError({Code::invalidValue});
    Refresh();
}

bool VpnProfiles::SameProfileName(const winrt::hstring &lhs, const winrt::hstring &rhs) {
    return CompareStringOrdinal(lhs.c_str(), -1, rhs.c_str(), -1, TRUE) == CSTR_EQUAL;
}

void VpnProfiles::Refresh() {
    CheckDeadline();
    const auto entries = WaitForResult(agent_.GetProfilesAsync());
    std::map<std::string, NativeProfile> owned;
    std::vector<winrt::hstring> other_names;
    for (const auto &entry : entries) {
        const auto plugin = entry.try_as<NativeProfile>();
        if (plugin && plugin.VpnPluginPackageFamilyName() == package_family_) {
            if (!owned.emplace(winrt::to_string(plugin.ProfileName()), plugin).second)
                throw Partout::PartoutError({Code::conflict});
            continue;
        }
        other_names.push_back(entry.ProfileName());
    }
    owned_.swap(owned);
    other_names_.swap(other_names);
}

void VpnProfiles::Save(
    const std::string &name, const std::string &uri, bool visible, const winrt::hstring &configuration
) {
    const auto existing = owned_.find(name);
    const bool update = existing != owned_.end();
    if (update && existing->second.CustomConfiguration() == configuration) return;
    const auto native_name = winrt::to_hstring(name);
    for (const auto &other : other_names_) {
        if (SameProfileName(native_name, other)) throw Partout::PartoutError({Code::conflict});
    }
    for (const auto &[key, other] : owned_) {
        if (key != name && SameProfileName(native_name, other.ProfileName())) throw Partout::PartoutError({Code::conflict});
    }
    const winrt::Windows::Foundation::Uri server(winrt::to_hstring(uri));
    const auto profile = update ? existing->second : NativeProfile{};
    if (!update) {
        profile.ProfileName(native_name);
        profile.VpnPluginPackageFamilyName(package_family_);
    }
    profile.CustomConfiguration(configuration);
    profile.RequireVpnClientAppUI(visible);
    profile.RememberCredentials(false);
    profile.ServerUris().Clear();
    profile.ServerUris().Append(server);
    CheckDeadline();
    const auto operation = update ? "UpdateProfileFromObjectAsync" : "AddProfileFromObjectAsync";
    Partout::Log::AppendInfo("VpnProfiles: %s", operation);
    try {
        const auto status = WaitForResult(
            update ? agent_.UpdateProfileFromObjectAsync(profile) : agent_.AddProfileFromObjectAsync(profile)
        );
        Partout::Log::AppendInfo("VpnProfiles: %s returned status=%d", operation, static_cast<int>(status));
        CheckResult(status);
    } catch (...) {
        Partout::Log::AppendError("VpnProfiles: %s failed", operation);
        throw;
    }
    if (!update) owned_.emplace(name, profile);
}

VpnProfiles::Operation VpnProfiles::ConnectAsync(
    const std::string &name, const std::optional<Partout::TunnelCredentials> &credentials
) {
    const auto &profile = owned_.at(name);
    CheckDeadline();
    if (!credentials) return agent_.ConnectProfileAsync(profile);
    const winrt::Windows::Security::Credentials::PasswordCredential cred(
        profile.ProfileName(), winrt::to_hstring(credentials->username), winrt::to_hstring(credentials->password)
    );
    return agent_.ConnectProfileWithPasswordCredentialAsync(profile, cred);
}

VpnProfiles::Operation VpnProfiles::DisconnectAsync(const std::string &name) {
    const auto it = owned_.find(name);
    if (it == owned_.end()) return nullptr;
    CheckDeadline();
    return agent_.DisconnectProfileAsync(it->second);
}

void VpnProfiles::Remove(const std::string &name) {
    const auto it = owned_.find(name);
    if (it == owned_.end()) return;
    if (it->second.ConnectionStatus() != Status::Disconnected) Wait(DisconnectAsync(name));
    CheckDeadline();
    Wait(agent_.DeleteProfileAsync(it->second));
    owned_.erase(it);
}

void VpnProfiles::CheckDeadline() const {
    if (std::chrono::steady_clock::now() >= deadline_) throw Partout::PartoutError({Code::timeout});
}

template <typename Async>
auto VpnProfiles::WaitForResult(const Async &operation) const -> decltype(operation.GetResults()) {
    using Clock = std::chrono::steady_clock;
    const auto remaining = std::chrono::ceil<std::chrono::milliseconds>(deadline_ - Clock::now());
    if (remaining.count() <= 0 ||
        operation.wait_for(remaining) == winrt::Windows::Foundation::AsyncStatus::Started) {
        operation.Cancel();
        throw Partout::PartoutError({Code::timeout});
    }
    return operation.GetResults();
}

void VpnProfiles::Wait(const Operation &operation) const {
    if (operation) CheckResult(WaitForResult(operation));
}
} // namespace Passepartout::Agent
