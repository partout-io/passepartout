// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "TunnelObservable.h"
#include "../context/AppLog.h"
#include "../../shared/context/ThreadContext.h"
#include <algorithm>
#include <chrono>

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
    snapshot_.busy = true;
    ++pending_operations_;
    changes.Emit();
    std::erase_if(tasks_, [](auto &task) {
        return task.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    });
    try {
        tasks_.push_back(std::async(std::launch::async, [this, operation = std::move(operation), connecting_id] {
            subscription_.wait();
            Run(operation, true, connecting_id);
        }));
    } catch (...) {
        RecordFailure(AppError::FromCurrentProfileException(), connecting_id);
        FinishOperation();
    }
}

void TunnelObservable::Run(
    const std::function<void()> &operation, bool foreground, const std::optional<std::string> &connecting_id
) {
    std::optional<AppError> failure;
    try {
        const ThreadContext context(ThreadContext::Mode::worker);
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
    }, id);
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
    return snapshot_;
}

}
