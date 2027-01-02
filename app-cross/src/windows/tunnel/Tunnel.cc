// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "PackageConstants.h"
#include "UnimplementedFeatures.h"
#include <partout/shared/Json.h>
#include <partout/shared/Log.h>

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

constexpr char ProfilesDirectory[] = "Local";
constexpr size_t MaxProfileBytes = 1024 * 1024;
constexpr char ProfileObjectsDirectory[] = "objects";
constexpr char ProfileExtension[] = ".json";
constexpr int ProfileIdLength = 36;
constexpr int ShortProfileIdLength = 8;
constexpr size_t ProfileReadBufferSize = 8192;
constexpr wchar_t GuidPrefix[] = L"{";
constexpr wchar_t GuidSuffix[] = L"}";
constexpr char NullCharacter = '\0';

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
constexpr wchar_t InvalidProfileMessage[] = L"Missing or invalid PartoutProfile configuration.";
constexpr char BackgroundTaskErrorFormat[] = "Background task failed: HRESULT=%ld";
constexpr char UnknownBackgroundTaskError[] = "Background task failed with an unknown exception";

// The WinRT runtime supplies the selected profile ID. Read only its object,
// without opening the desktop repository or loading its index.
Partout::Models::TaggedProfile ReadProfile(const std::filesystem::path &directory, const std::string &id) {
    if (id.size() != ProfileIdLength || id.find(NullCharacter) != std::string::npos) {
        throw winrt::hresult_invalid_argument();
    }
    const auto guid = GuidPrefix + winrt::to_hstring(id) + GuidSuffix;
    GUID parsed{};
    winrt::check_hresult(CLSIDFromString(guid.c_str(), &parsed));

    const auto path = directory / ProfileObjectsDirectory / (id + ProfileExtension);
    CREATEFILE2_EXTENDED_PARAMETERS params{};
    params.dwSize = sizeof(params);
    params.dwFileFlags = FILE_FLAG_OPEN_REPARSE_POINT;
    winrt::file_handle file{CreateFile2(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                                       OPEN_EXISTING, &params)};
    if (!file) winrt::throw_last_error();
    FILE_ATTRIBUTE_TAG_INFO info{};
    winrt::check_bool(GetFileInformationByHandleEx(file.get(), FileAttributeTagInfo, &info, sizeof(info)));
    if (info.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) throw winrt::hresult_invalid_argument();

    std::string text;
    char buffer[ProfileReadBufferSize];
    DWORD count = 0;
    for (;;) {
        winrt::check_bool(ReadFile(file.get(), buffer, sizeof(buffer), &count, nullptr));
        if (!count) break;
        if (count > MaxProfileBytes - text.size()) throw winrt::hresult_invalid_argument();
        text.append(buffer, count);
    }
    if (text.find(NullCharacter) != std::string::npos) throw winrt::hresult_invalid_argument();
    auto profile = Partout::Models::TaggedProfile::FromJson(Partout::Json::Parse(text));
    if (profile.id != id || profile.name.empty()) throw winrt::hresult_invalid_argument();
    return profile;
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
        const auto directory = local / ProfilesDirectory;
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
        const auto load_profile = [directory](const std::string &id) {
            try {
                const auto profile = ReadProfile(directory, id);
                Partout::Log::AppendInfo(
                    LoadingProfileFormat,
                    Partout::Log::LogsPrivateData() ? ProfileIdLength : ShortProfileIdLength,
                    id.c_str()
                );
                return Passepartout::Profiles::WithoutUnimplementedFeatures(
                    profile, [](const auto &type) {
                        Partout::Log::AppendInfo(IgnoredFeatureFormat, type.c_str());
                    }
                );
            } catch (...) {
                // Parser exceptions may contain credentials.
                throw winrt::hresult_invalid_argument(InvalidProfileMessage);
            }
        };
        return Runtime(
            std::move(daemon_options), Passepartout::PackageConstants::AppName, load_controller_options,
            load_profile, nullptr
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
