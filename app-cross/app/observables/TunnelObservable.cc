// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "TunnelObservable.h"
#include "../context/AppLog.h"
#include <algorithm>

namespace {
void RunTunnelOperation(
    Partout::Tunnel &tunnel, const std::function<void()> &operation, std::optional<std::string> &connecting_id
) try {
    operation();
    // Registration can also happen on a later poll. Advance clears the pending ID on failure.
    connecting_id = tunnel.PendingProfile();
    tunnel.Advance();
} catch (const Partout::PartoutError &error) {
    if (error.Code().value == Partout::Models::PartoutErrorCode::conflict) {
        // Registration failed before the plugin started. Ignore any previous connection error.
        connecting_id.reset();
        throw Passepartout::AppError(Passepartout::Models::AppErrorCode::existingProfileName, std::current_exception());
    }
    throw;
}

Passepartout::TunnelObservable::State ReadState(Partout::Tunnel &tunnel) {
    Passepartout::TunnelObservable::State state;
    try {
        state.tunnels = Passepartout::Tunnels::Info(tunnel.Fetch());
        for (const auto &[id, error] : tunnel.ObservationErrors()) state.errors.unobservable_profiles.insert(id);
        state.available = true;
    } catch (...) {
        state.available = false;
    }
    state.pending_profile = tunnel.PendingProfile();
    return state;
}
}

namespace Passepartout {
bool TunnelObservable::State::CanAcceptInput() const {
    return !busy && !pending_profile;
}

bool TunnelObservable::State::HasActivity() const {
    if (busy || pending_profile) return true;
    return available && std::any_of(tunnels.begin(), tunnels.end(), [](const auto &tunnel) {
        return tunnel.status.value == Status::connecting || tunnel.status.value == Status::disconnecting;
    });
}

TunnelObservable::TunnelObservable(
    Worker &executor, std::unique_ptr<Partout::Tunnel> tunnel, ProfileManager &profiles
) : profiles_(profiles),
    profile_subscription_(profiles.events.Subscribe([this](const Models::Event &event) {
        delivery_.Post([this, event] { OnUpdate(event); });
    })),
    executor_(executor), tunnel_(std::move(tunnel)) {}

TunnelObservable::~TunnelObservable() {
    MainThread::Assert();
    profiles_.events.Unsubscribe(profile_subscription_);
}

void TunnelObservable::OnUpdate(const Models::Event &event) {
    MainThread::Assert();
    if (const auto *saved = std::get_if<Models::ProfileEventSave>(&event)) {
        Post([this, id = saved->profile.id] { pending_saves_.insert(id); });
        return;
    }
    const auto *deleted = std::get_if<Models::ProfileEventDelete>(&event);
    if (!deleted) return;
    for (const auto &id : deleted->ids) Remove(id);
}

void TunnelObservable::SavePendingProfiles() {
    // Partout cannot replace a live registration or save during handover.
    if (pending_saves_.empty() || tunnel_->PendingProfile()) return;
    const auto tunnels = tunnel_->Fetch();
    const auto &profiles = profiles_.Profiles();
    for (auto it = pending_saves_.begin(); it != pending_saves_.end();) {
        const auto profile = std::find_if(profiles.begin(), profiles.end(), [&](const auto &p) {
            return p.id == *it;
        });
        if (profile != profiles.end() && std::any_of(tunnels.begin(), tunnels.end(), [&](const auto &info) {
            return info.id == *it && (info.isEnabled || info.status.value != Partout::Models::TunnelStatus::inactive);
        })) {
            ++it;
            continue;
        }
        it = pending_saves_.erase(it);
        if (profile != profiles.end()) tunnel_->Save(*profile);
    }
}

void TunnelObservable::Cancel() {
    MainThread::Assert();
    tunnel_->Cancel();
}

void TunnelObservable::Post(
    std::function<void()> operation, bool foreground, std::optional<std::string> connecting_id
) {
    MainThread::Assert();
    if (foreground) {
        snapshot_.errors.failure.reset();
        if (connecting_id) {
            for (auto &info : snapshot_.tunnels) info.lastErrorCode.reset();
        }
        snapshot_.busy = true;
        ++pending_operations_;
        changes.Emit();
    }
    const auto accepted = executor_.Post([this, operation = std::move(operation), foreground, connecting_id]() mutable {
        std::optional<AppError> failure;
        try {
            RunTunnelOperation(*tunnel_, [&] {
                operation();
                SavePendingProfiles();
            }, connecting_id);
        } catch (...) {
            const auto error = AppError::FromCurrentException();
            if (!error.IsCancellation()) {
                failure = error;
                AppLog::Append(AppLog::Level::error, AppLog::Category::tunnel, error.DiagnosticCode());
            }
        }
        auto state = ReadState(*tunnel_);
        if (failure && connecting_id && last_error_cleared_ && !state.errors.unobservable_profiles.count(*connecting_id)) {
            for (const auto &info : state.tunnels) {
                if (info.id == *connecting_id && info.lastErrorCode) {
                    failure->SetConnectionErrorCode(*info.lastErrorCode);
                    break;
                }
            }
        }
        delivery_.Post([this, state = std::move(state), foreground, failure]() mutable {
            state.errors.failure = failure ? failure : snapshot_.errors.failure;
            state.busy = snapshot_.busy;
            snapshot_ = std::move(state);
            if (foreground) FinishOperation();
            else changes.Emit();
        });
    }, foreground);
    if (!accepted && foreground) FinishOperation();
}

void TunnelObservable::FinishOperation() {
    MainThread::Assert();
    snapshot_.busy = --pending_operations_ != 0;
    changes.Emit();
}


std::optional<InteractiveLogin> TunnelObservable::Connect(
    Profile profile, std::optional<Partout::TunnelCredentials> credentials
) {
    MainThread::Assert();
    if (!credentials) {
        auto login = Profiles::InteractiveLoginFor(profile);
        if (login) return login;
    }
    const auto id = profile.id;
    Post([this, profile = std::move(profile), credentials = std::move(credentials)] {
        // The last poll may have missed profiles that are now available.
        last_error_cleared_ = false;
        tunnel_->Fetch();
        // A new profile has no previous error. An unobservable one might.
        last_error_cleared_ = !tunnel_->ObservationErrors().count(profile.id);
        for (const auto &[id, environment] : tunnel_->AllEnvironments()) {
            const bool removed = environment.RemoveEnvironmentValue(Partout::TunnelEnvironment::LastErrorCodeKey);
            if (id == profile.id) last_error_cleared_ = removed;
        }
        // The VPN plugin filters unimplemented features after reading the saved profile.
        tunnel_->Connect(profile, credentials);
    }, true, id);
    return {};
}

void TunnelObservable::Disconnect(std::string id) {
    MainThread::Assert();
    Post([this, id = std::move(id)] {
        tunnel_->Disconnect(id);
    });
}

void TunnelObservable::Remove(std::string id) {
    MainThread::Assert();
    Post([this, id = std::move(id)] {
        pending_saves_.erase(id);
        tunnel_->Remove(id);
    });
}

void TunnelObservable::Refresh() {
    MainThread::Assert();
    if (!executor_.CurrentActivity().busy) Post([] {}, false);
}

void TunnelObservable::ClearOperationError() {
    MainThread::Assert();
    snapshot_.errors.failure.reset();
    changes.Emit();
}

TunnelObservable::State TunnelObservable::Snapshot() const {
    MainThread::Assert();
    auto result = snapshot_;
    if (executor_.IsStopping()) result.busy = false;
    return result;
}

}
