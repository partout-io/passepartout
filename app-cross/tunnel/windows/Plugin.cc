// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include <partout/Log.h>
#include "PackageConstants.h"
#include "../UnimplementedFeatures.h"
#include "TunnelDefaults.h"
#include "AppPreferences.h"
#include "AppConstants_log.h"
#include <partout/Json.h>
#include "../../app/context/CrossConstants.h"
#include "../../app/strings/Catalog.h"
#include "../../app/strings/ErrorKeys.h"

#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>

#include <windows.h>
#include <winstring.h>

#include <winrt/Windows.ApplicationModel.Background.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Data.Xml.Dom.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Networking.Vpn.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.System.Threading.h>
#include <winrt/Windows.System.UserProfile.h>
#include <winrt/base.h>

#include <partout/tunnel/TunnelEnvironmentReader.h>
#include <partout/winrt/VpnChannelRuntime.h>

namespace {

constexpr std::wstring_view BackgroundTaskClass = Passepartout::PackageConstants::BackgroundTask;

std::string LocalizeError(const Partout::Models::PartoutErrorPair &error) {
    const auto key = Passepartout::Strings::ConnectionStatusKey(error).value_or(Passepartout::StringKey::ErrorsTunnelGeneric);
    const auto languages = winrt::Windows::System::UserProfile::GlobalizationPreferences::Languages();
    const auto locale = languages.Size() ? winrt::to_string(languages.GetAt(0)) : "en";
    return Passepartout::Strings::LocalizedUTF8(key, locale);
}

void ClearPreviousEnvironments(const winrt::Windows::Storage::ApplicationDataContainer &settings) noexcept {
    using Reader = Partout::TunnelEnvironmentReader;
    try {
        const auto prefix = Passepartout::CrossConstants.app.name + ".";
        const auto error_key = winrt::to_hstring(Reader::LastErrorCodeKey);
        const auto status_key = winrt::to_hstring(Reader::ConnectionStatusKey);
        for (const auto &entry : settings.Containers()) {
            if (!winrt::to_string(entry.Key()).starts_with(prefix)) continue;
            try {
                const auto values = entry.Value().Values();
                if (values.HasKey(error_key)) values.Remove(error_key);
                // Preserve live or unrecognized environments. The plugin stores JSON strings.
                if (!values.HasKey(status_key)) continue;
                const auto status = winrt::unbox_value<winrt::hstring>(values.Lookup(status_key));
                if (status == LR"("disconnected")") values.Clear();
            } catch (...) {
                Partout::Log::AppendError("Unable to clear a previous tunnel environment");
            }
        }
    } catch (...) {
        Partout::Log::AppendError("Unable to enumerate tunnel environments");
    }
}

void LogPartoutModulePath() noexcept {
    try {
        // Inspect the loaded module without loading another copy or changing
        // its reference count.
        const auto module = GetModuleHandleW(L"partout.dll");
        if (!module) {
            const auto error = GetLastError();
            Partout::Log::AppendInfo("Loaded partout.dll path unavailable: GetModuleHandleW error %lu", error);
            return;
        }
        std::wstring path(32768, L'\0');
        const auto length =
            GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size()));
        if (length == 0 || length >= path.size()) {
            const auto error = length == 0 ? GetLastError() : ERROR_INSUFFICIENT_BUFFER;
            Partout::Log::AppendInfo("Loaded partout.dll path unavailable: GetModuleFileNameW error %lu", error);
            return;
        }
        path.resize(length);
        Partout::Log::AppendInfo("Loaded partout.dll: %s", winrt::to_string(path).c_str());
    } catch (...) {
        Partout::Log::AppendInfo("Loaded partout.dll path unavailable: unexpected exception");
    }
}

// CustomField is the per-connection CustomConfiguration XML supplied by Windows.
// Never fall back to a bundled profile or a process-wide test configuration.
std::string ReadProfile(winrt::Windows::Networking::Vpn::VpnChannel const &channel) {
    const char *stage = "reading Windows custom configuration";
    try {
        const auto configuration = channel.Configuration().CustomField();
        if (configuration.empty() || configuration.size() > 1024 * 1024) {
            throw winrt::hresult_invalid_argument();
        }
        using namespace winrt::Windows::Data::Xml::Dom;
        const XmlLoadSettings settings;
        settings.ProhibitDtd(true);
        settings.ResolveExternals(false);
        settings.MaxElementDepth(8);
        const XmlDocument document;
        stage = "parsing custom configuration XML";
        document.LoadXml(configuration, settings);
        stage = "validating PartoutProfile XML";
        const auto root = document.DocumentElement();
        if (!root || root.TagName() != L"PartoutProfile" ||
            root.GetAttribute(L"version") != L"1") {
            throw winrt::hresult_invalid_argument();
        }
        std::wstring json;
        bool has_connection_details = false;
        for (const auto &node : root.ChildNodes()) {
            if (node.NodeType() == NodeType::TextNode ||
                node.NodeType() == NodeType::DataSectionNode) {
                json += node.InnerText();
            } else if (node.NodeType() == NodeType::ElementNode &&
                       node.NodeName() == L"ConnectionDetails" && !has_connection_details) {
                // Windows inserts connection metadata before our profile text.
                // Its inner text must never become part of the JSON payload.
                has_connection_details = true;
            } else {
                throw winrt::hresult_invalid_argument();
            }
        }
        if (json.empty() || std::wstring_view{json}.find(L'\0') != std::wstring_view::npos) {
            throw winrt::hresult_invalid_argument();
        }
        // Check syntax here; Partout validates the profile schema when connecting.
        stage = "parsing profile JSON";
        winrt::Windows::Data::Json::JsonObject::Parse(winrt::hstring{json});
        return winrt::to_string(json);
    } catch (...) {
        Partout::Log::AppendInfo("Profile rejected while %s; HRESULT=%ld",
            stage, static_cast<long>(winrt::to_hresult().value)
        );
        // Parser exceptions can include profile contents. Expose only a fixed message.
        throw winrt::hresult_invalid_argument(L"Missing or invalid PartoutProfile configuration.");
    }
}


// The native daemon is process-wide. The lease survives every borrowed callback
// and is released only after runtime teardown, including failed/canceled startup.
std::atomic_bool channel_owned{false};
struct ChannelLease {
    ChannelLease() {
        if (channel_owned.exchange(true)) throw winrt::hresult_illegal_method_call(L"A VPN channel is already active.");
    }

    ~ChannelLease() {
        channel_owned.store(false);
    }
};
struct LogFlusher final {
    winrt::Windows::System::Threading::ThreadPoolTimer timer{nullptr};

    void Start() noexcept {
        try {
            timer = winrt::Windows::System::Threading::ThreadPoolTimer::CreatePeriodicTimer(
                [](auto const &) { Flush(); }, std::chrono::seconds(1)
            );
        } catch (...) {}
    }

    ~LogFlusher() {
        try {
            if (timer) timer.Cancel();
        } catch (...) {}
        Flush();
    }

    static void Flush() noexcept {
        try {
            Partout::Log::Flush();
        } catch (...) {}
    }
};

struct ChannelSession {
    ChannelLease lease;
    winrt::Windows::Networking::Vpn::VpnChannel channel;
    // Guarded by VpnPlugin's ownership mutex. Startup owns teardown until it
    // explicitly hands the session over to Disconnect.
    bool starting = true;
    std::atomic_bool canceled{false};
    LogFlusher log_flusher;
    std::unique_ptr<Partout::VpnChannelRuntime> runtime;

    explicit ChannelSession(winrt::Windows::Networking::Vpn::VpnChannel const &value) : channel(value) {
        const auto settings = winrt::Windows::Storage::ApplicationData::Current().LocalSettings();
        ClearPreviousEnvironments(settings);
        const auto values = settings.Values();
        // Before the first app preference write, use the tunnel's default behavior.
        Passepartout::Models::AppPreferences preferences{};
        preferences.dnsFallsBack = true;
        const auto &preferences_key = Passepartout::CrossConstants.storage.preferences_key;
        if (values.HasKey(preferences_key)) {
            const auto encoded_preferences = winrt::unbox_value<winrt::hstring>(values.Lookup(preferences_key));
            preferences = Passepartout::Models::AppPreferences::FromJson(
                Partout::Json::Parse(winrt::to_string(encoded_preferences))
            );
        }
        const auto log_settings = Passepartout::Models::AppConstants_log::FromJson(
            Partout::Json::Parse(Passepartout::TunnelLogSettings));
        auto log_options = log_settings.options;
        log_options.format = log_settings.format.tunnel;
        if (preferences.extensiveLogging) log_options.maxLevel = {Partout::Models::LogLevel::debug};
        const auto local = std::filesystem::path(winrt::Windows::Storage::ApplicationData::Current().LocalFolder().Path().c_str());
        try {
            Partout::Log::Configure(local / "logs" / log_settings.filenames.tunnel, log_options, preferences.logsPrivateData);
        } catch (...) {
            // File logging must not prevent the tunnel from starting.
        }
        log_flusher.Start();
        LogPartoutModulePath();
        Partout::Log::AppendInfo("VPN connect requested");
        const auto profile = Passepartout::Profiles::WithoutUnimplementedFeatures(
            Partout::Models::TaggedProfile::FromJson(Partout::Json::Parse(ReadProfile(channel))),
            [](const auto &type) {
                Partout::Log::AppendInfo("Ignoring unimplemented feature: %s", type.c_str());
            }
        ).ToJson().Encode();
        const auto temporary = winrt::to_string(winrt::Windows::Storage::ApplicationData::Current().TemporaryFolder().Path());
        Partout::Runtime::DaemonOptions options{};
        options.cache_dir = temporary;
        options.starts_immediately = true;
        options.crypto = Partout::Runtime::CryptoBackend::Native;
        Partout::Models::TunnelControllerOptions controller_options{};
        if (preferences.dnsFallsBack) {
            for (const auto &server : Partout::Json::Parse(Passepartout::DNSFallbackServers).Elements()) {
                controller_options.dnsFallbackServers.push_back(server.Get<std::string>());
            }
        }
        runtime = std::make_unique<Partout::VpnChannelRuntime>(
            channel, profile, options, Passepartout::CrossConstants.app.name,
            std::move(controller_options), LocalizeError
        );
    }

    void Cancel() noexcept {
        canceled.store(true);
        if (starting) runtime->Cancel();
    }
};

struct VpnPlugin : winrt::implements<VpnPlugin, winrt::Windows::Networking::Vpn::IVpnPlugIn> {
    void Connect(winrt::Windows::Networking::Vpn::VpnChannel const &channel) {
        std::shared_ptr<ChannelSession> session;
        {
            std::scoped_lock lock(mutex_);
            if (session_) throw winrt::hresult_illegal_method_call(L"A VPN channel is already active.");
            session = std::make_shared<ChannelSession>(channel);
            session_ = session;
        }
        // No ownership mutex is held through startup or native callbacks.
        try {
            session->runtime->Connect(channel);
            bool stop = false;
            {
                std::scoped_lock lock(mutex_);
                session->starting = false;
                stop = session->canceled.load();
                if (stop && session_ == session) session_.reset();
            }
            if (stop) session->runtime->Disconnect(channel);
        } catch (...) {
            std::scoped_lock lock(mutex_);
            if (session_ == session) session_.reset();
            throw;
        }
    }

    void Disconnect(winrt::Windows::Networking::Vpn::VpnChannel const &channel) {
        std::shared_ptr<ChannelSession> session;
        bool stop = false;
        {
            std::scoped_lock lock(mutex_);
            if (!session_ || session_->channel != channel) return;
            session = std::move(session_);
            session->Cancel();
            stop = !session->starting;
        }
        // Startup owns teardown while connecting. Never wait on a reentrant
        // callback from Connect/Stop; the last borrowed session releases it.
        if (stop) session->runtime->Disconnect(channel);
    }

    void GetKeepAlivePayload(winrt::Windows::Networking::Vpn::VpnChannel const &channel, winrt::Windows::Networking::Vpn::VpnPacketBuffer &packet) {
        const auto session = Borrow(channel);
        if (!session) {
            packet = nullptr;
            return;
        }
        session->runtime->GetKeepAlivePayload(channel, packet);
    }

    void Encapsulate(winrt::Windows::Networking::Vpn::VpnChannel const &channel, winrt::Windows::Networking::Vpn::VpnPacketBufferList const &packets,
                     winrt::Windows::Networking::Vpn::VpnPacketBufferList const &encapsulated) {
        const auto session = Borrow(channel);
        if (session) session->runtime->Encapsulate(channel, packets, encapsulated);
    }

    void Decapsulate(winrt::Windows::Networking::Vpn::VpnChannel const &channel, winrt::Windows::Networking::Vpn::VpnPacketBuffer const &packet,
                     winrt::Windows::Networking::Vpn::VpnPacketBufferList const &decapsulated, winrt::Windows::Networking::Vpn::VpnPacketBufferList const &control) {
        const auto session = Borrow(channel);
        if (session) session->runtime->Decapsulate(channel, packet, decapsulated, control);
    }

private:
    std::shared_ptr<ChannelSession> Borrow(winrt::Windows::Networking::Vpn::VpnChannel const &channel) {
        std::scoped_lock lock(mutex_);
        const auto &session = session_;
        return session && session->channel == channel && !session->canceled.load() ? session : nullptr;
    }
    std::mutex mutex_;
    std::shared_ptr<ChannelSession> session_;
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

using namespace winrt;
using namespace winrt::Windows::ApplicationModel::Background;
using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::Networking::Vpn;
using namespace winrt::Windows::Storage;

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
