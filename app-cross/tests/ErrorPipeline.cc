// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "ErrorPipeline.h"
#include "ObservableFixture.h"
#include "TestLog.h"
#include "../src/app/ui/app/ProfileListView.h"
#include "../src/app/ui/extensions/StateObserver.h"
#include "../src/app/ui/platform/Presentation.h"
#include "../src/app/ui/extensions/Models+UI.h"
#include <partout/shared/Runtime.h>
#include <wx/modalhook.h>
#include <chrono>
#include <thread>
#include <stdexcept>
#include <system_error>

namespace {
void Require(bool condition, const char *message) {
    if (!condition) throw std::runtime_error(message);
}

class Repository final : public Passepartout::ProfileRepository {
public:
    std::vector<Passepartout::Profile> profiles;
    std::vector<Passepartout::Profile> Fetch() override {
        return profiles;
    }

    void Save(const Passepartout::Profile &) override {}

    void Remove(const std::string &) override {}
};

class ErrorTunnel final : public Passepartout::Tests::TestTunnel {
public:
    std::function<void()> failure = [] {};
    std::vector<Partout::Models::TunnelSnapshot> snapshots;
    using Values = std::map<std::string, std::string>;
    std::shared_ptr<std::map<std::string, Values>> stores = std::make_shared<std::map<std::string, Values>>();
    Values &values = (*stores)["vpn"];
    std::vector<Partout::Models::TunnelSnapshot> Snapshots() const {
        auto result = snapshots;
        for (auto &snapshot : result) {
            snapshot.environment = Environment(snapshot.id)->SnapshotEnvironment(snapshot.status);
        }
        return result;
    }

    std::optional<Partout::TunnelEnvironment> Environment(const std::string &id) const override {
        return Partout::TunnelEnvironment(
            [stores = stores, id](const std::string &key) -> std::optional<std::string> {
                const auto &store = (*stores)[id];
                const auto it = store.find(key);
                if (it == store.end()) return {};
                return it->second;
            },
            [stores = stores, id](const std::string &key) {
                (*stores)[id].erase(key);
                return true;
            }
        );
    }

    std::map<std::string, Partout::TunnelEnvironment> AllEnvironments() const override {
        std::map<std::string, Partout::TunnelEnvironment> result;
        for (const auto &snapshot : snapshots) result.emplace(snapshot.id, *Environment(snapshot.id));
        return result;
    }

    bool reject_registration = false;
    std::function<void()> before_registration;

    void Connect(const Passepartout::Profile &profile, std::optional<Partout::TunnelCredentials>) override {
        for (const auto &[id, environment] : AllEnvironments()) {
            environment.RemoveEnvironmentValue(Partout::TunnelEnvironment::LastErrorCodeKey);
        }
        try {
            if (before_registration) before_registration();
            if (reject_registration) throw Partout::PartoutError({Partout::Models::PartoutErrorCode::conflict});
            // The plugin resets only the environment of the profile being started.
            (*stores)[profile.id].clear();
            failure();
        } catch (...) {
            Publish();
            throw;
        }
        Publish();
    }

    void Publish() override {
        handler(Observation{Snapshots()});
    }

    void Disconnect(const std::string &) override try {
        failure();
    } catch (...) {
        throw Partout::PartoutError::FromCurrentException();
    }
};

class Dispatcher final {
public:
    Dispatcher() {
        Passepartout::MainThread::SetDispatcher([](std::function<void()> action) {
            wxTheApp->CallAfter(std::move(action));
        });
    }

    ~Dispatcher() {
        wxTheApp->ProcessPendingEvents();
        Passepartout::MainThread::SetDispatcher({});
    }
};

class Dialogs final : public wxModalDialogHook {
public:
    std::vector<wxString> messages;
    Dialogs() {
        Register();
    }

private:
    int Enter(wxDialog *dialog) override {
        const auto message = dynamic_cast<wxMessageDialog *>(dialog);
        Require(message != nullptr, "Expected the production error message dialog");
        messages.push_back(message->GetMessage());
        return wxID_OK;
    }
};

void Wait(Passepartout::Tests::ObservableFixture &session) {
    Require(session.executor.WaitIdle(std::chrono::seconds(5)), "Error worker did not finish");
    session.tunnel.WaitIdle();
    wxTheApp->ProcessPendingEvents();
    Require(!session.profiles.Snapshot().busy && !session.tunnel.Snapshot().busy,
            "Observable did not finish on the wx main thread"
    );
}

void TestProfileSwitches() {
    using namespace Passepartout;
    using SystemStatus = Partout::Models::TunnelStatus;
    Partout::Models::TunnelSnapshot initial{};
    initial.id = "previous";
    initial.isEnabled = true;
    initial.status.value = SystemStatus::active;
    auto repository = std::make_unique<Repository>();
    for (const auto *id : {"previous", "next"}) {
        auto &profile = repository->profiles.emplace_back();
        profile.name = profile.id = id;
    }
    auto backend = std::make_unique<ErrorTunnel>();
    auto *native = backend.get();
    native->snapshots.push_back(initial);
    Tests::ObservableFixture session(std::move(repository), {}, std::move(backend));
    Wait(session);
    wxFrame frame(nullptr, wxID_ANY, "Tunnel snapshots");
    ProfileListView view(&frame, session.profiles, session.tunnel, [] {}, [](auto) {}, [](auto) {}, [](auto) {});
    const auto render = [&] { view.Render(session.profiles.Snapshot(), session.tunnel.Snapshot(), false); };
    StateObserver observer(render);
    observer.Observe(session.tunnel.changes);
    render();
    ThemeList *list = nullptr;
    for (auto *child : view.GetChildren()) {
        if (auto *control = dynamic_cast<ThemeList *>(child)) list = control;
    }
    Require(list && list->GetItemCount() == 2, "Missing profile rows");
    constexpr auto column = ProfileListView::ToggleColumn;
    const auto enabled = [&](unsigned row) {
        return list->GetModel()->IsEnabled(list->RowToItem(row), column);
    };
    const auto click = [&](unsigned row) {
        Require(enabled(row), "Attempt to click a disabled switch");
        const auto item = list->RowToItem(row);
        list->GetModel()->ChangeValue(wxVariant(!list->GetToggleValue(row, column)), item, column);
    };
    const auto publish = [&](unsigned row, SystemStatus::eTunnelStatus status = SystemStatus::activating, bool busy = false) {
        Partout::BaseTunnel::Observation update{};
        update.busy = busy;
        auto &snapshot = update.snapshots.emplace_back();
        snapshot.id = session.profiles.Snapshot().profiles.at(row).id;
        snapshot.isEnabled = status == SystemStatus::activating || status == SystemStatus::active;
        snapshot.status.value = status;
        std::thread([&] { native->handler(std::move(update)); }).join();
        wxTheApp->ProcessPendingEvents();
        if (status == SystemStatus::activating)
            Require(list->GetTextValue(row, 1) == Localized(StringKey::EntitiesTunnelStatusActivating),
                    "Profile row lost activating status");
    };

    Require(list->GetToggleValue(0, column) && enabled(0) && enabled(1), "Launch blocked switching active profiles");
    click(0);
    Require(list->GetToggleValue(0, column), "OFF overrode the active snapshot");
    Require(list->GetTextValue(0, 1) == Localized(StringKey::EntitiesTunnelStatusActive),
            "OFF changed the status before a snapshot");
    Wait(session);
    publish(0, SystemStatus::deactivating, true);
    Require(!list->GetToggleValue(0, column) && !enabled(0) && !enabled(1), "Invalid disconnecting switches");
    publish(0, SystemStatus::inactive);
    Require(enabled(0) && enabled(1), "Disconnected switch stayed disabled");
    native->snapshots.clear();
    native->handler(std::nullopt);
    wxTheApp->ProcessPendingEvents();
    Require(list->GetTextValue(0, 1) == Localized(StringKey::GlobalNounsUnknown),
            "Unavailable VPN status left an empty row");
    Require(!enabled(0) && !enabled(1), "Unknown state allowed a connection");
    publish(0, SystemStatus::inactive);
    click(0);
    Require(!list->GetToggleValue(0, column), "ON overrode the inactive snapshot");
    Wait(session);
    publish(0, SystemStatus::inactive, true);
    Require(!list->GetToggleValue(0, column), "Busy snapshot switched ON an inactive profile");
    Require(session.tunnel.Snapshot().busy && !enabled(0) && !enabled(1), "Busy alone enabled a toggle");
    publish(0, SystemStatus::inactive);
    Require(!list->GetToggleValue(0, column) && enabled(0) && enabled(1), "Idle snapshot left toggles disabled");
    click(0);
    Wait(session);
    Require(list->GetTextValue(0, 1) == Localized(StringKey::EntitiesTunnelStatusInactive),
            "An ended request left a synthetic activating label");
    publish(0, SystemStatus::activating, true);
    Require(list->GetToggleValue(0, column) && enabled(0) && !enabled(1), "Invalid activating switches");
    publish(0, SystemStatus::active);
    Require(enabled(0) && enabled(1), "Cannot switch while connected");
    unsigned connects = 0;
    native->before_registration = [&] { ++connects; };
    click(1);
    Wait(session);
    publish(0, SystemStatus::deactivating, true);
    publish(0, SystemStatus::active);
    Require(list->GetToggleValue(0, column) && !list->GetToggleValue(1, column) && enabled(0) && enabled(1),
            "Canceled disconnect left the switch pending");
    publish(0, SystemStatus::inactive);
    Wait(session);
    Require(connects == 1, "Canceled switch was submitted again");
    publish(0, SystemStatus::active);
    click(1);
    Require(list->GetToggleValue(0, column) && !list->GetToggleValue(1, column), "Switch overrode the active snapshot");
    Wait(session);
    Require(connects == 2, "Switch did not go directly to the tunnel");
    publish(0, SystemStatus::active, true);
    Require(!enabled(0) && !enabled(1), "Busy switch allowed another toggle");
    publish(0, SystemStatus::deactivating, true);
    Require(!list->GetToggleValue(0, column) && !list->GetToggleValue(1, column), "Switch left a profile on");
    publish(0, SystemStatus::inactive, true);
    Require(list->GetTextValue(0, 1) == Localized(StringKey::EntitiesTunnelStatusInactive),
            "Previous profile stayed active during the switch");
    Require(!enabled(0) && !enabled(1) && !list->GetToggleValue(1, column), "Switch unlocked before activation");
    publish(1, SystemStatus::inactive, true);
    Require(!enabled(0) && !enabled(1), "Busy destination allowed OFF before activation");
    Require(list->GetTextValue(1, 1) == Localized(StringKey::EntitiesTunnelStatusInactive),
            "Switch showed activation before a connecting snapshot arrived");
    publish(1, SystemStatus::activating, true);
    Require(!enabled(0) && enabled(1) && list->GetToggleValue(1, column), "Only the new profile should allow OFF");
#ifdef __WXMSW__
    auto *renderer = list->GetColumn(column)->GetRenderer();
    wxVariant value;
    Require(renderer->PrepareForItem(list->GetModel(), list->RowToItem(1), column) &&
            renderer->GetValue(value) && value.GetBool(), "Switch renderer lost the ON value");
#endif
    click(1);
    Require(list->GetToggleValue(1, column), "OFF overrode the activating snapshot");
    session.tunnel.WaitIdle();
    publish(1, SystemStatus::deactivating, true);
    Require(!list->GetToggleValue(1, column) && !enabled(0) && !enabled(1), "Deactivation left switches enabled");
    publish(1, SystemStatus::inactive);
    Require(enabled(0) && enabled(1), "Disconnecting during activation left a switch disabled");

    native->failure = [] { throw Partout::PartoutError({Partout::Models::PartoutErrorCode::ioFailure}); };
    click(0);
    Wait(session);
    Require(!list->GetToggleValue(0, column) && enabled(0) && enabled(1), "Failed connection locked the profile list");
    native->snapshots = {initial};
    publish(0, SystemStatus::active);
    click(1);
    Wait(session);
    Require(list->GetToggleValue(0, column) && enabled(0) && enabled(1), "Failed switch lost the active profile");
    publish(0, SystemStatus::inactive);
    Wait(session);
    Require(connects == 4, "Failed switch was submitted again");
}
}

void Passepartout::Tests::TestErrorPipeline() {
    {
        using SystemStatus = Partout::Models::TunnelStatus;
        auto strategy = std::make_unique<ErrorTunnel>();
        auto &snapshot = strategy->snapshots.emplace_back();
        snapshot.id = "vpn";
        snapshot.isEnabled = true;
        snapshot.status.value = SystemStatus::activating;
        auto &values = strategy->values;
        values["connectionStatus"] = R"("connecting")";
        values["dataCount"] = R"({"received":123,"sent":45})";
        values["lastErrorCode"] = R"("openVPN.tlsFailure")";
        auto &tunnel = *strategy;
        TunnelObservable::State state;
        state.available = true;
        state.busy = true;
        const auto refresh = [&] {
            state.tunnels = Tunnels::Info(tunnel.Snapshots());
            return Tunnels::StateForProfile(state, snapshot.id);
        };
        auto toggle = refresh();
        Require(toggle.status == Status::connecting && toggle.is_on && toggle.can_interact,
                "Cannot turn off the profile during activation");
        Require(!Tunnels::StateForProfile(state, "other").can_interact, "Allowed switching during activation");
        const auto &info = state.tunnels.at(0);
        Require(info.transfer && info.transfer->received == 123 && info.transfer->sent == 45, "Missing shared count");
        Require(info.lastErrorCode == "openVPN.tlsFailure", "Missing shared error");
        snapshot.status.value = SystemStatus::active;
        state.busy = false;
        Require(refresh().can_interact, "Connecting status alone blocked the toggle");
        values["connectionStatus"] = R"("disconnecting")";
        values["lastErrorCode"] = "null";
        toggle = refresh();
        Require(toggle.status == Status::disconnecting && !toggle.can_interact, "Can toggle while deactivating");
        Require(!Tunnels::StateForProfile(state, "other").can_interact, "Allowed switching during deactivation");
        Require(!state.tunnels.at(0).lastErrorCode, "Stale shared error");
        values["connectionStatus"] = "invalid";
        toggle = refresh();
        Require(toggle.status == Status::connected, "Invalid plugin status masked system status");
        Require(toggle.can_interact, "Cannot toggle after activation");
        Require(!Tunnels::TransferText(state, snapshot.id).empty(), "Missing transfer while connected");
        values["lastErrorCode"] = R"("openVPN.tlsFailure")";
        refresh();
        Require(Tunnels::TransferText(state, snapshot.id) == Localized(StringKey::ErrorsTunnelTls),
                "Asynchronous error did not replace the transfer count");
        snapshot.status.value = SystemStatus::inactive;
        snapshot.isEnabled = false;
        values["connectionStatus"] = R"("connecting")";
        Require(refresh().status == Status::disconnected, "Stale plugin status masked inactive tunnel");
        values.clear();
        values["lastErrorCode"] = R"("timeout")";
        Require(refresh().status == Status::disconnected && state.tunnels.at(0).lastErrorCode == "timeout",
                "Inactive snapshot lost its error without a connection status");
    }
    Require(Errors::LocalizedMessage(AppError(Models::AppErrorCode::invalidField)) ==
            Localized(StringKey::ErrorsAppInvalidFields), "Invalid-field wording differs from Android"
    );
    const auto unrelated = AppError::FromException(std::make_exception_ptr(
        Partout::PartoutError({Partout::Models::PartoutErrorCode::conflict})
    ));
    Require(unrelated.Code().value == Models::AppErrorCode::partout &&
            Errors::LocalizedMessage(unrelated) != Localized(StringKey::ErrorsAppDuplicateProfileName),
            "An unrelated conflict was presented as a duplicate VPN name");
    Require(Errors::LocalizedMessage(AppError(Models::AppErrorCode::importError)) ==
            Localized(StringKey::ErrorsAppImportGeneric), "Missing import alert");
    Require(Errors::LocalizedMessage(AppError(Models::AppErrorCode::ioFailure)) ==
            Localized(StringKey::ErrorsAppIoFailure), "Missing storage I/O alert");
    Require(Errors::LocalizedMessage(AppError(Models::AppErrorCode::notFound)) ==
            Localized(StringKey::ErrorsAppNotFound), "Missing not-found alert");
    Require(Errors::LocalizedMessage(AppError(Models::AppErrorCode::encoding)) ==
            Localized(StringKey::ErrorsAppEncoding), "Missing storage codec alert");
    for (const auto code : {Models::AppErrorCode::couldNotLaunch, Models::AppErrorCode::unexpectedResponse,
                            Models::AppErrorCode::urlRequestFailed, Models::AppErrorCode::urlRequestUnavailable,
                            Models::AppErrorCode::rateLimit}) {
        const AppError error(code, std::make_exception_ptr(std::runtime_error("PRIVATE_SECRET")));
        auto expected_error = Localized(StringKey::ErrorsAppPartout);
        expected_error.Replace("%@", wxString::FromUTF8(error.DiagnosticCode()));
        Require(Errors::LocalizedMessage(error) == expected_error, "Unexpected diagnostic in localized alert");
    }
    Partout::Models::ParseErrorInfo parse_info;
    parse_info.recognizedType = Partout::Models::ModuleType{Partout::Models::ModuleType::WireGuard};
    parse_info.subCode = "peerHasInvalidEndpoint";
    parse_info.line = "PRIVATE_SECRET";
    const auto parsing_message = [&] {
        return Errors::LocalizedMessage(AppError::FromException(std::make_exception_ptr(
            Partout::PartoutError({Partout::Models::PartoutErrorCode::parsing}, parse_info)
        )));
    };
    auto expected = Localized(StringKey::ErrorsWireguardPeerEndpointInvalid);
    expected.Replace("%@", "?");
    Require(parsing_message() == expected, "Missing parser argument did not use the shared fallback");
    parse_info.subCode = "interfaceHasInvalidPrivateKey";
    parse_info.arguments = {"PRIVATE_SECRET"};
    Require(parsing_message() == Localized(StringKey::ErrorsWireguardInterfacePrivateKeyInvalid),
            "Argument-free parser message exposed the source argument"
    );
    Dispatcher dispatcher;
    Dialogs dialogs;
    TestLog log;
    TestProfileSwitches();
    auto strategy = std::make_unique<ErrorTunnel>();
    auto *native = strategy.get();
    ObservableFixture session(std::make_unique<Repository>(),
        [](const std::string &text, const std::string &name, const std::optional<std::string> &) {
            return Partout::Runtime::ImportProfile(text, name);
        }, std::move(strategy)
    );
    Wait(session);

    // Native parser -> runtime -> profile worker -> wx dispatcher -> localized modal.
    session.profiles.ImportFiles(std::make_shared<MemoryConfigurationFiles>(
        std::vector<ConfigurationSource>{{"Invalid OpenVPN", "compress lzo"}}
    ));
    Wait(session);
    const auto imported = session.profiles.Snapshot();
    Require(imported.failure && imported.failure->Cause(), "Missing import failure");
    bool caught_batch = false;
    try {
        std::rethrow_exception(imported.failure->Cause());
    } catch (const ProfileImportException &batch) {
        caught_batch = true;
        Require(batch.Failures().size() == 1, "Missing parser failure");
        const auto native = batch.Failures().front().PartoutError();
        Require(native && native->Code().value == Partout::Models::PartoutErrorCode::parsing,
                "Lost native parsing code"
        );
    }
    Require(caught_batch, "Missing import batch cause");
    PresentError(nullptr, *imported.failure);
    Require(dialogs.messages.back() == Localized(StringKey::ErrorsOpenvpnUnsupportedCompression),
            "Wrong parser message in the modal"
    );
    session.profiles.ClearOperationError();
    Require(!session.profiles.Snapshot().failure, "Import error was not acknowledged");

    const auto present_tunnel_failure = [&](std::function<void()> failure, StringKey expected) {
        native->failure = std::move(failure);
        session.tunnel.Disconnect("test");
        Wait(session);
        const auto state = session.tunnel.Snapshot();
        Require(state.errors.failure.has_value(), "Missing tunnel failure");
        const auto count = dialogs.messages.size();
        PresentError(nullptr, *state.errors.failure);
        Require(dialogs.messages.size() == count + 1 && dialogs.messages.back() == Localized(expected),
                "Wrong tunnel message in the modal"
        );
        session.tunnel.ClearOperationError();
        Require(!session.tunnel.Snapshot().errors.failure, "Tunnel error was not acknowledged");
    };

    // A real manager validation failure is normalized by the profile observable.
    session.profiles.ImportFiles(std::make_shared<MemoryConfigurationFiles>(
        std::vector<ConfigurationSource>{{"Binary configuration", std::string("a\0b", 3)}}
    ));
    Wait(session);
    const auto binary = session.profiles.Snapshot();
    Require(binary.failure && binary.failure->Cause(), "Missing binary import failure");
    PresentError(nullptr, *binary.failure);
    Require(dialogs.messages.back() == Localized(StringKey::ErrorsAppImportBinary),
            "Domain failure lost its localized message"
    );
    session.profiles.ClearOperationError();

    // Decode an ABI error on the worker, retaining its typed protocol subcode.
    present_tunnel_failure([] {
        Partout::PartoutError::DecodeEnvelope(
            R"({"code":"openVPN","payload":{"subCode":"tlsFailure","private":"PRIVATE_SECRET"}})"
        );
    }, StringKey::ErrorsTunnelTls);
    present_tunnel_failure([] {
        Partout::Models::PartoutErrorPair pair;
        pair.code = {Partout::Models::PartoutErrorCode::openVPN};
        pair.subCode = "futureSubcode";
        throw Partout::PartoutError::FromPair(pair);
    }, StringKey::ErrorsTunnelGeneric);
    present_tunnel_failure([] {
        Partout::PartoutError::DecodeEnvelope(
            R"({"code":"wireGuard","payload":{"subCode":"emptyPeers"}})"
        );
    }, StringKey::ErrorsWireguardEmptyPeers);
    present_tunnel_failure([] {
        Partout::PartoutError::DecodeEnvelope(
            R"({"code":"parsing","payload":{"recognizedType":42,"subCode":"futureSubcode","line":"PRIVATE_SECRET"}})"
        );
    }, StringKey::ErrorsAppParsing);
    present_tunnel_failure([] {
        Partout::PartoutError::DecodeEnvelope(
            R"({"code":"openVPN","payload":{"subCode":42,"private":"PRIVATE_SECRET"}})"
        );
    }, StringKey::ErrorsTunnelGeneric);
    present_tunnel_failure([] {
        throw std::system_error(std::make_error_code(std::errc::permission_denied), "PRIVATE_SECRET");
    }, StringKey::ErrorsAppPermissionDenied);
    present_tunnel_failure([] {
        throw std::system_error(std::make_error_code(std::errc::timed_out), "PRIVATE_SECRET");
    }, StringKey::ErrorsAppTimeout);
    present_tunnel_failure([] {
        throw std::runtime_error("PRIVATE_SECRET");
    }, StringKey::ErrorsAppOther);

    // WinRT reports ioFailure even when the plugin has a specific connection error.
    native->failure = [native] {
        native->values["lastErrorCode"] = R"("timeout")";
        throw Partout::PartoutError({Partout::Models::PartoutErrorCode::ioFailure});
    };
    auto &second = native->snapshots.emplace_back();
    second.id = "second";
    second.status.value = Partout::Models::TunnelStatus::inactive;
    auto &vpn = native->snapshots.emplace_back();
    vpn.id = "vpn";
    vpn.status.value = Partout::Models::TunnelStatus::inactive;
    Profile target{};
    target.id = vpn.id;
    session.tunnel.Connect(target);
    Wait(session);
    const auto failed = session.tunnel.Snapshot().errors.failure;
    Require(failed && failed->PartoutError() &&
            failed->PartoutError()->Code().value == Partout::Models::PartoutErrorCode::ioFailure,
            "Lost native connection failure");
    PresentError(nullptr, *failed);
    const auto timeout_message = Localized(StringKey::ErrorsAppTunnel) + " " + Localized(StringKey::GlobalNounsTimeout) + ".";
    Require(dialogs.messages.back() == timeout_message,
            "Connection alert ignored the plugin timeout");
    session.tunnel.ClearOperationError();
    Require(Tunnels::TransferText(session.tunnel.Snapshot(), vpn.id) == Localized(StringKey::GlobalNounsTimeout),
            "Dismissing the alert cleared the inactive profile's error");

    // WinRT can also report the failure asynchronously in the observation.
    for (bool has_timeout : {true, false}) {
        if (!has_timeout) native->values.erase("lastErrorCode");
        Partout::BaseTunnel::Observation update{{native->Snapshots().back()}};
        update.failure = Partout::PartoutError({Partout::Models::PartoutErrorCode::ioFailure});
        native->handler(std::move(update));
        Wait(session);
        const auto failure = session.tunnel.Snapshot().errors.failure;
        Require(failure.has_value(), "Missing asynchronous failure");
        PresentError(nullptr, *failure);
        auto expected = Localized(StringKey::ErrorsAppPartout);
        expected.Replace("%@", "ioFailure");
        Require(dialogs.messages.back() == (has_timeout ? timeout_message : expected),
                "Wrong asynchronous connection alert");
        session.tunnel.ClearOperationError();
    }

    // The last poll missed either both profiles or just the other profile.
    native->reject_registration = true;
    auto &other_values = (*native->stores)["second"];
    for (bool target_visible : {false, true}) {
        native->values["lastErrorCode"] = R"("timeout")";
        native->values["dataCount"] = R"({"received":123,"sent":45})";
        other_values["lastErrorCode"] = R"("dnsFailure")";
        std::vector<Partout::Models::TunnelSnapshot> poll;
        if (target_visible) poll.push_back(vpn);
        poll.swap(native->snapshots);
        native->Publish();
        Wait(session);
        poll.swap(native->snapshots);
        Require(session.tunnel.Snapshot().tunnels.size() == poll.size(), "Unexpected profile count before retry");

        session.tunnel.Connect(target);
        Wait(session);
        const auto rejected = session.tunnel.Snapshot().errors.failure;
        Require(rejected && !rejected->ConnectionErrorCode(), "Registration failure reused the previous timeout");
        Require(rejected->Code().value == Models::AppErrorCode::existingProfileName &&
                rejected->DiagnosticCode() == "App.existingProfileName" && rejected->PartoutError() &&
                rejected->PartoutError()->Code().value == Partout::Models::PartoutErrorCode::conflict,
                "Registration conflict lost its app code or underlying cause");
        PresentError(nullptr, *rejected);
        Require(dialogs.messages.back() == Localized(StringKey::ErrorsAppDuplicateProfileName),
                "A VPN name conflict should tell the user to rename the profile");
        Require(native->values.count("dataCount") == 1, "App cleared the transfer count before plugin startup");
        Require(!other_values.count("lastErrorCode"), "App left another profile's error behind");
        Require(Tunnels::TransferText(session.tunnel.Snapshot(), vpn.id).empty(), "Stale timeout after failed registration");
        session.tunnel.ClearOperationError();
    }
    // A name conflict after handover must not reuse a previous plugin error.
    native->before_registration = [native] {
        native->snapshots.front().status.value = Partout::Models::TunnelStatus::deactivating;
        native->Publish();
        native->snapshots.front().status.value = Partout::Models::TunnelStatus::inactive;
        native->values["lastErrorCode"] = R"("timeout")";
    };
    session.tunnel.Connect(target);
    Wait(session);
    native->before_registration = {};
    const auto deferred = session.tunnel.Snapshot().errors.failure;
    Require(deferred && deferred->Code().value == Models::AppErrorCode::existingProfileName &&
            Errors::LocalizedMessage(*deferred) == Localized(StringKey::ErrorsAppDuplicateProfileName),
            "Deferred registration lost the name conflict");
    session.tunnel.ClearOperationError();
    native->reject_registration = false;
    native->values["lastErrorCode"] = R"("timeout")";
    native->Publish();
    Wait(session);
    native->failure = [] {
        throw Partout::PartoutError({Partout::Models::PartoutErrorCode::ioFailure});
    };
    target.id = "other";
    session.tunnel.Connect(target);
    Require(Tunnels::TransferText(session.tunnel.Snapshot(), vpn.id).empty(), "Old error visible during new attempt");
    Wait(session);
    Require(Tunnels::TransferText(session.tunnel.Snapshot(), vpn.id).empty(), "Old error returned after refresh");
    const auto other = session.tunnel.Snapshot().errors.failure;
    Require(other && !other->ConnectionErrorCode(), "Connection alert used another profile's error");
    PresentError(nullptr, *other);
    auto fallback = Localized(StringKey::ErrorsAppPartout);
    fallback.Replace("%@", "ioFailure");
    Require(dialogs.messages.back() == fallback, "Missing connection error lost its fallback");
    session.tunnel.ClearOperationError();

    native->failure = [] {
        throw Partout::PartoutError({Partout::Models::PartoutErrorCode::operationCancelled});
    };
    session.tunnel.Disconnect("test");
    Wait(session);
    Require(!session.tunnel.Snapshot().errors.failure,
            "Cancellation became an observable error"
    );
    const auto count = dialogs.messages.size();
    PresentError(nullptr, AppError::FromException(std::make_exception_ptr(
        Partout::PartoutError({Partout::Models::PartoutErrorCode::operationCancelled})
    )));
    Require(dialogs.messages.size() == count, "Cancellation opened a modal");

    for (const auto &message : dialogs.messages)
        Require(!message.Contains("PRIVATE_SECRET"), "Modal leaked native diagnostic content");
    bool has_error = false;
    for (const auto &line : Partout::Log::Live(0)) {
        has_error |= line.level.value == Partout::Models::LogLevel::error;
        Require(line.message.find("PRIVATE_SECRET") == std::string::npos, "Log leaked native diagnostic content");
    }
    Require(has_error, "Expected sanitized error diagnostics");
}
