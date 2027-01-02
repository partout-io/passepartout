// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "PackageConstants.h"
#include "../shared/ProfileConfiguration.h"
#include "UnimplementedFeatures.h"
#include <partout/models/TaggedProfile.h>
#include <partout/shared/Json.h>
#include <partout/shared/Log.h>
#include <partout/shared/PartoutError.h>

#include <chrono>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>

#include <windows.h>
#include <winstring.h>

#include <winrt/Windows.ApplicationModel.Background.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Networking.Vpn.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.System.Threading.h>
#include <winrt/base.h>

#include <partout/winrt/VpnChannelRuntime.h>

namespace {

using winrt::Windows::Storage::ApplicationData;

constexpr bool StartsImmediately = true;
constexpr bool CancelsUnrecoverable = true;
constexpr auto CryptoBackend = Partout::Runtime::CryptoBackend::Native;

constexpr int ProfileIdLength = 36;
constexpr int ShortProfileIdLength = 8;

constexpr char LogFileName[] = "tunnel.txt";
constexpr char LogFormat[] = "%t - %c %m";
constexpr int MaxLogBytes = 500000;
constexpr int MaxLogAgeSeconds = 86400;
constexpr auto LogFlushInterval = std::chrono::seconds(1);
constexpr auto DefaultLogLevel = Partout::Models::LogLevel::info;
constexpr auto ExtensiveLogLevel = Partout::Models::LogLevel::debug;

constexpr wchar_t PreferencesKey[] = L"AppPreferences";
constexpr char EmptyPreferences[] = "{}";
constexpr char ExtensiveLoggingKey[] = "extensiveLogging";
constexpr char LogsPrivateDataKey[] = "logsPrivateData";
constexpr char DnsFallsBackKey[] = "dnsFallsBack";
constexpr bool DefaultExtensiveLogging = false;
constexpr bool DefaultLogsPrivateData = false;
constexpr bool DefaultDnsFallsBack = true;
constexpr char PrimaryFallbackDns[] = "1.1.1.1";
constexpr char SecondaryFallbackDns[] = "1.0.0.1";

constexpr char LoadingProfileFormat[] = "Loading profile=%.*s";
constexpr char IgnoredFeatureFormat[] = "Ignoring unimplemented feature: %s";
constexpr char BackgroundTaskErrorFormat[] = "Background task failed: HRESULT=%ld";
constexpr char UnknownBackgroundTaskError[] = "Background task failed with an unknown exception";

Partout::Models::TaggedProfile DecodeProfile(const winrt::hstring &configuration) try {
    const auto text = Passepartout::ProfileConfiguration::Decode(configuration);
    auto profile = Partout::Models::TaggedProfile::FromJson(Partout::Json::Parse(text));
    profile.Validate();
    if (profile.id.size() != ProfileIdLength || profile.id.find('\0') != std::string::npos ||
        profile.name.empty() || profile.name.find('\0') != std::string::npos) {
        throw winrt::hresult_invalid_argument();
    }
    const auto guid = L"{" + winrt::to_hstring(profile.id) + L"}";
    GUID parsed{};
    winrt::check_hresult(CLSIDFromString(guid.c_str(), &parsed));
    return profile;
} catch (...) {
    // Do not retain parser exceptions that may contain credentials.
    throw Partout::PartoutError({Partout::Models::PartoutErrorCode::decoding});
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
                LogFlushInterval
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
        const auto data = ApplicationData::Current();
        const std::filesystem::path local{data.LocalFolder().Path().c_str()};
        auto options = Partout::Log::DefaultOptions();
        options.format = LogFormat;
        options.maxLevel = {DefaultLogLevel};
        options.maxSize = MaxLogBytes;
        options.maxAge = MaxLogAgeSeconds;
        try {
            const auto log = local / Passepartout::PackageConstants::LogsDirectory / LogFileName;
            Partout::Log::Configure(log, options, DefaultLogsPrivateData);
        } catch (...) {
            // An unavailable log file must not prevent VPN startup.
        }
        Partout::Runtime::DaemonOptions daemon_options{};
        daemon_options.starts_immediately = StartsImmediately;
        daemon_options.cancels_unrecoverable = CancelsUnrecoverable;
        daemon_options.cache_dir = winrt::to_string(data.TemporaryFolder().Path());
        daemon_options.crypto = CryptoBackend;
        const auto load_controller_options = [default_level = options.maxLevel] {
            const auto values = ApplicationData::Current().LocalSettings().Values();
            auto preferences = Partout::Json::Parse(EmptyPreferences);
            if (const auto encoded = values.TryLookup(PreferencesKey)) {
                preferences = Partout::Json::Parse(winrt::to_string(winrt::unbox_value<winrt::hstring>(encoded)));
            }
            auto level = default_level;
            if (preferences.Value(ExtensiveLoggingKey, DefaultExtensiveLogging)) level = {ExtensiveLogLevel};
            const bool private_data = preferences.Value(LogsPrivateDataKey, DefaultLogsPrivateData);
            try {
                Partout::Log::Update(level, private_data);
            } catch (...) {
                // Logging is optional during startup.
            }
            Partout::Models::TunnelControllerOptions controller{};
            if (preferences.Value(DnsFallsBackKey, DefaultDnsFallsBack)) {
                controller.dnsFallbackServers = {PrimaryFallbackDns, SecondaryFallbackDns};
            }
            return controller;
        };
        const auto decode_profile = [](const VpnChannel &channel) {
            const auto profile = DecodeProfile(channel.Configuration().CustomField());
            Partout::Log::AppendInfo(
                LoadingProfileFormat,
                ProfileIdLength,
                profile.id.c_str()
            );
            return Passepartout::Profiles::WithoutUnimplementedFeatures(
                profile, [](const auto &type) {
                    Partout::Log::AppendInfo(IgnoredFeatureFormat, type.c_str());
                }
            );
        };
        return Runtime(
            std::move(daemon_options), Passepartout::PackageConstants::AppName, load_controller_options,
            decode_profile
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
            Partout::Log::AppendInfo(BackgroundTaskErrorFormat, static_cast<long>(error.code().value));
            throw;
        } catch (...) {
            Partout::Log::AppendInfo(UnknownBackgroundTaskError);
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
    if (std::wstring_view{raw, length} != Passepartout::PackageConstants::BackgroundTask) {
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
