// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include "MainThread.h"
#include "AppError.h"
#include "../business/extensions/EventEmitter.h"
#include "../../shared/business/extensions/Models+Business.h"
#include "../../shared/business/models/InteractiveLogin.h"
#include "Worker.h"
#include "../business/managers/ProfileManager.h"
#include <partout/tunnel/Tunnel.h>
#include <map>
#include <set>

namespace Passepartout {
class TunnelObservable final {
public:
    EventEmitter<> changes;
    struct Errors final {
        std::optional<AppError> failure;
        std::set<std::string> unobservable_profiles;
    };

    struct State final {
        std::vector<Models::AppTunnelInfo> tunnels;
        std::optional<std::string> pending_profile;
        bool available = false;
        // Queued/running actions only; observation polling is not activity.
        bool busy = false;
        Errors errors;
        bool HasActivity() const;
        bool CanAcceptInput() const;
    };


    TunnelObservable(Worker &executor, std::unique_ptr<Partout::Tunnel> tunnel, ProfileManager &profiles);
    ~TunnelObservable();
    void Cancel();
    // Returns a login request without connecting when credentials are needed.
    std::optional<InteractiveLogin> Connect(Profile profile, std::optional<Partout::TunnelCredentials> credentials = {});
    void Disconnect(std::string id);
    void Refresh();
    void ClearOperationError();
    State Snapshot() const;
private:
    MainThread delivery_;
    void OnUpdate(const Models::Event &event);
    std::optional<std::string> PendingRenameOwner(const Profile &profile) const;
    void SavePendingProfiles(bool foreground);
    void Remove(std::string id);
    ProfileManager &profiles_;
    std::size_t profile_subscription_;
    void Post(std::function<void()> operation, bool foreground = true,
        std::optional<std::string> connecting_id = {});
    void RunTunnelOperation(const std::function<void()> &operation, bool foreground,
        std::optional<std::string> &connecting_id);
    void FinishOperation();
    Worker &executor_;
    std::unique_ptr<Partout::Tunnel> tunnel_;
    // Keep the first name across edits until Windows accepts the latest one.
    std::map<std::string, std::string> pending_saves_;
    bool last_error_cleared_ = true;
    State snapshot_;
    std::size_t pending_operations_ = 0;
};
}
