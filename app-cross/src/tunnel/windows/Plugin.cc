// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include <partout/shared/Log.h>
#include "PackageConstants.h"
#include "../../shared/UnimplementedFeatures.h"
#include "AppConstants.h"
#include "AppPreferences.h"
#include "../../shared/business/strategy/PreferencesRepository.h"
#include "../../shared/context/Storage.h"
#include "../../shared/context/CrossConstants.h"
#include "../../shared/strings/Catalog.h"
#include "../../shared/strings/ErrorKeys.h"

#include <chrono>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include "../../shared/business/strategy/FileProfileRepository.h"
#include <windows.h>
#include <winstring.h>

#include <winrt/Windows.ApplicationModel.Background.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Networking.Vpn.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.System.Threading.h>
#include <winrt/Windows.System.UserProfile.h>
#include <winrt/base.h>

#include <partout/winrt/VpnChannelRuntime.h>

namespace {

constexpr std::wstring_view BackgroundTaskClass = Passepartout::PackageConstants::BackgroundTask;

std::string LocalizeError(const Partout::Models::PartoutErrorPair &error) {
    const auto key = Passepartout::Strings::ConnectionStatusKey(error).value_or(Passepartout::StringKey::ErrorsTunnelGeneric);
    const auto languages = winrt::Windows::System::UserProfile::GlobalizationPreferences::Languages();
    const auto locale = languages.Size() ? winrt::to_string(languages.GetAt(0)) : "en";
    return Passepartout::Strings::LocalizedUTF8(key, locale);
}

class LogFlusher final {
public:
    LogFlusher() = default;
    LogFlusher(const LogFlusher &) = delete;
    LogFlusher &operator=(const LogFlusher &) = delete;

    ~LogFlusher() {
        Stop();
    }

    void Stop() noexcept {
        try {
            if (timer_) timer_.Cancel();
        } catch (...) {}
        timer_ = nullptr;
        Flush();
    }

    void Start() noexcept {
        if (timer_) return;
        try {
            timer_ = winrt::Windows::System::Threading::ThreadPoolTimer::CreatePeriodicTimer(
                [](auto const &) {
                    Flush();
                },
                std::chrono::seconds(1)
            );
        } catch (...) {}
    }

private:
    static void Flush() noexcept {
        try {
            Partout::Log::Flush();
        } catch (...) {}
    }

    winrt::Windows::System::Threading::ThreadPoolTimer timer_{nullptr};
};

struct VpnPlugin : winrt::implements<VpnPlugin, winrt::Windows::Networking::Vpn::IVpnPlugIn> {
    using VpnChannel = winrt::Windows::Networking::Vpn::VpnChannel;
    using VpnPacketBuffer = winrt::Windows::Networking::Vpn::VpnPacketBuffer;
    using VpnPacketBufferList = winrt::Windows::Networking::Vpn::VpnPacketBufferList;
    using Runtime = Partout::WinRT::VpnChannelRuntime;

    VpnPlugin() {
        log_flusher_.Start();
    }

    void Connect(VpnChannel const &channel) {
        runtime_.Connect(channel);
    }

    void Disconnect(VpnChannel const &channel) {
        runtime_.Disconnect(channel);
    }

    void GetKeepAlivePayload(VpnChannel const &, VpnPacketBuffer &packet) {
        packet = nullptr;
    }

    void Encapsulate(VpnChannel const &channel, VpnPacketBufferList const &packets, VpnPacketBufferList const &) {
        runtime_.Encapsulate(channel, packets);
    }

    void Decapsulate(
        VpnChannel const &channel,
        VpnPacketBuffer const &packet,
        VpnPacketBufferList const &,
        VpnPacketBufferList const &
    ) {
        runtime_.Decapsulate(channel, packet);
    }

private:
    static Runtime CreateRuntime() {
        const auto &frontend = Passepartout::CrossConstants;
        const auto &constants = Passepartout::Constants::Load();
        const auto local = Passepartout::DataRoot();
        const auto directory = Passepartout::Profiles::Directory(local, constants);
        const auto &log = constants.log;
        auto options = log.options;
        options.format = log.format.tunnel;
        try {
            Partout::Log::Configure(
                Passepartout::AppLog::File(local, log.filenames.tunnel, frontend),
                options, false
            );
        } catch (...) {
            // An unavailable log file must not prevent VPN startup.
        }
        Partout::Runtime::DaemonOptions daemon_options{};
        daemon_options.starts_immediately = true;
        daemon_options.cancels_unrecoverable = true;
        daemon_options.cache_dir = winrt::to_string(Passepartout::TemporaryDirectory().native());
        daemon_options.crypto = Partout::Runtime::CryptoBackend::Native;
        const auto load_controller_options = [directory] {
            const auto &settings = Passepartout::Constants::Load();
            const auto preferences = Passepartout::MakePreferencesRepository(
                directory, Passepartout::CrossConstants
            )->Fetch();
            auto level = settings.log.options.maxLevel;
            if (preferences.extensiveLogging) level = {Partout::Models::LogLevel::debug};
            try {
                Partout::Log::Update(level, preferences.logsPrivateData);
            } catch (...) {
                // Logging is optional during startup.
            }
            Partout::Models::TunnelControllerOptions controller{};
            if (preferences.dnsFallsBack) controller.dnsFallbackServers = settings.tunnel.dnsFallbackServers;
            return controller;
        };
        const auto load_profile = [directory](const std::string &id) {
            try {
                const auto profile = Passepartout::FileProfileRepository::Fetch(directory, id);
                Partout::Log::AppendInfo(
                    "Loading profile=%.*s", Partout::Log::LogsPrivateData() ? 36 : 8, id.c_str()
                );
                return Passepartout::Profiles::WithoutUnimplementedFeatures(
                    profile, [](const auto &type) {
                        Partout::Log::AppendInfo("Ignoring unimplemented feature: %s", type.c_str());
                    }
                );
            } catch (...) {
                // Parser exceptions may contain credentials.
                throw winrt::hresult_invalid_argument(L"Missing or invalid PartoutProfile configuration.");
            }
        };
        return Runtime(
            std::move(daemon_options), frontend.app.name, load_controller_options,
            load_profile, LocalizeError
        );
    }

    LogFlusher log_flusher_;
    Runtime runtime_ = CreateRuntime();
};

struct VpnBackgroundTask : winrt::implements<VpnBackgroundTask, winrt::Windows::ApplicationModel::Background::IBackgroundTask> {
    void Run(winrt::Windows::ApplicationModel::Background::IBackgroundTaskInstance const &task) {
        try {
            // Route every background activation through the same IVpnPlugIn.
            // Let the VPN platform manage event completion and host suspension.
            static const auto plugin = winrt::make<VpnPlugin>();
            winrt::Windows::Networking::Vpn::VpnChannel::ProcessEventAsync(plugin, task.TriggerDetails());
        } catch (winrt::hresult_error const &error) {
            Partout::Log::AppendInfo("Background task failed: HRESULT=%ld", static_cast<long>(error.code().value));
            throw;
        } catch (...) {
            Partout::Log::AppendInfo("Background task failed with an unknown exception");
            throw;
        }
    }
};

struct VpnBackgroundTaskFactory : winrt::implements<VpnBackgroundTaskFactory, winrt::Windows::Foundation::IActivationFactory> {
    winrt::Windows::Foundation::IInspectable ActivateInstance() {
        return winrt::make<VpnBackgroundTask>();
    }
};

} // namespace

extern "C" HRESULT __stdcall DllGetActivationFactory(HSTRING class_id, void **factory) noexcept {
    if (!factory) return E_POINTER;
    *factory = nullptr;
    if (!class_id) return E_INVALIDARG;

    uint32_t length = 0;
    const wchar_t *raw = WindowsGetStringRawBuffer(class_id, &length);
    if (std::wstring_view{raw, length} != BackgroundTaskClass) {
        return CLASS_E_CLASSNOTAVAILABLE;
    }

    try {
        auto value = winrt::make<VpnBackgroundTaskFactory>();
        *factory = winrt::detach_abi(value);
        return S_OK;
    } catch (...) {
        return winrt::to_hresult();
    }
}

extern "C" HRESULT __stdcall DllCanUnloadNow() {
    return S_FALSE;
}
