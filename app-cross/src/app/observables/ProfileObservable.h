// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include "MainThread.h"
#include "AppError.h"
#include "../business/extensions/EventEmitter.h"
#include "AppProfileHeader.h"
#include "../business/managers/ProfileManager.h"
#include "../business/strategy/ConfigurationFiles.h"
#include "Worker.h"
#include "ProfileEditor.h"
#include "TunnelObservable.h"
#include <deque>

namespace Passepartout {
class ProfileImportException final : public std::exception {
public:
    explicit ProfileImportException(std::vector<AppError> failures);
    const std::vector<AppError> &Failures() const;
private:
    std::vector<AppError> failures_;
};

class ProfileObservable final {
public:
    EventEmitter<> changes;
    enum class ErrorPresentationContext { general, import };
    struct State final {
        std::vector<Models::AppProfileHeader> profiles;
        bool loaded = false;
        // Queued/running profile operations, independent of tunnel work.
        bool busy = false;
        ErrorPresentationContext error_context = ErrorPresentationContext::general;
        std::optional<AppError> failure;
        std::optional<std::string> passphrase_source_name;
        bool CanAcceptInput() const;
    };

    ProfileObservable(Worker &executor, ProfileManager &manager);
    ~ProfileObservable();
    void Cancel();
    static bool CanRemove(const State &state, const std::vector<std::string> &ids);
    static bool CanSave(const State &state, const TunnelObservable::State &tunnels, const std::string &id);
    std::shared_ptr<ProfileEditor> CreateEditor(const std::string &id) const;
    void SaveEditor(std::shared_ptr<ProfileEditor> editor, const TunnelObservable::State &tunnels);
    void Load();
    void Import(std::vector<std::filesystem::path> paths);
    void ImportFiles(std::shared_ptr<const ConfigurationFiles> files);
    void ImportFailed();
    void SubmitPassphrase(std::string passphrase);
    void CancelPassphrase();
    void Remove(std::vector<std::string> ids);
    State Snapshot() const;
    void ClearOperationError();
    std::optional<Profile> FindProfile(const std::string &id) const;
private:
    void FinishPassphrase(bool remove);
    std::deque<ConfigurationSource> pending_imports_;
    MainThread delivery_;
    bool Post(std::function<void()> operation, ErrorPresentationContext context = ErrorPresentationContext::general);
    void FinishOperation();
    void OnUpdateProfiles(const std::vector<Profile> &profiles);
    Worker &executor_;
    ProfileManager &manager_;
    std::size_t profile_subscription_;
    State snapshot_;
    std::size_t pending_operations_ = 0;
    std::vector<Profile> published_profiles_;
    std::vector<std::shared_ptr<const ConfigurationFiles>> importing_files_;
};
}
