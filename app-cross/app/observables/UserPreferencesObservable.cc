// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "UserPreferencesObservable.h"
#include <stdexcept>
#include <algorithm>

namespace Passepartout {
UserPreferencesObservable::UserPreferencesObservable(
    std::shared_ptr<PreferencesStore> store,
    std::function<bool()> can_change_logging,
    std::function<void()> reset_private_logs
)
    : store_(std::move(store)), can_change_logging_(std::move(can_change_logging)),
      reset_private_logs_(std::move(reset_private_logs)) {
    MainThread::Assert();
}

Models::AppPreferences UserPreferencesObservable::Snapshot() const {
    MainThread::Assert();
    return store_->Fetch();
}

std::optional<AppError> UserPreferencesObservable::LoadError() const {
    MainThread::Assert();
    const auto cause = store_->LoadError();
    return cause ? std::optional<AppError>(AppError::FromException(cause)) : std::nullopt;
}

bool UserPreferencesObservable::HasLoadError() const {
    MainThread::Assert();
    return store_->HasLoadError();
}

void UserPreferencesObservable::Update(std::function<void(Models::AppPreferences &)> edit) {
    MainThread::Assert();
    const auto updated = store_->Update(edit);
    // Preserve write order while allowing observers to read the published state.
    if (apply_) apply_(updated);
    changes.Emit();
}

void UserPreferencesObservable::SetConfigFlagPreference(Models::ConfigFlag flag, ConfigFlagPreference preference) {
    Update([=](auto &value) {
        auto &enabled = value.experimental.enabledConfigFlags;
        auto &ignored = value.experimental.ignoredConfigFlags;
        enabled.erase(std::remove(enabled.begin(), enabled.end(), flag), enabled.end());
        ignored.erase(std::remove(ignored.begin(), ignored.end(), flag), ignored.end());
        if (preference == ConfigFlagPreference::Enable) enabled.push_back(flag);
        if (preference == ConfigFlagPreference::Disable) ignored.push_back(flag);
    });
}

void UserPreferencesObservable::SetConfigFlagAllowed(Models::ConfigFlag flag, bool allowed) {
    Update([=](auto &value) {
        auto &ignored = value.experimental.ignoredConfigFlags;
        ignored.erase(std::remove(ignored.begin(), ignored.end(), flag), ignored.end());
        if (!allowed) ignored.push_back(flag);
    });
}

void UserPreferencesObservable::SetDNSFallback(bool enabled) {
    MainThread::Assert();
    Update([enabled](auto &preferences) {
        preferences.dnsFallsBack = enabled;
    });
}

void UserPreferencesObservable::SetExtensiveLogging(bool enabled) {
    MainThread::Assert();
    if (!CanChangeLogging()) throw std::runtime_error("Disable all profiles before changing extensive logging.");
    Update([enabled](auto &preferences) {
        preferences.extensiveLogging = enabled;
    });
}

void UserPreferencesObservable::SetLogsPrivateData(bool enabled) {
    MainThread::Assert();
    if (!CanChangeLogging()) throw std::runtime_error("Disable all profiles before changing private logging.");
    Update([this, enabled](auto &preferences) {
        // Clear private content before publishing or persisting attachment eligibility.
        if (preferences.logsPrivateData && !enabled && reset_private_logs_) reset_private_logs_();
        preferences.logsPrivateData = enabled;
    });
}

bool UserPreferencesObservable::CanChangeLogging() const {
    MainThread::Assert();
    return !can_change_logging_ || can_change_logging_();
}

void UserPreferencesObservable::OnChange(ChangeHandler apply) {
    MainThread::Assert();
    apply_ = std::move(apply);
    if (apply_) apply_(Snapshot());
}
}
