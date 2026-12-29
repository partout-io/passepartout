// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "PackageConstants.h"

#include <cstdio>
#include <filesystem>
#include <string_view>
#include <windows.h>
#include <winstring.h>
#include <winrt/Windows.ApplicationModel.Background.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Networking.h>
#include <winrt/Windows.Networking.Sockets.h>
#include <winrt/Windows.Networking.Vpn.h>
#include <winrt/Windows.Storage.h>

namespace {

using namespace winrt;
using namespace winrt::Windows::ApplicationModel::Background;
using namespace winrt::Windows::Networking;
using namespace winrt::Windows::Networking::Vpn;

constexpr std::wstring_view BackgroundTaskClass = Passepartout::PackageConstants::BackgroundTask;

void TraceEntry(const char *event, void *instance) noexcept {
    SYSTEMTIME now{};
    GetLocalTime(&now);
    char line[160];
    const int length = std::snprintf(
        line, sizeof(line), "%04d-%02d-%02d %02d:%02d:%02d.%03d %s entry pid=%lu tid=%lu instance=%p\r\n",
        now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond, now.wMilliseconds,
        event, GetCurrentProcessId(), GetCurrentThreadId(), instance
    );
    if (length <= 0 || static_cast<size_t>(length) >= sizeof(line)) return;
    try {
        const auto path = std::filesystem::path{Windows::Storage::ApplicationData::Current().LocalFolder().Path().c_str()} / L"vpn-entry.log";
        const HANDLE file = CreateFile2(path.c_str(), FILE_APPEND_DATA,
                                        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                        OPEN_ALWAYS, nullptr);
        if (file != INVALID_HANDLE_VALUE) {
            DWORD written = 0;
            const auto ok = WriteFile(file, line, static_cast<DWORD>(length), &written, nullptr);
            CloseHandle(file);
            if (ok && written == static_cast<DWORD>(length)) return;
        }
    } catch (...) {
        // Storage failures must not interrupt VPN callbacks.
    }
    OutputDebugStringA("VPN entry trace write failed\n");
}

struct VpnPlugin : implements<VpnPlugin, IVpnPlugIn> {
    void Connect(VpnChannel const &channel) {
        TraceEntry("VpnPlugin::Connect", this);
        Sockets::DatagramSocket socket;
        channel.AssociateTransport(socket, nullptr);
        socket.ConnectAsync(HostName{L"192.0.2.1"}, L"9").get();

        // Limit the no-op tunnel to one test destination. Never forward packets.
        auto addresses = single_threaded_vector<HostName>();
        addresses.Append(HostName{L"10.77.0.2"});
        auto included = single_threaded_vector<VpnRoute>();
        included.Append(VpnRoute{HostName{L"10.77.0.1"}, 32});
        VpnRouteAssignment routes;
        routes.Ipv4InclusionRoutes(included);
        constexpr uint32_t mtu = 1472;
        channel.StartWithMainTransport(addresses.GetView(), nullptr, VpnInterfaceId{nullptr},
                                       routes, VpnDomainNameAssignment{}, mtu, mtu, false, socket);
        transport = socket;
    }

    void Disconnect(VpnChannel const &channel) {
        TraceEntry("VpnPlugin::Disconnect", this);
        channel.Stop();
        if (transport) transport.Close();
        transport = nullptr;
        TraceEntry("VpnPlugin::Disconnect completed", this);
    }

    void GetKeepAlivePayload(VpnChannel const &, VpnPacketBuffer &packet) {
        packet = nullptr;
    }

    void Encapsulate(VpnChannel const &, VpnPacketBufferList const &, VpnPacketBufferList const &) {}

    void Decapsulate(VpnChannel const &, VpnPacketBuffer const &,
                     VpnPacketBufferList const &, VpnPacketBufferList const &) {}

private:
    Sockets::DatagramSocket transport{nullptr};
};

struct VpnBackgroundTask : implements<VpnBackgroundTask, IBackgroundTask> {
    void Run(IBackgroundTaskInstance const &task) {
        TraceEntry("VpnBackgroundTask::Run", this);
        // The plugin owns the transport until Windows delivers Disconnect.
        static const auto plugin = make<VpnPlugin>();
        VpnChannel::ProcessEventAsync(plugin, task.TriggerDetails());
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
