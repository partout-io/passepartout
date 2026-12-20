// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "TunnelObservable.h"
#include "../context/AppLog.h"
#include <algorithm>

namespace {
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
    Worker &executor, std::unique_ptr<Partout::Tunnel> tunnel, ProfileManager &profiles,
    RegistrationReader registrations
) : profiles_(profiles),
    profile_subscription_(profiles.events.Subscribe([this](const Models::Event &event) {
        delivery_.Post([this, event] { OnUpdate(event); });
    })),
    executor_(executor), tunnel_(std::move(tunnel)), registrations_(std::move(registrations)) {}

TunnelObservable::~TunnelObservable() {
    MainThread::Assert();
    profiles_.events.Unsubscribe(profile_subscription_);
}

void TunnelObservable::OnUpdate(const Models::Event &event) {
    MainThread::Assert();
    if (std::holds_alternative<Models::ProfileEventReady>(event)) {
        if (registrations_) Post([this] { reconcile_registrations_ = true; }, false);
        return;
    }
    if (const auto *saved = std::get_if<Models::ProfileEventSave>(&event)) {
        Post([this, id = saved->profile.id] { pending_saves_.insert(id); });
        return;
    }
    const auto *deleted = std::get_if<Models::ProfileEventDelete>(&event);
    if (!deleted) return;
    for (const auto &id : deleted->ids) Remove(id);
}

std::optional<std::string> TunnelObservable::PendingRenameOwner(
    const Profile &profile, const TunnelRegistrations &registrations
) const {
    for (const auto &[id, previous] : registrations) {
        if (id == profile.id || !Profiles::NamesEqual(previous, profile.name)) continue;
        // A stale connection request must never evict a profile that still owns its name.
        const auto *owner = profiles_.FindIfPresent(id);
        if (owner && !Profiles::NamesEqual(owner->name, previous)) return id;
    }
    return {};
}

void TunnelObservable::SavePendingProfiles(bool foreground) {
    // Partout cannot replace a live registration or save during handover.
    if ((!reconcile_registrations_ && pending_saves_.empty()) || tunnel_->PendingProfile()) return;
    std::set<std::string> busy;
    TunnelRegistrations registrations;
    try {
        for (const auto &info : tunnel_->Fetch()) {
            if (info.isEnabled || info.status.value != Partout::Models::TunnelStatus::inactive) busy.insert(info.id);
        }
        for (const auto &[id, error] : tunnel_->ObservationErrors()) busy.insert(id);
        if (!reconcile_registrations_ && std::all_of(pending_saves_.begin(), pending_saves_.end(),
            [&](const auto &id) { return busy.count(id); })) return;
        if (registrations_) registrations = registrations_();
    } catch (...) {
        // ReadState reports unavailability inline. Keep the queue for the next poll.
        if (foreground) throw;
        return;
    }
    if (reconcile_registrations_) {
        // The plugin reads configuration by ID. Only a missing, renamed or duplicate
        // registration needs repair after a restart.
        for (const auto &profile : profiles_.Profiles()) {
            const auto entry = registrations.find(profile.id);
            if (entry == registrations.end() || entry->second != profile.name || registrations.count(profile.id) > 1)
                pending_saves_.insert(profile.id);
        }
        reconcile_registrations_ = false;
    }
    // Release stale names before assigning them, even for name swaps or reverse ID order.
    for (const auto &id : pending_saves_) {
        const auto *profile = profiles_.FindIfPresent(id);
        if (!profile || busy.count(id)) continue;
        const auto owner = PendingRenameOwner(*profile, registrations);
        if (!owner || busy.count(*owner)) continue;
        try {
            tunnel_->Remove(*owner);
        } catch (...) {
            if (foreground) throw;
            continue;
        }
        registrations.erase(*owner);
        pending_saves_.insert(*owner);
    }
    std::exception_ptr failure;
    for (auto it = pending_saves_.begin(); it != pending_saves_.end();) {
        const auto *profile = profiles_.FindIfPresent(*it);
        if (!profile) {
            it = pending_saves_.erase(it);
            continue;
        }
        if (busy.count(*it) || PendingRenameOwner(*profile, registrations)) {
            ++it;
            continue;
        }
        try {
            tunnel_->Save(*profile);
        } catch (const Partout::PartoutError &error) {
            using Code = Partout::Models::PartoutErrorCode;
            if (error.Code().value == Code::operationCancelled) throw;
            // A temporary outage must not lose the work or block unrelated profiles.
            if (error.Code().value == Code::ioFailure || error.Code().value == Code::timeout) {
                if (foreground && !failure) failure = std::current_exception();
                ++it;
                continue;
            }
            if (!failure) failure = std::current_exception();
        }
        it = pending_saves_.erase(it);
    }
    if (failure) std::rethrow_exception(failure);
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
            RunTunnelOperation(operation, foreground, connecting_id);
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

void TunnelObservable::RunTunnelOperation(
    const std::function<void()> &operation, bool foreground, std::optional<std::string> &connecting_id
) try {
    operation();
    // Registration can also happen on a later poll. Advance clears the pending ID on failure.
    connecting_id = tunnel_->PendingProfile();
    tunnel_->Advance();
    connecting_id.reset();
    SavePendingProfiles(foreground);
} catch (const Partout::PartoutError &error) {
    if (error.Code().value == Partout::Models::PartoutErrorCode::conflict) {
        // Registration failed before the plugin started. Ignore any previous connection error.
        connecting_id.reset();
        throw AppError(Models::AppErrorCode::existingProfileName, std::current_exception());
    }
    throw;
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
        const auto tunnels = tunnel_->Fetch();
        // Connect is a no-op for the active ID. Its deferred rename must survive.
        if (std::any_of(tunnels.begin(), tunnels.end(), [&](const auto &info) {
            return info.id == profile.id && info.status.value == Partout::Models::TunnelStatus::active;
        })) return;
        // A new profile has no previous error. An unobservable one might.
        last_error_cleared_ = !tunnel_->ObservationErrors().count(profile.id);
        for (const auto &[id, environment] : tunnel_->AllEnvironments()) {
            const bool removed = environment.RemoveEnvironmentValue(Partout::TunnelEnvironment::LastErrorCodeKey);
            if (id == profile.id) last_error_cleared_ = removed;
        }
        const auto registrations = registrations_ ? registrations_() : TunnelRegistrations{};
        if (const auto owner = PendingRenameOwner(profile, registrations)) {
            // Partout finishes removal after disconnect and before registering the target.
            // Keep the renamed profile queued so its new registration follows handover.
            tunnel_->Remove(*owner);
            pending_saves_.insert(*owner);
        }
        // The VPN plugin filters unimplemented features after reading the saved profile.
        tunnel_->Connect(profile, credentials);
        pending_saves_.erase(profile.id);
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
