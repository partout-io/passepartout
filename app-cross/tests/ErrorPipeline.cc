// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "ErrorPipeline.h"
#include "ObservableFixture.h"
#include "ScopedLogSink.h"
#include "../app/ui/platform/Presentation.h"
#include "../app/ui/extensions/Models+UI.h"
#include <partout/Runtime.h>
#include <wx/modalhook.h>
#include <chrono>
#include <mutex>
#include <stdexcept>
#include <system_error>

namespace {
void Require(bool condition, const char *message) {
    if (!condition) throw std::runtime_error(message);
}

class Repository final : public Passepartout::ProfileRepository {
public:
    std::vector<Passepartout::Profile> Fetch() override {
        return {};
    }

    void Save(const Passepartout::Profile &) override {}

    void Remove(const std::string &) override {}
};

class Strategy final : public Partout::TunnelStrategy {
public:
    std::function<void()> failure = [] {};
    std::vector<Partout::Models::TunnelSnapshot> Fetch() override {
        return {};
    }

    void Save(const Partout::Models::TaggedProfile &) override {}

    void Connect(const std::string &) override {
        failure();
    }

    void Disconnect(const std::string &) override {
        failure();
    }

    void Remove(const std::string &) override {}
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
    wxTheApp->ProcessPendingEvents();
    Require(!session.profiles.Snapshot().busy && !session.tunnel.Snapshot().busy,
            "Observable did not finish on the wx main thread"
    );
}
}

void Passepartout::Tests::TestErrorPipeline() {
    Require(Errors::LocalizedMessage(AppError(Models::AppErrorCode::invalidField)) ==
            Localized(StringKey::ErrorsAppInvalidFields), "Invalid-field wording differs from Android"
    );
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
    std::mutex log_mutex;
    std::vector<std::string> logs;
    ScopedLogSink sink([&](AppLog::Level, AppLog::Category, const std::string &message) {
        std::lock_guard lock(log_mutex);
        logs.push_back(message);
    });
    auto strategy = std::make_unique<Strategy>();
    auto *native = strategy.get();
    ObservableFixture session(std::make_unique<Repository>(),
        [](const std::string &text, const std::string &name, const std::optional<std::string> &) {
            return Partout::Runtime::ImportProfile(text, name);
        }, std::make_unique<Partout::Tunnel>(std::move(strategy))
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
    std::lock_guard lock(log_mutex);
    Require(!logs.empty(), "Expected sanitized error diagnostics");
    for (const auto &message : logs)
        Require(message.find("PRIVATE_SECRET") == std::string::npos, "Log leaked native diagnostic content");
}
