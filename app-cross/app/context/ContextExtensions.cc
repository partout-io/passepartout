// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "ContextExtensions.h"
#include "../../shared/context/CrossConstants.h"
#include "../business/extensions/AppConstantsExtensions.h"
#include "../business/strategy/FakeTunnelStrategy.h"
#include <partout/Runtime.h>
#ifdef _WIN32
#include "../business/platform/WindowsHttpClient.h"
#include <partout/winrt/WinRTTunnelStrategy.h>
#else
#include "../business/strategy/FilePreferencesRepository.h"
#include "../business/strategy/OfflineHttpClient.h"
#endif

namespace Passepartout {
#ifdef _WIN32
bool ReviewIssue(const std::string &recipient_address, const Models::Issue &issue, const CrossConstantsType &constants);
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

#ifndef _WIN32
std::unique_ptr<PreferencesRepository> MakePreferencesRepository(
    const std::filesystem::path &directory,
    const CrossConstantsType &constants
) {
    return std::make_unique<FilePreferencesRepository>(directory / constants.storage.preferences_file);
}
#endif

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

bool ReportIssue(
    [[maybe_unused]] const std::string &recipient, [[maybe_unused]] const Models::Issue &issue,
    [[maybe_unused]] const CrossConstantsType &constants
) {
#ifdef _WIN32
    return ReviewIssue(recipient, issue, constants);
#else
    // FIXME: ###, Implement on .unixLike and remove the corresponding [[maybe_unused]] attributes.
    return false;
#endif
}
}
