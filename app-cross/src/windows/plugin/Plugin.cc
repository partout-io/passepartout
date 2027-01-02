// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "PackageConstants.h"
#include "AppConstantsResource.h"
#include "UnimplementedFeatures.h"
#include <partout/shared/Json.h>
#include <partout/shared/Log.h>

#include <chrono>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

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

constexpr std::wstring_view BackgroundTaskClass = Passepartout::PackageConstants::BackgroundTask;

using winrt::Windows::Storage::ApplicationData;

// The WinRT runtime supplies the selected profile ID. Read only its object,
// without opening the desktop repository or loading its index.
Partout::Models::TaggedProfile ReadProfile(const std::filesystem::path &directory, const std::string &id) {
    if (id.size() != 36 || id.find('\0') != std::string::npos) throw winrt::hresult_invalid_argument();
    const auto guid = L"{" + winrt::to_hstring(id) + L"}";
    GUID parsed{};
    winrt::check_hresult(CLSIDFromString(guid.c_str(), &parsed));

    const auto path = directory / "objects" / (id + ".json");
    CREATEFILE2_EXTENDED_PARAMETERS params{};
    params.dwSize = sizeof(params);
    params.dwFileFlags = FILE_FLAG_OPEN_REPARSE_POINT;
    winrt::file_handle file{CreateFile2(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                                       OPEN_EXISTING, &params)};
    if (!file) winrt::throw_last_error();
    FILE_ATTRIBUTE_TAG_INFO info{};
    winrt::check_bool(GetFileInformationByHandleEx(file.get(), FileAttributeTagInfo, &info, sizeof(info)));
    if (info.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) throw winrt::hresult_invalid_argument();

    constexpr size_t MaxProfileBytes = 1024 * 1024;
    std::string text;
    char buffer[8192];
    DWORD count = 0;
    for (;;) {
        winrt::check_bool(ReadFile(file.get(), buffer, sizeof(buffer), &count, nullptr));
        if (!count) break;
        if (count > MaxProfileBytes - text.size()) throw winrt::hresult_invalid_argument();
        text.append(buffer, count);
    }
    if (text.find('\0') != std::string::npos) throw winrt::hresult_invalid_argument();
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
        const auto constants = Partout::Json::Parse(Passepartout::AppConstantsResource);
        const auto data = ApplicationData::Current();
        const std::filesystem::path local{data.LocalFolder().Path().c_str()};
        const auto directory = local / constants.At("containers").At("local").Get<std::string>();
        const auto log = constants.At("log");
        auto options = Partout::Models::LogOptions::FromJson(log.At("options"));
        options.format = log.At("format").At("tunnel").Get<std::string>();
        try {
            const auto filename = log.At("filenames").At("tunnel").Get<std::string>();
            Partout::Log::Configure(local / Passepartout::PackageConstants::LogsDirectory / filename, options, false);
        } catch (...) {
            // An unavailable log file must not prevent VPN startup.
        }
        Partout::Runtime::DaemonOptions daemon_options{};
        daemon_options.starts_immediately = true;
        daemon_options.cancels_unrecoverable = true;
        daemon_options.cache_dir = winrt::to_string(data.TemporaryFolder().Path());
        daemon_options.crypto = Partout::Runtime::CryptoBackend::Native;
        const auto servers = constants.At("tunnel").At("dnsFallbackServers").Get<std::vector<std::string>>();
        const auto load_controller_options = [servers, default_level = options.maxLevel] {
            const auto values = ApplicationData::Current().LocalSettings().Values();
            const auto &key = Passepartout::PackageConstants::PreferencesKey;
            auto preferences = Partout::Json::Parse("{}");
            if (const auto encoded = values.TryLookup(key)) {
                preferences = Partout::Json::Parse(winrt::to_string(winrt::unbox_value<winrt::hstring>(encoded)));
            }
            auto level = default_level;
            if (preferences.Value("extensiveLogging", false)) level = {Partout::Models::LogLevel::debug};
            const bool private_data = preferences.Value("logsPrivateData", false);
            try {
                Partout::Log::Update(level, private_data);
            } catch (...) {
                // Logging is optional during startup.
            }
            Partout::Models::TunnelControllerOptions controller{};
            if (preferences.Value("dnsFallsBack", true)) controller.dnsFallbackServers = servers;
            return controller;
        };
        const auto load_profile = [directory](const std::string &id) {
            try {
                const auto profile = ReadProfile(directory, id);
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
