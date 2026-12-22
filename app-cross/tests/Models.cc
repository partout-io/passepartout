// SPDX-FileCopyrightText: 2026 Davide De Rosa
// SPDX-License-Identifier: GPL-3.0
#include "../src/models/AppProfileHeader.h"
#include "../src/models/AppPreferences.h"
#include <partout/models/OnDemandModule.h>
#include "../src/models/AppTunnelInfo.h"
#include "../src/models/Event.h"
#include "../src/models/Platform.h"
#include "../src/models/ProfileEventDelete.h"
#include "../src/models/ProfileEventSave.h"
#include "../src/shared/UnimplementedFeatures.h"
#include <cassert>
#include <type_traits>

int main() {
    {
        using namespace Partout::Models;
        TaggedProfile original{};
        TaggedModuleIp ip{}; ip.value.id = "ip";
        TaggedModuleDns dns{}; dns.value.id = "dns";
        TaggedModuleHTTPProxy proxy{}; proxy.value.id = "proxy";
        TaggedModuleOnDemand on_demand{}; on_demand.value.id = "on-demand";
        TaggedModuleOpenVpn vpn{}; vpn.value.id = "vpn";
        original.modules = {ip, dns, proxy, on_demand, vpn};
        original.activeModulesIds = {"ip", "dns", "on-demand", "vpn"};
        std::vector<std::string> denied;
        const auto allowed = Passepartout::Profiles::WithoutUnimplementedFeatures(original, [&](const auto &type) {
            denied.push_back(type);
        });
        assert(allowed.modules.size() == 1);
        assert(std::holds_alternative<TaggedModuleOpenVpn>(allowed.modules.front()));
        assert(allowed.activeModulesIds == std::vector<std::string>{"vpn"});
        assert((denied == std::vector<std::string>{"IP", "DNS", "HTTPProxy", "OnDemand"}));
        assert(original.modules.size() == 5);
        assert(original.activeModulesIds.size() == 4);
        assert(Passepartout::Profiles::WithoutUnimplementedFeatures(allowed, [&](const auto &) {
            assert(false);
        }) == allowed);
    }
    {
        using namespace Partout::Models;
        for (const auto method : {OpenVpnCredentialsOTPMethod::none, OpenVpnCredentialsOTPMethod::append,
                                  OpenVpnCredentialsOTPMethod::encode}) {
            TaggedModuleOpenVpn vpn{};
            vpn.value.id = "vpn";
            vpn.value.credentials.emplace();
            auto &credentials = *vpn.value.credentials;
            credentials.username = "user";
            credentials.password = "secret";
            credentials.otpMethod.value = method;
            credentials.otp = "123456";
            TaggedProfile original{};
            original.modules = {vpn};
            original.activeModulesIds = {"vpn"};
            std::vector<std::string> denied;
            const auto allowed = Passepartout::Profiles::WithoutUnimplementedFeatures(original, [&](const auto &feature) {
                denied.push_back(feature);
            });
            const auto &actual = *std::get<TaggedModuleOpenVpn>(allowed.modules.front()).value.credentials;
            assert(actual.otpMethod.value == OpenVpnCredentialsOTPMethod::none);
            assert(actual.username == "user" && actual.password == "secret");
            assert(actual.otp.has_value() == (method == OpenVpnCredentialsOTPMethod::none));
            assert(denied.size() == (method == OpenVpnCredentialsOTPMethod::none ? 0 : 1));
            if (!denied.empty()) assert(denied.front() == "OpenVPN OTP");
            assert(std::get<TaggedModuleOpenVpn>(original.modules.front()).value.credentials->otpMethod.value == method);
            assert(allowed.activeModulesIds == original.activeModulesIds);
        }
    }
    using namespace Passepartout::Models;
    using Partout::Json;
    static_assert(std::is_same_v<decltype(AppProfileHeader::moduleTypes),
        std::vector<Partout::Models::ModuleType>>);
    static_assert(std::is_same_v<decltype(ProfileEventSave::profile),
        Partout::Models::TaggedProfile>);

    const auto unix_like_platform = Platform::FromJson("unixLike");
    assert(unix_like_platform.value == Platform::unixLike);
    assert(unix_like_platform.ToJson() == "unixLike");

    const auto input = Json::Parse(R"({
        "id":"example", "isEnabled":true, "status":"connected", "onDemand":false
    })");
    auto info = AppTunnelInfo::FromJson(input);
    assert(info.ToJson() == input);
    assert(!info.transfer.has_value());
    assert(!info.lastErrorCode.has_value());

    auto with_null = input;
    with_null.Set("lastErrorCode", nullptr);
    assert(!AppTunnelInfo::FromJson(with_null).lastErrorCode.has_value());

    const auto event = ProfileEventDelete::FromJson(
        {{"type", "ProfileEventDelete"}, {"ids", std::vector<std::string>{"example"}}});
    assert(event.ids == std::vector<std::string>{"example"});
    assert(event.ToJson().At("type") == "ProfileEventDelete");
    const auto decoded = event.ToJson().Get<Event>();
    assert(std::holds_alternative<ProfileEventDelete>(decoded));
    assert(Json(decoded) == event.ToJson());
    bool rejected = false;
    try {
        ProfileEventDelete::FromJson({{"type", "WrongEvent"}, {"ids", std::vector<std::string>{"example"}}});
    } catch (const std::exception &) {
        rejected = true;
    }
    assert(rejected);

    // Generated array validation still checks enums and uniqueness, while
    // unconstrained primitive arrays require no validation loop.
    AppPreferences preferences{};
    preferences.configFlags.emplace_back();
    std::stringstream errors;
    assert(!preferences.Validate(errors));
    assert(errors.str().find("AppPreferences.configFlags[0]") != std::string::npos);
    preferences.configFlags.clear();
    assert(preferences.Validate(errors));
    Partout::Models::OnDemandModule configuration{};
    const Partout::Models::OnDemandModuleOtherNetwork network{
        Partout::Models::OnDemandModuleOtherNetwork::ethernet};
    configuration.withOtherNetworks = {network, network};
    errors.str("");
    assert(!configuration.Validate(errors));
    assert(errors.str().find("may not contain the same item") != std::string::npos);
    configuration.withOtherNetworks = {network};
    assert(configuration.Validate(errors));
    event.Validate();
}
