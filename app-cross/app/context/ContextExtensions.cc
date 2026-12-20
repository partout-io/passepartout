// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "ContextExtensions.h"
#include "AppConstantsResource.h"
#include "../../shared/context/CrossConstants.h"
#include "../business/extensions/AppConstantsExtensions.h"
#include "../business/strategy/FakeTunnelStrategy.h"
#include <partout/Runtime.h>
#include <algorithm>
#include <cctype>
#ifdef _WIN32
#include "../business/platform/WindowsHttpClient.h"
#include "../business/platform/WindowsPreferencesRepository.h"
#include "../observables/Worker.h"
#include <partout/winrt/WinRTTunnelStrategy.h>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Foundation.Collections.h>
#else
#include "../business/strategy/FilePreferencesRepository.h"
#include "../business/strategy/OfflineHttpClient.h"
#endif

namespace Passepartout {
#ifdef _WIN32
bool ReviewIssue(const std::string &recipient_address, const Models::Issue &issue);
#endif

Models::Platform::ePlatform ApplicationPlatform() {
#ifdef _WIN32
    return Models::Platform::windows;
#else
    return Models::Platform::unixLike;
#endif
}

Profile ImportProfile(const std::string &text, const std::string &name, const std::optional<std::string> &passphrase) {
    std::optional<Partout::Models::ModuleImportContext> context;
    if (passphrase) {
        Partout::Models::ModuleImportContextOpenVpn options;
        options.passphrase = passphrase;
        context = options;
    }
    return Partout::Runtime::ImportProfile(text, name, {}, context);
}

std::unique_ptr<HttpClient> MakeHttpClient([[maybe_unused]] const Models::AppConstants &constants) {
#ifdef _WIN32
    return std::make_unique<Windows::HttpClient>(Constants::HTTPTimeout(constants.url));
#else
    // FIXME: ###, Implement on .unixLike and remove the corresponding [[maybe_unused]] attributes.
    return std::make_unique<OfflineHttpClient>();
#endif
}

std::unique_ptr<PreferencesRepository> MakePreferencesRepository(
    [[maybe_unused]] const std::filesystem::path &directory,
    const CrossConstantsType &constants
) {
#ifdef _WIN32
    return std::make_unique<Windows::PreferencesRepository>(constants.storage.preferences_key);
#else
    return std::make_unique<FilePreferencesRepository>(directory / constants.storage.preferences_file);
#endif
}

std::unique_ptr<Partout::Tunnel> MakeTunnel([[maybe_unused]] bool demo, [[maybe_unused]] const CrossConstantsType &constants) {
#ifdef _WIN32
    if (!demo) {
        return std::make_unique<Partout::Tunnel>(
            std::make_unique<Partout::WinRTTunnelStrategy>(constants.tunnel.server_uri, constants.app.name)
        );
    }
#else
    // FIXME: ###, Implement on .unixLike and remove the corresponding [[maybe_unused]] attributes.
#endif
    return std::make_unique<Partout::Tunnel>(std::make_unique<FakeTunnelStrategy>());
}

RegistrationReader MakeRegistrationReader([[maybe_unused]] bool demo, [[maybe_unused]] const Worker &worker) {
#ifdef _WIN32
    if (demo) return {};
    return [&worker] {
        using namespace winrt::Windows;
        using Strategy = Partout::WinRTTunnelStrategy;
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        struct Apartment {
            ~Apartment() { winrt::uninit_apartment(); }
        } apartment;
        const auto family = ApplicationModel::Package::Current().Id().FamilyName();
        const Networking::Vpn::VpnManagementAgent agent;
        const auto operation = agent.GetProfilesAsync();
        const auto deadline = std::chrono::steady_clock::now() + Strategy::ManagementOperationTimeout;
        while (operation.Status() == Foundation::AsyncStatus::Started) {
            if (worker.IsStopping() || std::chrono::steady_clock::now() >= deadline) {
                operation.Cancel();
                throw Partout::PartoutError({worker.IsStopping() ? Partout::Models::PartoutErrorCode::operationCancelled
                                                                 : Partout::Models::PartoutErrorCode::timeout});
            }
            std::this_thread::sleep_for(Strategy::AsyncPollInterval);
        }
        TunnelRegistrations result;
        for (const auto &entry : operation.GetResults()) {
            const auto plugin = entry.try_as<Networking::Vpn::VpnPlugInProfile>();
            if (!plugin || plugin.VpnPluginPackageFamilyName() != family) continue;
            if (const auto id = Strategy::DecodeId(plugin.CustomConfiguration()))
                result.emplace(*id, winrt::to_string(plugin.ProfileName()));
        }
        return result;
    };
#else
    return {};
#endif
}

bool ReportIssue([[maybe_unused]] const std::string &recipient, [[maybe_unused]] const Models::Issue &issue) {
#ifdef _WIN32
    return ReviewIssue(recipient, issue);
#else
    // FIXME: ###, Implement on .unixLike and remove the corresponding [[maybe_unused]] attributes.
    return false;
#endif
}
}

namespace Passepartout::Constants {
Models::AppConstants Load() {
    return Models::AppConstants::FromJson(Partout::Json::Parse(AppConstantsResource));
}
}

namespace Passepartout::Profiles {
std::filesystem::path Directory(
    const std::filesystem::path &root,
    const Models::AppConstants &constants
) {
    auto name = constants.containers.local;
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    if (name.empty() || name == "." || name == ".." ||
        name.find_first_of("/\\:") != std::string::npos)
        throw StorageException(StorageException::Code::InvalidFile);
    return root / Paths::FromUtf8(name);
}
}
