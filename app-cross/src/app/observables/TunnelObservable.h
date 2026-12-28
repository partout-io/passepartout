// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include "MainThread.h"
#include "AppError.h"
#include "../business/extensions/EventEmitter.h"
#include "../../shared/business/extensions/Models+Business.h"
#include "../../shared/business/models/InteractiveLogin.h"
#include "../business/managers/ProfileManager.h"
#include <partout/frontend/BaseTunnel.h>
#include <future>
#include <set>
#include <vector>

namespace Passepartout {
class TunnelObservable final {
public:
    EventEmitter<> changes;
    struct Errors final {
        std::optional<AppError> failure;
        std::set<std::string> unobservable_profiles;
    };

    struct PendingToggle final {
        std::string id;
        bool enabled;
    };

    struct State final {
        std::vector<Models::AppTunnelInfo> tunnels;
        bool available = false;
        bool busy = false;
        std::optional<PendingToggle> pending;
        Errors errors;
        bool HasActivity() const;
        bool HasPendingOperation() const;
        bool CanToggleOn() const;
        bool CanConnectImmediately() const;
    };

    TunnelObservable(Partout::BaseTunnel &tunnel, ProfileManager &profiles);
    ~TunnelObservable();
    // Join background tasks during shutdown or in tests.
    void WaitIdle();

    // Returns a login request without connecting when credentials are needed.
    std::optional<InteractiveLogin> Connect(Profile profile, std::optional<Partout::TunnelCredentials> credentials = {});
    void Disconnect(std::string id);
    void ClearOperationError();
    State Snapshot() const;
private:
    MainThread delivery_;
    void OnUpdate(const Models::Event &event);
    ProfileManager &profiles_;
    Partout::BaseTunnel &tunnel_;
    std::shared_future<void> subscription_;
    std::size_t profile_subscription_;
    std::vector<std::future<void>> tasks_;
    void Post(std::function<void()> operation, std::optional<std::string> connecting_id = {});
    void Run(const std::function<void()> &operation, const std::optional<std::string> &connecting_id = {});
    void Apply(std::optional<Partout::BaseTunnel::Observation> update);
    void UpdatePendingToggle(bool finished);
    void RecordFailure(AppError error, const std::optional<std::string> &id);
    struct DeferredConnection final {
        Profile profile;
        std::optional<Partout::TunnelCredentials> credentials;
    };
    std::optional<DeferredConnection> next_connection_;
    State snapshot_;
};
}
