// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "TunnelObservable.h"
#include "../context/AppLog.h"
#include "../../shared/context/ThreadContext.h"
#include <algorithm>
#include <cassert>
#include <chrono>

namespace Passepartout {
bool TunnelObservable::State::HasPendingOperation() const {
    return busy || pending;
}

bool TunnelObservable::State::CanToggleOn() const {
    return available && !HasActivity() && errors.unobservable_profiles.empty();
}

bool TunnelObservable::State::CanConnectImmediately() const {
    return CanToggleOn() &&
        std::none_of(tunnels.begin(), tunnels.end(), [](const auto &info) {
            return info.isEnabled || info.status.value != Status::disconnected;
        });
}

bool TunnelObservable::State::HasActivity() const {
    if (HasPendingOperation()) return true;
    return available && std::any_of(tunnels.begin(), tunnels.end(), [](const auto &tunnel) {
        return tunnel.status.value == Status::connecting || tunnel.status.value == Status::disconnecting;
    });
}

TunnelObservable::TunnelObservable(Partout::BaseTunnel &tunnel, ProfileManager &profiles)
    : profiles_(profiles), tunnel_(tunnel) {
    subscription_ = std::async(std::launch::async, [this] {
        Run([this] {
            tunnel_.Subscribe([this](std::optional<Partout::BaseTunnel::Observation> update) {
                delivery_.Post([this, update = std::move(update)]() mutable {
                    Apply(std::move(update));
                });
            });
        });
    });
    profile_subscription_ = profiles.events.Subscribe([this](const Models::Event &event) {
        OnUpdate(event);
    });
}

TunnelObservable::~TunnelObservable() {
    MainThread::Assert();
    profiles_.events.Unsubscribe(profile_subscription_);
    WaitIdle();
    tunnel_.Unsubscribe();
}

void TunnelObservable::WaitIdle() {
    MainThread::Assert();
    subscription_.wait();
    for (auto &task : tasks_) task.wait();
    tasks_.clear();
}

void TunnelObservable::OnUpdate(const Models::Event &event) {
    // Committed profile events arrive on the profile thread, in order.
    subscription_.wait();
    if (std::holds_alternative<Models::ProfileEventReady>(event)) {
        Run([&] { tunnel_.Prepare(profiles_.Profiles()); });
    } else if (const auto *saved = std::get_if<Models::ProfileEventSave>(&event)) {
        Run([&] { tunnel_.Save(saved->profile); });
    } else if (const auto *deleted = std::get_if<Models::ProfileEventDelete>(&event)) {
        for (const auto &id : deleted->ids) Run([&] { tunnel_.Remove(id); });
    }
}

void TunnelObservable::Post(std::function<void()> operation, std::optional<std::string> connecting_id) {
    MainThread::Assert();
    snapshot_.errors.failure.reset();
    if (connecting_id) {
        for (auto &info : snapshot_.tunnels) info.lastErrorCode.reset();
    }
    changes.Emit();
    std::erase_if(tasks_, [](const auto &task) {
        return task.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    });
    try {
        tasks_.push_back(std::async(std::launch::async, [this, operation = std::move(operation), connecting_id] {
            subscription_.wait();
            Run(operation, connecting_id);
        }));
    } catch (...) {
        RecordFailure(AppError::FromCurrentProfileException(), connecting_id);
        changes.Emit();
    }
}

void TunnelObservable::Run(
    const std::function<void()> &operation, const std::optional<std::string> &connecting_id
) {
    try {
        const ThreadContext context(ThreadContext::Mode::worker);
        operation();
    } catch (...) {
        const auto error = AppError::FromCurrentProfileException();
        if (!error.IsCancellation()) {
            AppLog::Append(AppLog::Level::error, AppLog::Category::tunnel, error.DiagnosticCode());
        }
        delivery_.Post([this, error, connecting_id] {
            RecordFailure(error, connecting_id);
            changes.Emit();
        });
    }
}

void TunnelObservable::Apply(std::optional<Partout::BaseTunnel::Observation> update) {
    MainThread::Assert();
    snapshot_.available = update.has_value();
    const bool finished = snapshot_.busy && update && !update->busy;
    snapshot_.busy = update && update->busy;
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
    UpdatePendingToggle(finished);
    if (next_connection_ && snapshot_.CanConnectImmediately()) {
        auto next = std::move(*next_connection_);
        next_connection_.reset();
        Connect(std::move(next.profile), std::move(next.credentials));
        return;
    }
    changes.Emit();
}

void TunnelObservable::UpdatePendingToggle(bool finished) {
    if (!snapshot_.available || !snapshot_.errors.unobservable_profiles.empty()) {
        snapshot_.pending.reset();
        next_connection_.reset();
        return;
    }
    if (finished) {
        snapshot_.pending.reset();
        // A canceled disconnect can leave the previous profile connected.
        if (next_connection_ && std::any_of(snapshot_.tunnels.begin(), snapshot_.tunnels.end(),
                [](const auto &info) { return info.isEnabled; })) {
            next_connection_.reset();
        }
        return;
    }
    if (const auto &pending = snapshot_.pending) {
        const bool enabled = std::any_of(snapshot_.tunnels.begin(), snapshot_.tunnels.end(), [&](const auto &info) {
            return info.id == pending->id && info.isEnabled;
        });
        if (enabled == pending->enabled) snapshot_.pending.reset();
    }
}

void TunnelObservable::RecordFailure(AppError error, const std::optional<std::string> &id) {
    next_connection_.reset();
    snapshot_.pending.reset();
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

std::optional<InteractiveLogin> TunnelObservable::Connect(
    Profile profile, std::optional<Partout::TunnelCredentials> credentials
) {
    MainThread::Assert();
    assert(!next_connection_);
    if (!credentials) {
        auto login = Profiles::InteractiveLoginFor(profile);
        if (login) return login;
    }
    for (const auto &info : snapshot_.tunnels) {
        if (info.isEnabled && info.id != profile.id) {
            next_connection_ = DeferredConnection{std::move(profile), std::move(credentials)};
            Disconnect(info.id);
            return {};
        }
    }
    const auto id = profile.id;
    snapshot_.pending = PendingToggle{id, true};
    Post([this, profile = std::move(profile), credentials = std::move(credentials)] {
        // Preserve the installed profile; the VPN plugin suppresses unimplemented features.
        tunnel_.Connect(profile, credentials);
    }, id);
    return {};
}

void TunnelObservable::Disconnect(std::string id) {
    MainThread::Assert();
    snapshot_.pending = PendingToggle{id, false};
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
    auto state = snapshot_;
    if (next_connection_) state.pending = PendingToggle{next_connection_->profile.id, true};
    return state;
}

}
