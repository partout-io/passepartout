// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "TunnelObservable.h"
#include "../context/AppLog.h"
#include <algorithm>

namespace Passepartout {
bool TunnelObservable::State::CanAcceptInput() const {
    return !busy;
}

bool TunnelObservable::State::HasActivity() const {
    if (busy) return true;
    return available && std::any_of(tunnels.begin(), tunnels.end(), [](const auto &tunnel) {
        return tunnel.status.value == Status::connecting || tunnel.status.value == Status::disconnecting;
    });
}

TunnelObservable::TunnelObservable(
    Worker &executor, Partout::BaseTunnel &tunnel, ProfileManager &profiles
) : profiles_(profiles),
    profile_subscription_(profiles.events.Subscribe([this](const Models::Event &event) {
        OnUpdate(event);
    })),
    executor_(executor), tunnel_(tunnel) {
    Post([this] {
        tunnel_.Subscribe([this](std::optional<Partout::BaseTunnel::Observation> update) {
            delivery_.Post([this, update = std::move(update)]() mutable {
                Apply(std::move(update));
            });
        });
    }, false);
}

TunnelObservable::~TunnelObservable() {
    MainThread::Assert();
    tunnel_.Unsubscribe();
    profiles_.events.Unsubscribe(profile_subscription_);
}

void TunnelObservable::OnUpdate(const Models::Event &event) {
    // The manager publishes only committed changes. Dispatch on the shared
    // worker before a queued connection can observe an older registration.
    if (std::holds_alternative<Models::ProfileEventReady>(event)) {
        Post([this, profiles = profiles_.Profiles()] {
            tunnel_.Prepare(profiles);
        }, false);
    } else if (const auto *saved = std::get_if<Models::ProfileEventSave>(&event)) {
        Post([this, profile = saved->profile] {
            tunnel_.Save(profile);
        }, false);
    } else if (const auto *deleted = std::get_if<Models::ProfileEventDelete>(&event)) {
        for (const auto &id : deleted->ids) {
            Post([this, id] {
                tunnel_.Remove(id);
            }, false);
        }
    }
}

void TunnelObservable::Post(
    std::function<void()> operation, bool foreground, std::optional<std::string> connecting_id
) {
    if (foreground) {
        MainThread::Assert();
        snapshot_.errors.failure.reset();
        if (connecting_id) {
            for (auto &info : snapshot_.tunnels) info.lastErrorCode.reset();
        }
        snapshot_.busy = true;
        ++pending_operations_;
        changes.Emit();
    }
    const auto accepted = executor_.Dispatch([this, operation = std::move(operation), foreground, connecting_id]() mutable {
        std::optional<AppError> failure;
        try {
            operation();
        } catch (...) {
            const auto error = AppError::FromCurrentProfileException();
            if (!error.IsCancellation()) {
                failure = error;
                AppLog::Append(AppLog::Level::error, AppLog::Category::tunnel, error.DiagnosticCode());
            }
        }
        if (!foreground && !failure) return;
        delivery_.Post([this, failure, connecting_id, foreground] {
            if (failure) RecordFailure(*failure, connecting_id);
            if (foreground) FinishOperation();
            else changes.Emit();
        });
    }, foreground);
    if (!accepted && foreground) FinishOperation();
}

void TunnelObservable::Apply(std::optional<Partout::BaseTunnel::Observation> update) {
    MainThread::Assert();
    snapshot_.available = update.has_value();
    snapshot_.errors.unobservable_profiles.clear();
    if (update) {
        snapshot_.tunnels = Tunnels::Info(update->snapshots);
        for (const auto &[id, error] : update->errors) snapshot_.errors.unobservable_profiles.insert(id);
        if (update->failure) {
            std::optional<std::string> id;
            if (snapshot_.tunnels.size() == 1) id = snapshot_.tunnels.front().id;
            RecordFailure(AppError::FromException(std::make_exception_ptr(*update->failure)), id);
        }
    } else {
        snapshot_.tunnels.clear();
    }
    changes.Emit();
}

void TunnelObservable::RecordFailure(AppError error, const std::optional<std::string> &id) {
    if (error.IsCancellation()) return;
    if (id && error.Code().value != Models::AppErrorCode::existingProfileName &&
        !snapshot_.errors.unobservable_profiles.count(*id)) {
        for (const auto &info : snapshot_.tunnels) {
            if (info.id == *id && info.lastErrorCode) {
                error.SetConnectionErrorCode(*info.lastErrorCode);
                break;
            }
        }
    }
    snapshot_.errors.failure = std::move(error);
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
        // Preserve the installed profile; the VPN plugin suppresses unimplemented features.
        tunnel_.Connect(profile, credentials);
    }, true, id);
    return {};
}

void TunnelObservable::Disconnect(std::string id) {
    MainThread::Assert();
    Post([this, id = std::move(id)] {
        tunnel_.Disconnect(id);
    });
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
