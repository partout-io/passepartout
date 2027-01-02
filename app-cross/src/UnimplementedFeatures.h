// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include <partout/models/TaggedProfile.h>
#include <algorithm>
#include <functional>
#include <type_traits>

namespace Passepartout::Profiles {

template<typename T>
inline constexpr bool IsUnimplementedModuleType =
    std::is_same_v<T, Partout::Models::TaggedModuleIp> ||
    std::is_same_v<T, Partout::Models::TaggedModuleOnDemand> ||
    std::is_same_v<T, Partout::Models::TaggedModuleDns> ||
    std::is_same_v<T, Partout::Models::TaggedModuleHTTPProxy>;

inline bool IsUnimplementedModule(const Partout::Models::TaggedModule &module) {
    return std::visit([](const auto &tagged) {
        return IsUnimplementedModuleType<std::decay_t<decltype(tagged)>>;
    }, module);
}

inline Partout::Models::TaggedProfile WithoutUnimplementedFeatures(
    const Partout::Models::TaggedProfile &profile, const std::function<void(const std::string &)> &on_denied
) {
    // FIXME: ###, Support unimplemented features later
    auto result = profile;
    result.modules.erase(std::remove_if(result.modules.begin(), result.modules.end(), [&](const auto &module) {
        return std::visit([&](const auto &tagged) {
            using T = std::decay_t<decltype(tagged)>;
            if constexpr (IsUnimplementedModuleType<T>) {
                on_denied(tagged.type);
                auto &ids = result.activeModulesIds;
                ids.erase(std::remove(ids.begin(), ids.end(), tagged.value.id), ids.end());
                return true;
            } else {
                return false;
            }
        }, module);
    }), result.modules.end());
    for (auto &module : result.modules) {
        auto *vpn = std::get_if<Partout::Models::TaggedModuleOpenVpn>(&module);
        if (!vpn || !vpn->value.credentials) continue;
        auto &credentials = *vpn->value.credentials;
        if (credentials.otpMethod.value == Partout::Models::OpenVpnCredentialsOTPMethod::none) continue;
        on_denied("OpenVPN OTP");
        // FIXME: ###, Retain the password
        // When restoring append/encode OTP, let interactive preparation retain
        // this saved base password and store the prompt response separately as OTP.
        credentials.otpMethod.value = Partout::Models::OpenVpnCredentialsOTPMethod::none;
        credentials.otp.reset();
    }
    return result;
}
}
