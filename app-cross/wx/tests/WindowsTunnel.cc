// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "business/platform/WindowsTunnel.h"
#include "Support.h"
#include "shared/ProfileConfiguration.h"
#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <cassert>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Networking.Vpn.h>

namespace {
using Code = Partout::Models::PartoutErrorCode;

void TestProfileConfiguration() {
    using namespace Passepartout::ProfileConfiguration;
    Partout::Models::TaggedProfile profile{};
    profile.id = "e8c1f879-4561-42b0-86bc-45b7e9ae3647";
    profile.name = "B\u00fcro & <Office> ]]>";
    Partout::Models::TaggedModuleDns dns{};
    dns.value.id = "8d7f0e2b-45d7-4396-a9df-3faba1bc02a8";
    profile.modules.emplace_back(dns);
    profile.activeModulesIds = {dns.value.id};
    const auto encoded = Encode(profile);
    assert(Decode(encoded) == profile);
    const winrt::Windows::Networking::Vpn::VpnPlugInProfile native;
    native.CustomConfiguration(encoded);
    assert(Decode(native.CustomConfiguration()) == profile);
    profile.name = "Updated";
    native.CustomConfiguration(Encode(profile));
    assert(Decode(native.CustomConfiguration()) == profile);

    for (const auto invalid : {L"", L"<Other/>", L"<PartoutProfile>secret</PartoutProfile>",
                               L"<!DOCTYPE PartoutProfile><PartoutProfile/>"}) {
        try {
            Decode(invalid);
            assert(false);
        } catch (const winrt::hresult_invalid_argument &error) {
            assert(error.message() == L"Missing or invalid PartoutProfile configuration.");
        }
    }
}

void ExpectError(Code code, const std::function<void()> &operation) {
    try {
        operation();
        assert(false);
    } catch (const Partout::PartoutError &error) {
        assert(error.Code().value == code.value);
    }
}

// The STA deliberately prevents access to Windows VPN management. No test
// creates or modifies a real registration.
void TestSubscription() {
    Passepartout::Windows::Tunnel backend(L"TestPackage_family", "Test VPN", "https://localhost", "tests", true);
    Partout::BaseTunnel &tunnel = backend;
    const auto caller = std::this_thread::get_id();
    unsigned deliveries = 0;
    tunnel.Subscribe([&](auto update) {
        if (std::this_thread::get_id() != caller) return;
        assert(!update);
        ++deliveries;
    });
    assert(deliveries == 1);

    Partout::Models::TaggedProfile profile{};
    profile.id = "id";
    profile.name = "Office";
    ExpectError({Code::ioFailure}, [&] { tunnel.Save(profile); });
    assert(deliveries == 2);
    ExpectError({Code::ioFailure}, [&] { tunnel.Remove(profile.id); });
    assert(deliveries == 3);
    tunnel.Prepare({profile});
    tunnel.Prepare({});
    assert(deliveries == 3);

    unsigned replacements = 0;
    tunnel.Subscribe([&](auto) {
        if (std::this_thread::get_id() != caller) return;
        ++replacements;
        throw std::runtime_error("subscriber failed");
    });
    assert(replacements == 1 && deliveries == 3);
    ExpectError({Code::ioFailure}, [&] { tunnel.Save(profile); });
    assert(replacements == 2);
    tunnel.Unsubscribe();
    ExpectError({Code::ioFailure}, [&] { tunnel.Save(profile); });
    assert(replacements == 2 && deliveries == 3);
}

void TestPolling() {
    std::mutex mutex;
    std::condition_variable changed;
    unsigned deliveries = 0;
    Passepartout::Windows::Tunnel tunnel(L"TestPackage_family", "Test VPN", "https://localhost", "tests");
    tunnel.Subscribe([&](auto) {
        std::lock_guard lock(mutex);
        ++deliveries;
        changed.notify_one();
    });
    {
        std::unique_lock lock(mutex);
        assert(changed.wait_for(lock, std::chrono::seconds(15), [&] { return deliveries >= 3; }));
    }
    tunnel.Unsubscribe();
    std::unique_lock lock(mutex);
    const auto stopped = deliveries;
    assert(!changed.wait_for(lock, std::chrono::milliseconds(1200), [&] { return deliveries != stopped; }));
}

void TestTunnelValidation() {
    ExpectError({Code::invalidValue}, [] {
        Passepartout::Windows::Tunnel tunnel(L"TestPackage_family", "", "https://localhost", "tests");
    });
    Partout::Models::TaggedProfile profile{};
    profile.id = "a";
    profile.name = "Office";
    auto duplicate = profile;
    duplicate.id = "b";
    duplicate.name = "office";
    Passepartout::Windows::Tunnel tunnel(L"TestPackage_family", "Test VPN", "https://localhost", "tests");
    ExpectError({Code::conflict}, [&] { tunnel.Validate(duplicate, {profile}); });
    auto renamed = profile;
    renamed.name = "OFFICE";
    tunnel.Validate(renamed, {profile});
    renamed.name = "Home";
    tunnel.Validate(renamed, {profile, duplicate});
    profile.name = "B\u00fcro";
    duplicate.name = "B\u00dcRO";
    ExpectError({Code::conflict}, [&] { tunnel.Validate(duplicate, {profile}); });
    duplicate.name = "B\u00fcro 2";
    tunnel.Validate(duplicate, {profile});
    ExpectError({Code::ioFailure}, [&] { tunnel.Connect(profile); });
    ExpectError({Code::ioFailure}, [&] { tunnel.Disconnect(profile.id); });
    ExpectError({Code::invalidField}, [&] { tunnel.Save({}); });
    profile.name.clear();
    ExpectError({Code::invalidField}, [&] { tunnel.Connect(profile); });
    profile.name = std::string("A\0B", 3);
    ExpectError({Code::invalidField}, [&] { tunnel.Validate(profile, {}); });
    ExpectError({Code::invalidField}, [&] { tunnel.Remove("  "); });
    ExpectError({Code::invalidField}, [&] { tunnel.Disconnect(""); });
}
}

int main() {
    InitializeTests();
    static_assert(std::is_final_v<Passepartout::Windows::Tunnel>);
    winrt::init_apartment(winrt::apartment_type::single_threaded);
    TestProfileConfiguration();
    TestSubscription();
    TestPolling();
    TestTunnelValidation();
}
