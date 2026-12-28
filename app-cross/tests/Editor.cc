// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "MainThreadQueue.h"
#include "../src/shared/UnimplementedFeatures.h"
#include <partout/shared/ProfileExtensions.h>
#include "../src/shared/business/strategy/FileProfileRepository.h"
#include <partout/frontend/FakeTunnel.h>
#include "observables/ProfileEditor.h"
#include "../src/shared/business/models/InteractiveLogin.h"
#include "observables/TunnelObservable.h"
#include "observables/ProfileObservable.h"
#include "ObservableFixture.h"
#include <cassert>
#include <chrono>
#include <fstream>
#include <iostream>
#include "Support.h"

namespace {
Passepartout::Profile Example() {
    Passepartout::Profile profile{};
    profile.id = "abcdef01-2345-4678-9abc-000000000001";
    profile.name = "Original";
    Partout::Models::TaggedModuleOpenVpn openvpn{};
    openvpn.value.id = "openvpn-id";
    Partout::Models::OpenVpnCredentials credentials{};
    credentials.username = "before";
    credentials.password = "old-secret";
    credentials.otpMethod.value = Partout::Models::OpenVpnCredentialsOTPMethod::none;
    credentials.otp = "preserved-otp";
    openvpn.value.credentials = credentials;
    openvpn.value.requiresInteractiveCredentials = true;
    profile.modules.push_back(openvpn);
    Partout::Models::TaggedModuleCustom custom{};
    custom.value.innerType.value = Partout::Models::ModuleType::Provider;
    custom.value.json = {{"id", "hidden"}, {"opaque", std::vector<int>{1, 2, 3}}};
    profile.modules.push_back(custom);
    profile.activeModulesIds = {"openvpn-id", "hidden"};
    profile.userInfo = {{"unknown-metadata", "keep"}};
    return profile;
}

void TestAuthUserPassLogin() {
    auto profile = Example();
    auto &module = std::get<Partout::Models::TaggedModuleOpenVpn>(profile.modules.front()).value;
    module.requiresInteractiveCredentials = false;
    module.configuration.emplace();
    module.configuration->authUserPass = true;
    assert(!Passepartout::Profiles::InteractiveLoginFor(profile));

    module.credentials->username.clear();
    auto login = Passepartout::Profiles::InteractiveLoginFor(profile);
    assert(login && !login->CanSubmit());
    assert(login->credentials.password.empty());
    login->credentials.username = "user";
    assert(login->CanSubmit());

    module.credentials->password.clear();
    assert(Passepartout::Profiles::InteractiveLoginFor(profile));
    module.credentials->username = "user";
    assert(!Passepartout::Profiles::InteractiveLoginFor(profile));

    module.credentials.reset();
    assert(Passepartout::Profiles::InteractiveLoginFor(profile));
    module.configuration->authUserPass = false;
    assert(!Passepartout::Profiles::InteractiveLoginFor(profile));
}

void Wait(Passepartout::Tests::ObservableFixture &session) {
    do {
        assert(session.executor.WaitIdle(std::chrono::seconds(5)));
        session.tunnel.WaitIdle();
        Passepartout::Tests::MainThreadQueue::Drain();
    } while (session.executor.CurrentActivity().busy);
}
class RejectingTunnel final : public Passepartout::Tests::TestTunnel {
public:
    bool rejects = false;
    bool reject_validation = false;
    Passepartout::Profile saved;
    unsigned saves = 0;
    std::optional<Partout::TunnelCredentials> connection_credentials;
    void Validate(const Passepartout::Profile &candidate, const std::vector<Passepartout::Profile> &profiles) const override {
        if (!reject_validation) return;
        assert(profiles.size() == 2 && candidate.name == "Original");
        throw Partout::PartoutError({Partout::Models::PartoutErrorCode::conflict});
    }

    void Save(const Passepartout::Profile &profile) override {
        ++saves;
        if (rejects) throw Passepartout::StorageException(Passepartout::StorageException::Code::Write);
        saved = profile;
        fake.Save(profile);
    }

    void Connect(const Passepartout::Profile &profile, std::optional<Partout::TunnelCredentials> credentials) override {
        Save(profile);
        connection_credentials = std::move(credentials);
        fake.Connect(profile);
    }
};
}

using namespace Passepartout;
int main() {
    Passepartout::Tests::MainThreadQueue main_thread;
    InitializeTests();
    TestAuthUserPassLogin();
    const auto original = Example();
    auto login = Profiles::InteractiveLoginFor(original);
    assert(login && !login->needs_otp && login->CanSubmit());
    assert(login->credentials.username == "before");
    assert(login->credentials.password.empty());
    login->credentials.password = "entered-secret";
    assert(Profiles::InteractiveLoginFor(original)->credentials.password.empty());
    assert(std::get<Partout::Models::TaggedModuleOpenVpn>(original.modules.front()).value.credentials->password == "old-secret");
    login->credentials.username = "  ";
    assert(!login->CanSubmit());
    auto inactive = original;
    inactive.activeModulesIds.clear();
    assert(!Profiles::InteractiveLoginFor(inactive));
    auto otp_profile = original;
    auto &otp_module = std::get<Partout::Models::TaggedModuleOpenVpn>(otp_profile.modules.front()).value;
    otp_module.credentials->otpMethod.value = Partout::Models::OpenVpnCredentialsOTPMethod::append;
    auto otp_login = Profiles::InteractiveLoginFor(otp_profile);
    assert(otp_login && !otp_login->needs_otp && otp_login->CanSubmit());
    assert(otp_login->credentials.password.empty());
    assert(otp_login->credentials.username == "before");
    otp_login->credentials.password = "entered-password";
    assert(otp_login->CanSubmit());
    assert(otp_module.credentials->password == "old-secret");
    const auto connection = Partout::Profile::PrepareInteractive(
        Profiles::WithoutUnimplementedFeatures(otp_profile, [](const auto &) {}),
        [&](bool needs_otp) {
            assert(!needs_otp);
            return otp_login->credentials;
        }
    );
    assert(std::get<Partout::Models::TaggedModuleOpenVpn>(connection.modules.front()).value.credentials->password == "entered-password");
    assert(otp_login->original == otp_profile);
    assert(otp_module.credentials->otpMethod.value == Partout::Models::OpenVpnCredentialsOTPMethod::append);
    assert(otp_module.credentials->otp == "preserved-otp");
    otp_module.requiresInteractiveCredentials = false;
    assert(!Profiles::InteractiveLoginFor(otp_profile));
    ProfileEditor editor(original);
    assert(!editor.CanSave());
    editor.Rename(" \t\n");
    assert(!editor.CanSave());
    editor.Rename("Renamed");
    auto module = std::get<Partout::Models::TaggedModuleOpenVpn>(editor.Snapshot().draft.modules.front());
    module.value.credentials->username = "new-user";
    module.value.credentials->password = "new-secret";
    editor.UpdateModule(module);
    assert(editor.CanSave());
    assert(editor.BeginSave());
    assert(!editor.BeginSave());
    editor.Rename("Ignored while saving");
    assert(editor.Snapshot().draft.name == "Renamed");
    editor.FinishSave(AppError{});
    assert(editor.CanSave() && editor.Snapshot().failure);
    assert(editor.BeginSave());
    editor.FinishSave(AppError::FromException(std::make_exception_ptr(
        Partout::PartoutError({Partout::Models::PartoutErrorCode::operationCancelled}))));
    assert(!editor.Snapshot().saving && !editor.Snapshot().saved && !editor.Snapshot().failure);
    assert(editor.CanSave());
    const auto draft = editor.Snapshot().draft;
    assert(draft.id == original.id && draft.userInfo == original.userInfo);
    assert(draft.modules.back() == original.modules.back());
    assert(draft.activeModulesIds == original.activeModulesIds);
    assert(std::get<Partout::Models::TaggedModuleOpenVpn>(draft.modules.front()).value.credentials->otp == "preserved-otp");

    const auto root = std::filesystem::temp_directory_path() /
        ("passepartout-editor-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(root);
    try {
        const auto store = root / "profiles";
        FileProfileRepository repository(store);
        repository.Save(original);
        auto strategy = std::make_unique<RejectingTunnel>();
        auto *backend = strategy.get();
        backend->fake.Save(draft);
        Tests::ObservableFixture session(std::make_unique<FileProfileRepository>(store), {}, std::move(strategy));
        Wait(session);
        assert(repository.Fetch().front() == original && backend->saves == 1);
        assert(backend->saved == original);
        auto &profiles = session.profiles;
        auto &tunnel = session.tunnel;
        auto previous = original;
        previous.id = "previous";
        backend->fake.Connect(previous);
        auto canceled_login = tunnel.Connect(original);
        assert(canceled_login);
        assert(!backend->connection_credentials);
        assert(backend->registrations.front().status.value == Partout::Models::TunnelStatus::inactive);
        canceled_login.reset();
        Wait(session);
        assert(backend->registrations.back().isEnabled);
        auto submitted_login = tunnel.Connect(original);
        assert(submitted_login);
        submitted_login->credentials.password = "connection-only-secret";
        assert(!tunnel.Connect(submitted_login->original, submitted_login->credentials));
        Wait(session);
        assert(!backend->registrations.back().isEnabled);
        backend->fake.Remove(previous.id);
        assert(backend->connection_credentials->password == "connection-only-secret");
        assert(repository.Fetch().front() == original && backend->saved == original);
        tunnel.Disconnect(original.id);
        Wait(session);
        auto pending = profiles.CreateEditor(original.id);
        assert(pending);
        assert(!profiles.CreateEditor("missing-profile"));
        pending->Rename("Retry name");
        backend->rejects = true;
        const auto before_edit = backend->saves;
        profiles.SaveEditor(pending, tunnel.Snapshot());
        Wait(session);
        assert(pending->Snapshot().saved && !pending->Snapshot().failure);
        assert(!tunnel.Snapshot().errors.failure && backend->saves == before_edit);
        assert(repository.Fetch().front().name == "Retry name");
        assert(ProfileObservable::CanModify(profiles.Snapshot(), tunnel.Snapshot(), {original.id}));
        backend->connection_credentials.reset();
        session.tunnel.Connect(*profiles.FindProfile(original.id), submitted_login->credentials);
        Wait(session);
        assert(session.tunnel.Snapshot().errors.failure.has_value());
        assert(!backend->connection_credentials);
        assert(backend->registrations.front().status.value == Partout::Models::TunnelStatus::inactive);
        session.ClearOperationErrors();
        backend->rejects = false;
        session.tunnel.Connect(*profiles.FindProfile(original.id), submitted_login->credentials);
        Wait(session);
        assert(pending->Snapshot().saved);
        assert(repository.Fetch().front().name == "Retry name");
        assert(backend->saved.name == "Retry name");
        assert(backend->registrations.front().status.value == Partout::Models::TunnelStatus::active);
        tunnel.Disconnect(original.id);
        Wait(session);
        // An old editor cannot silently overwrite a more recent save.
        auto stale = std::make_shared<ProfileEditor>(original);
        stale->Rename("Stale");
        profiles.SaveEditor(stale, tunnel.Snapshot());
        Wait(session);
        assert(stale->Snapshot().failure && repository.Fetch().front().name == "Retry name");
        // The editor owns save failures; MainView must not receive a second alert.
        assert(!profiles.Snapshot().failure);
        assert(!profiles.Snapshot().busy);
        assert(!stale->Snapshot().saving && !stale->Snapshot().saved);
        assert(stale->CanSave());
        stale->ClearOperationError();
        assert(!stale->Snapshot().failure);
        assert(!profiles.Snapshot().failure);
        auto active_editor = profiles.CreateEditor(original.id);
        active_editor->Rename("Saved after disconnect");
        backend->fake.Connect(original);
        Wait(session);
        const auto saves = backend->saves;
        assert(!ProfileObservable::CanModify(profiles.Snapshot(), tunnel.Snapshot(), {original.id}));
        profiles.SaveEditor(active_editor, tunnel.Snapshot());
        Wait(session);
        assert(!active_editor->Snapshot().saved && active_editor->CanSave());
        assert(repository.Fetch().front().name == "Retry name");
        assert(backend->saves == saves);
        backend->fake.Disconnect(original.id);
        Wait(session);
        assert(ProfileObservable::CanModify(profiles.Snapshot(), tunnel.Snapshot(), {original.id}));
        profiles.SaveEditor(active_editor, tunnel.Snapshot());
        Wait(session);
        assert(active_editor->Snapshot().saved);
        assert(repository.Fetch().front().name == "Saved after disconnect");
        assert(backend->saves == saves);
        // Reload registers persisted profiles. Only explicit deletions remove registrations.
        auto imported = original;
        imported.id = "abcdef01-2345-4678-9abc-000000000002";
        repository.Save(imported);
        auto untracked = original;
        untracked.id = "untracked";
        backend->fake.Save(untracked);
        session.profiles.Load();
        Wait(session);
        assert(repository.Fetch().size() == 2);
        assert(backend->registrations.size() == 3);
        const auto before_conflict = repository.Fetch();
        const auto before_saves = backend->saves;
        auto rename = profiles.CreateEditor(original.id);
        assert(rename);
        backend->reject_validation = true;
        rename->Rename(imported.name);
        profiles.SaveEditor(rename, tunnel.Snapshot());
        Wait(session);
        const auto state = rename->Snapshot();
        assert(!state.saved && state.failure && rename->CanSave());
        assert(state.failure->Code().value == Passepartout::Models::AppErrorCode::existingProfileName);
        assert(state.failure->DiagnosticCode() == "App.existingProfileName");
        const auto error = state.failure->PartoutError();
        assert(error && error->Code().value == Partout::Models::PartoutErrorCode::conflict);
        assert(repository.Fetch() == before_conflict);
        assert(profiles.FindProfile(original.id)->name == "Saved after disconnect");
        assert(backend->saves == before_saves && !tunnel.Snapshot().errors.failure);
        backend->reject_validation = false;
        rename->Rename("SAVED AFTER DISCONNECT");
        profiles.SaveEditor(rename, tunnel.Snapshot());
        Wait(session);
        assert(rename->Snapshot().saved && backend->saves == before_saves);
        assert(profiles.FindProfile(original.id)->name == "SAVED AFTER DISCONNECT");
        session.profiles.Remove({original.id, imported.id});
        Wait(session);
        assert(repository.Fetch().empty());
        assert(backend->registrations.size() == 1);
        assert(backend->registrations.front().id == "untracked");
    } catch (const std::exception &error) {
        std::cerr << error.what() << std::endl;
        std::filesystem::remove_all(root);
        return 1;
    }
    std::filesystem::remove_all(root);
    std::cout << "Editor drafts, authoritative saves, tunnel synchronization and conflicts passed.\n";
}
