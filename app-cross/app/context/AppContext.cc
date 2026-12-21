// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "../business/extensions/AppConstantsExtensions.h"
#include "AppContext.h"
#include "AppLog.h"
#include "../business/strategy/GitHubReleaseStrategy.h"
#include "../business/strategy/GitHubConfigStrategy.h"
#include "../business/strategy/PartoutWireGuardKeyGenerator.h"
#include "ContextExtensions.h"
#include "../business/managers/ProfileManager.h"
#include "../../shared/business/strategy/FileProfileRepository.h"
#include "SettingsResources.h"
#include "../../shared/business/extensions/Models+Business.h"
#include <partout/Runtime.h>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#include <appmodel.h>
#include <roapi.h>
#include <winrt/Windows.Storage.h>
#endif

using Passepartout::AppContext;

static std::filesystem::path ProfileRoot(const std::filesystem::path &data_root) {
#ifdef _WIN32
    // The packaged VPN plugin reads profiles from the app's local folder.
    UINT32 length = 0;
    if (GetCurrentPackageFullName(&length, nullptr) != APPMODEL_ERROR_NO_PACKAGE) {
        const auto result = RoInitialize(RO_INIT_SINGLETHREADED);
        if (result != RPC_E_CHANGED_MODE) winrt::check_hresult(result);
        struct ApartmentScope final {
            HRESULT result;
            ~ApartmentScope() {
                if (SUCCEEDED(result)) RoUninitialize();
            }
        } scope{result};
        return winrt::Windows::Storage::ApplicationData::Current().LocalFolder().Path().c_str();
    }
#endif
    return data_root;
}

AppContext::AppContext(
    const std::filesystem::path &data_root,
    Models::AppConstants app_constants,
    CrossConstantsType frontend_constants,
    bool demo
) :
    constants(std::move(app_constants)),
    cross_constants(std::move(frontend_constants)),
    wireguard_keygen(std::make_unique<PartoutWireGuardKeyGenerator>()),
    profile_manager_(
        std::make_unique<FileProfileRepository>(Profiles::Directory(ProfileRoot(data_root), constants)),
        ImportProfile
    ),
    preferences_store_(std::make_shared<PreferencesStore>(
        MakePreferencesRepository(Profiles::Directory(data_root, constants), cross_constants)
    )),
    profiles(executor_, profile_manager_),
    tunnel(executor_, MakeTunnel(demo, cross_constants), profile_manager_),
    preferences(
        preferences_store_,
        [this] {
            const auto state = tunnel.Snapshot();
            const auto profile_state = profiles.Snapshot();
            return profile_state.loaded && !state.busy && !profile_state.busy && !state.pending_profile && state.available &&
                state.errors.unobservable_profiles.empty() && std::all_of(
                    state.tunnels.begin(), state.tunnels.end(),
                    [](const auto &info) {
                        return !info.isEnabled && info.status.value == Status::disconnected;
                    }
                );
        },
        [tunnel_log = AppLog::TunnelFile(data_root, constants.log.filenames.tunnel)] {
            Partout::Log::Reset(tunnel_log);
        }
    ),
    config(
        std::make_unique<ConfigManager>(
            std::make_unique<GitHubConfigStrategy>(
                MakeHttpClient(constants),
                Constants::ConfigURL(constants.websites),
                Constants::ConfigTTL(constants.websites)
            ),
            cross_constants.app.build_number,
            ApplicationPlatform()
        )
    ),
    version([this] {
        const auto snapshot = preferences.Snapshot();
        return std::make_unique<VersionChecker>(
            cross_constants.app.version_number,
            std::make_unique<GitHubReleaseStrategy>(
                MakeHttpClient(constants),
                constants.github.latestReleaseURL,
                [github = constants.github](const std::string &build) {
                    return Constants::ChangelogURL(github, build);
                }
            ),
            // FIXME: ### Set a platform download URL when available to show the Update button.
            std::string(),
            static_cast<std::int64_t>(constants.url.versionRateLimit),
            snapshot.lastCheckedVersionTimestamp,
            snapshot.lastCheckedVersion,
            [store = preferences_store_](auto timestamp, auto latest) {
                store->Update([&](auto &value) {
                    value.lastCheckedVersionTimestamp = timestamp;
                    value.lastCheckedVersion = std::move(latest);
                });
            }
        );
    }()),
    credits(CreditsResource, MakeHttpClient(constants), ApplicationPlatform()),
    diagnostics([recipient = Constants::BetaEmail(constants.emails)](const Models::Issue &issue) {
        return ReportIssue(recipient, issue);
    }, AppLog::TunnelFile(data_root, constants.log.filenames.tunnel)) {
    try {
        const auto log_level = [default_level = constants.log.options.maxLevel](const auto &value) {
            return value.extensiveLogging ? Partout::Models::LogLevel{Partout::Models::LogLevel::debug} : default_level;
        };
        const auto snapshot = preferences.Snapshot();
        auto log_options = constants.log.options;
        log_options.format = constants.log.format.app;
        log_options.maxLevel = log_level(snapshot);
        AppLog::Configure(
            AppLog::File(data_root, constants.log.filenames.app),
            log_options, snapshot.logsPrivateData
        );
        preferences.OnChange([log_level](const auto &value) {
            AppLog::Update(log_level(value), value.logsPrivateData);
        });
        tunnel.Refresh();
        profiles.Load();
        config.Refresh();
        AppLog::Append(
            AppLog::Level::info,
            AppLog::Category::core,
            demo ? "Application mode: demo (FakeTunnel)" : "Application mode: normal (Partout::Tunnel)"
        );
    } catch (...) {
        executor_.RequestStop();
        profiles.Cancel();
        tunnel.Cancel();
        executor_.Join();
        throw;
    }
}

AppContext::~AppContext() {
    executor_.RequestStop();
    profiles.Cancel();
    tunnel.Cancel();
    executor_.Join();
    AppLog::Flush();
}
