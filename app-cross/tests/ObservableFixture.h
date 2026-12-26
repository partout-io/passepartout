// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include "../src/shared/context/CrossConstants.h"
#include "observables/ProfileObservable.h"
#include "observables/TunnelObservable.h"
#include <partout/frontend/FakeTunnel.h>

namespace Passepartout::Tests {
// Test doubles override only the operations a scenario needs to control.
class TestTunnel : public Partout::BaseTunnel {
public:
    Partout::FakeTunnel fake;

    Handler handler;
    std::vector<Partout::Models::TunnelSnapshot> registrations;

    TestTunnel() {
        fake.Subscribe([this](std::optional<Observation> update) {
            registrations = std::move(update.value().snapshots);
            if (handler) Publish();
        });
    }

    void Subscribe(Handler subscriber) override {
        handler = std::move(subscriber);
        Publish();
    }

    void Unsubscribe() override { handler = {}; }

    virtual void Publish() {
        handler(Observation{registrations});
    }
    std::optional<Partout::TunnelEnvironment> Environment(const std::string &) const override { return {}; }
    std::map<std::string, Partout::TunnelEnvironment> AllEnvironments() const override { return {}; }
    void Validate(const Profile &, const std::vector<Profile> &) const override {}
    void Prepare(const std::vector<Profile> &profiles) override {
        for (const auto &profile : profiles) Save(profile);
    }
    void Save(const Profile &profile) override { fake.Save(profile); }
    void Connect(const Profile &profile, std::optional<Partout::TunnelCredentials> credentials = {}) override {
        fake.Connect(profile, std::move(credentials));
    }
    void Disconnect(const std::string &id) override { fake.Disconnect(id); }
    void Remove(const std::string &id) override { fake.Remove(id); }
};

// Portable composition of the production observables with injected dependencies.
class ObservableFixture final {
public:
    ObservableFixture(std::unique_ptr<ProfileRepository> repository, ProfileImporter importer,
                      std::unique_ptr<Partout::BaseTunnel> tunnel, CrossConstantsType::Imports imports = {}
    );
    ~ObservableFixture();
    void ClearOperationErrors();
    Worker executor;
    std::unique_ptr<Partout::BaseTunnel> tunnel_backend;
    ProfileManager profile_manager;
    ProfileObservable profiles;
    TunnelObservable tunnel;
};
}
