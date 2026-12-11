// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include "MainThread.h"
#include "AppError.h"
#include "../business/extensions/EventEmitter.h"
#include "../business/strategy/PreferencesStore.h"
#include <functional>
#include <memory>

namespace Passepartout {
class UserPreferencesObservable final {
public:
    EventEmitter<> changes;
    using ChangeHandler = std::function<void(const Models::AppPreferences &)>;
    explicit UserPreferencesObservable(
        std::shared_ptr<PreferencesStore> store,
        std::function<bool()> can_change_logging = {},
        std::function<void()> reset_private_logs = {}
    );
    Models::AppPreferences Snapshot() const;
    bool HasLoadError() const;
    std::optional<AppError> LoadError() const;
    enum class ConfigFlagPreference { Remote, Enable, Disable };
    void SetConfigFlagPreference(Models::ConfigFlag flag, ConfigFlagPreference preference);
    void SetConfigFlagAllowed(Models::ConfigFlag flag, bool allowed);
    void SetDNSFallback(bool enabled);
    void SetExtensiveLogging(bool enabled);
    void SetLogsPrivateData(bool enabled);
    bool CanChangeLogging() const;
    void OnChange(ChangeHandler apply);
private:
    MainThread delivery_;
    void Update(std::function<void(Models::AppPreferences &)> edit);
    std::shared_ptr<PreferencesStore> store_;
    ChangeHandler apply_;
    std::function<bool()> can_change_logging_;
    std::function<void()> reset_private_logs_;
};
}
