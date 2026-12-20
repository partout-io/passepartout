// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "MainThreadQueue.h"
#include "../shared/UnimplementedFeatures.h"
#include <partout/extensions/ProfileExtensions.h>
#include "../shared/business/strategy/FileProfileRepository.h"
#include "business/strategy/FakeTunnelStrategy.h"
#include "observables/ProfileEditor.h"
#include "../shared/business/models/InteractiveLogin.h"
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

void Wait(Passepartout::Tests::ObservableFixture &session) {
    for (;;) {
        assert(session.executor.WaitIdle(std::chrono::seconds(5)));
        const auto revision = session.executor.CurrentActivity().revision;
        Passepartout::Tests::MainThreadQueue::Drain();
        if (session.executor.CurrentActivity().revision == revision) return;
    }
}
class RejectingTunnel final : public Partout::TunnelStrategy {
public:
    Passepartout::FakeTunnelStrategy fake;
    bool rejects = false;
    Passepartout::Profile saved;
    unsigned saves = 0;
    std::optional<Partout::TunnelCredentials> connection_credentials;
    std::vector<Partout::Models::TunnelSnapshot> Fetch() override {
        return fake.Fetch();
    }

    void Save(const Passepartout::Profile &profile) override {
        ++saves;
        if (rejects) throw Partout::PartoutError({Partout::Models::PartoutErrorCode::conflict});
        saved = profile;
        fake.Save(profile);
    }

    void Connect(const std::string &id) override {
        fake.Connect(id);
    }

    void ConnectWithCredentials(const std::string &id, const Partout::TunnelCredentials &credentials) override {
        connection_credentials = credentials;
        fake.Connect(id);
    }

    void Disconnect(const std::string &id) override {
        fake.Disconnect(id);
    }

    void Remove(const std::string &id) override {
        fake.Remove(id);
    }
};
}

using namespace Passepartout;
int main() {
    Passepartout::Tests::MainThreadQueue main_thread;
    InitializeTests();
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
        Tests::ObservableFixture session(std::make_unique<FileProfileRepository>(store), {}, std::make_unique<Partout::Tunnel>(std::move(strategy)));
        Wait(session);
        assert(repository.Fetch().front() == original && backend->saves == 0);
        auto &profiles = session.profiles;
        auto &tunnel = session.tunnel;
        auto canceled_login = tunnel.Connect(original);
        assert(canceled_login);
        assert(!backend->connection_credentials);
        assert(backend->fake.Fetch().front().status.value == Partout::Models::TunnelStatus::inactive);
        canceled_login.reset();
        auto submitted_login = tunnel.Connect(original);
        assert(submitted_login);
        submitted_login->credentials.password = "connection-only-secret";
        assert(!tunnel.Connect(submitted_login->original, submitted_login->credentials));
        Wait(session);
        assert(backend->connection_credentials->password == "connection-only-secret");
        assert(repository.Fetch().front() == original && backend->saved == original);
        tunnel.Disconnect(original.id);
        Wait(session);
        auto pending = profiles.CreateEditor(original.id);
        assert(pending);
        assert(!profiles.CreateEditor("missing-profile"));
        pending->Rename("Retry name");
        profiles.SaveEditor(pending);
        Wait(session);
        assert(pending->Snapshot().saved && !pending->Snapshot().failure);
        assert(repository.Fetch().front().name == "Retry name");
        assert(backend->saved.name == "Retry name");
        assert(!session.tunnel.Snapshot().errors.failure);
        // The old name is free for a different profile before any reconnect.
        auto reused = original;
        reused.id = "abcdef01-2345-4678-9abc-000000000003";
        reused.name = "Temporary";
        repository.Save(reused);
        profiles.Load();
        Wait(session);
        auto reuse = profiles.CreateEditor(reused.id);
        reuse->Rename(original.name);
        profiles.SaveEditor(reuse);
        Wait(session);
        assert(backend->saved.id == reused.id && backend->saved.name == original.name);
        assert(backend->fake.Fetch().size() == 2);
        profiles.Remove({reused.id});
        Wait(session);
        assert(ProfileObservable::CanSave(session.profiles.Snapshot(), original.id));
        backend->rejects = true;
        backend->connection_credentials.reset();
        session.tunnel.Connect(*profiles.FindProfile(original.id), submitted_login->credentials);
        Wait(session);
        assert(session.tunnel.Snapshot().errors.failure.has_value());
        assert(!backend->connection_credentials);
        assert(backend->fake.Fetch().front().status.value == Partout::Models::TunnelStatus::inactive);
        session.ClearOperationErrors();
        backend->rejects = false;
        session.tunnel.Connect(*profiles.FindProfile(original.id), submitted_login->credentials);
        Wait(session);
        assert(pending->Snapshot().saved);
        assert(repository.Fetch().front().name == "Retry name");
        assert(backend->saved.name == "Retry name");
        assert(backend->fake.Fetch().front().status.value == Partout::Models::TunnelStatus::active);
        // An old editor cannot silently overwrite a more recent save.
        auto stale = std::make_shared<ProfileEditor>(original);
        stale->Rename("Stale");
        profiles.SaveEditor(stale);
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
        backend->fake.Connect(original.id);
        session.tunnel.Refresh();
        Wait(session);
        assert(ProfileObservable::CanSave(session.profiles.Snapshot(), original.id));
        auto active_editor = profiles.CreateEditor(original.id);
        active_editor->Rename("Saved while active");
        profiles.SaveEditor(active_editor);
        Wait(session);
        assert(active_editor->Snapshot().saved);
        assert(repository.Fetch().front().name == "Saved while active");
        assert(backend->saved.name == "Retry name");
        backend->fake.Disconnect(original.id);
        session.tunnel.Refresh();
        Wait(session);
        assert(backend->saved.name == "Saved while active");
        session.tunnel.Connect(*profiles.FindProfile(original.id), submitted_login->credentials);
        Wait(session);
        assert(backend->saved.name == "Saved while active");
        // Reload changes stored profiles only; deletion explicitly removes native registrations.
        auto imported = original;
        imported.id = "abcdef01-2345-4678-9abc-000000000002";
        repository.Save(imported);
        auto untracked = original;
        untracked.id = "untracked";
        backend->fake.Save(untracked);
        session.profiles.Load();
        Wait(session);
        assert(repository.Fetch().size() == 2);
        assert(backend->fake.Fetch().size() == 2);
        const auto before = repository.Fetch();
        const auto saves = backend->saves;
        auto duplicate = profiles.CreateEditor(imported.id);
        duplicate->Rename("SAVED WHILE ACTIVE");
        profiles.SaveEditor(duplicate);
        Wait(session);
        const auto rejected = duplicate->Snapshot();
        assert(!rejected.saved && rejected.failure);
        assert(rejected.failure->Code().value == Models::AppErrorCode::existingProfileName);
        assert(repository.Fetch() == before && profiles.FindProfile(imported.id) == imported);
        duplicate->ClearOperationError();
        duplicate->Rename("ORIGINAL");
        profiles.SaveEditor(duplicate);
        Wait(session);
        assert(duplicate->Snapshot().saved && profiles.FindProfile(imported.id)->name == "ORIGINAL");
        assert(backend->saves == saves + 1 && backend->saved.name == "ORIGINAL");
        auto external = profiles.CreateEditor(imported.id);
        external->Rename("Taken in Windows");
        backend->rejects = true;
        profiles.SaveEditor(external);
        Wait(session);
        assert(external->Snapshot().saved);
        assert(FileProfileRepository::Fetch(store, imported.id).name == "Taken in Windows");
        const auto conflict = tunnel.Snapshot().errors.failure;
        assert(conflict && conflict->Code().value == Models::AppErrorCode::existingProfileName);
        backend->rejects = false;
        session.profiles.Remove({original.id, imported.id});
        Wait(session);
        assert(repository.Fetch().empty());
        assert(backend->fake.Fetch().size() == 1);
        assert(backend->fake.Fetch().front().id == "untracked");
    } catch (const std::exception &error) {
        std::cerr << error.what() << std::endl;
        std::filesystem::remove_all(root);
        return 1;
    }
    std::filesystem::remove_all(root);
    std::cout << "Editor drafts, authoritative saves, tunnel synchronization and conflicts passed.\n";
}
