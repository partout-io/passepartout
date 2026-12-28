// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "ProfileObservable.h"
#include "../context/AppLog.h"
#include "../business/strategy/ConfigurationFiles.h"
#include <algorithm>
#include <set>
#include <stdexcept>

namespace Passepartout {
ProfileImportException::ProfileImportException(std::vector<AppError> failures) : failures_(std::move(failures)) {}

const std::vector<AppError> &ProfileImportException::Failures() const {
    return failures_;
}

bool ProfileObservable::State::CanAcceptInput() const {
    return loaded && !busy && !passphrase_source_name;
}

ProfileObservable::ProfileObservable(Worker &executor, ProfileManager &manager)
    : executor_(executor), manager_(manager),
      profile_subscription_(manager.events.Subscribe([this](const Models::Event &event) {
          if (!std::holds_alternative<Models::ProfileEventReady>(event) &&
              !std::holds_alternative<Models::ProfileEventSave>(event) &&
              !std::holds_alternative<Models::ProfileEventDelete>(event)) return;
          delivery_.Post([this, profiles = manager_.Profiles()] { OnUpdateProfiles(profiles); });
      })) {}

ProfileObservable::~ProfileObservable() {
    MainThread::Assert();
    manager_.events.Unsubscribe(profile_subscription_);
}

void ProfileObservable::Cancel() {
    MainThread::Assert();
    for (const auto &files : importing_files_) files->Cancel();
}

bool ProfileObservable::Post(std::function<void()> operation, ErrorPresentationContext context) {
    MainThread::Assert();
    snapshot_.failure.reset();
    snapshot_.busy = true;
    ++pending_operations_;
    changes.Emit();
    const auto accepted = executor_.Post([this, operation = std::move(operation), context] {
        std::optional<AppError> failure;
        try {
            operation();
        } catch (...) {
            const auto error = AppError::FromCurrentException();
            if (!error.IsCancellation()) {
                failure = error;
                AppLog::Append(AppLog::Level::error, AppLog::Category::profiles, error.DiagnosticCode());
            }
        }
        delivery_.Post([this, context, failure] {
            if (failure) {
                snapshot_.error_context = context;
                snapshot_.failure = failure;
            }
            FinishOperation();
        });
    });
    if (!accepted) FinishOperation();
    return accepted;
}

void ProfileObservable::FinishOperation() {
    MainThread::Assert();
    snapshot_.busy = --pending_operations_ != 0;
    changes.Emit();
}

bool ProfileObservable::CanSave(const State &state, const TunnelObservable::State &tunnels, const std::string &id) {
    MainThread::Assert();
    if (!CanRemove(state, {id}) || !tunnels.CanAcceptInput() || !tunnels.available ||
        tunnels.errors.unobservable_profiles.count(id)) return false;
    return std::none_of(tunnels.tunnels.begin(), tunnels.tunnels.end(), [&](const auto &info) {
        return info.id == id && (info.isEnabled || info.status.value != Status::disconnected);
    });
}

std::shared_ptr<ProfileEditor> ProfileObservable::CreateEditor(const std::string &id) const {
    MainThread::Assert();
    const auto profile = FindProfile(id);
    return profile ? std::make_shared<ProfileEditor>(*profile) : nullptr;
}

void ProfileObservable::SaveEditor(std::shared_ptr<ProfileEditor> editor, const TunnelObservable::State &tunnels) {
    MainThread::Assert();
    if (!editor || !CanSave(Snapshot(), tunnels, editor->Original().id) || !editor->BeginSave()) return;
    const auto original = editor->Original();
    const auto draft = editor->Snapshot().draft;
    if (!Post([this, original, draft, weak_editor = std::weak_ptr<ProfileEditor>(editor)] {
        std::optional<AppError> failure;
        try {
            manager_.Update(original, draft);
        } catch (...) {
            failure = AppError::FromCurrentProfileException();
            if (!failure->IsCancellation()) AppLog::Append(AppLog::Level::error, AppLog::Category::profiles, failure->DiagnosticCode());
        }
        delivery_.Post([weak_editor, failure] {
            if (const auto editor = weak_editor.lock()) editor->FinishSave(failure);
        });
    })) editor->FinishSave(AppError{});
}

bool ProfileObservable::CanRemove(const State &state, const std::vector<std::string> &ids) {
    MainThread::Assert();
    if (!state.loaded || state.busy || ids.empty()) return false;
    return std::all_of(ids.begin(), ids.end(), [&](const auto &id) {
        return std::any_of(state.profiles.begin(), state.profiles.end(), [&](const auto &profile) {
            return profile.id == id;
        });
    });
}

void ProfileObservable::OnUpdateProfiles(const std::vector<Profile> &profiles) {
    MainThread::Assert();
    std::vector<Models::AppProfileHeader> headers;
    headers.reserve(profiles.size());
    for (const auto &profile : profiles) {
        headers.push_back(Profiles::Header(profile));
    }
    snapshot_.profiles = std::move(headers);
    published_profiles_ = profiles;
    snapshot_.loaded = true;
    changes.Emit();
}

void ProfileObservable::Load() {
    MainThread::Assert();
    snapshot_.loaded = false;
    Post([this] {
        AppLog::Append(AppLog::Level::info, AppLog::Category::profiles, "Reload local profiles...");
        manager_.Load();
        AppLog::Append(AppLog::Level::info, AppLog::Category::profiles, "Reloaded local profiles: " + std::to_string(manager_.Profiles().size()));
    });
}

std::optional<Profile> ProfileObservable::FindProfile(const std::string &id) const {
    MainThread::Assert();
    if (!snapshot_.loaded || snapshot_.busy) return {};
    for (const auto &profile : published_profiles_) {
        if (profile.id == id) return profile;
    }
    return {};
}

void ProfileObservable::Import(std::vector<std::filesystem::path> paths) {
    MainThread::Assert();
    ImportFiles(std::make_shared<FileConfigurationFiles>(std::move(paths), manager_.MaxFileBytes()));
}

void ProfileObservable::ImportFiles(std::shared_ptr<const ConfigurationFiles> files) {
    MainThread::Assert();
    if (!files || (!files->Count() && !files->SelectionFailures())) return;
    importing_files_.push_back(files);
    const auto release_files = [this, files] {
        importing_files_.erase(std::find(importing_files_.begin(), importing_files_.end(), files));
    };
    const auto accepted = Post([this, files, release_files] {
        struct ReleaseFiles final {
            MainThread &delivery;
            std::function<void()> release;
            ~ReleaseFiles() {
                delivery.Post(std::move(release));
            }
        } release{delivery_, release_files};
        // Process every supplied activation, even if one configuration fails.
        std::vector<AppError> failures;
        for (std::size_t index = 0; index < files->SelectionFailures(); ++index)
            failures.emplace_back(Models::AppErrorCode::importError);
        std::vector<ConfigurationSource> encrypted;
        for (std::size_t index = 0; index < files->Count(); ++index) {
            if (executor_.IsStopping()) return;
            std::optional<ConfigurationSource> source;
            try {
                source = files->Read(index);
                manager_.ImportText(source->text, source->name);
            } catch (...) {
                const auto error = AppError::FromCurrentProfileException();
                if (error.IsCancellation()) return;
                const auto native = error.PartoutError();
                if (source && native && native->RequiresPassphrase())
                    encrypted.push_back(std::move(*source));
                else failures.push_back(error);
            }
        }
        delivery_.Post([this, encrypted = std::move(encrypted)]() mutable {
            for (auto &source : encrypted) pending_imports_.push_back(std::move(source));
            if (!pending_imports_.empty()) snapshot_.passphrase_source_name = pending_imports_.front().name;
        });
        if (!failures.empty()) throw AppError(Models::AppErrorCode::importError,
            std::make_exception_ptr(ProfileImportException(std::move(failures))));
    }, ErrorPresentationContext::import);
    if (!accepted) importing_files_.pop_back();
}

void ProfileObservable::SubmitPassphrase(std::string passphrase) {
    MainThread::Assert();
    if (snapshot_.busy || pending_imports_.empty()) return;
    const auto source = pending_imports_.front();
    Post([this, source, passphrase = std::move(passphrase)] {
        try {
            manager_.ImportText(source.text, source.name, passphrase);
        } catch (...) {
            const auto error = AppError::FromCurrentProfileException();
            const auto native = error.PartoutError();
            const bool retry = native && native->RequiresPassphrase();
            delivery_.Post([this, retry] { FinishPassphrase(!retry); });
            if (!retry) throw error;
            return;
        }
        delivery_.Post([this] { FinishPassphrase(true); });
    }, ErrorPresentationContext::import);
}

void ProfileObservable::FinishPassphrase(bool remove) {
    MainThread::Assert();
    if (remove && !pending_imports_.empty()) pending_imports_.pop_front();
    snapshot_.passphrase_source_name = pending_imports_.empty()
        ? std::optional<std::string>{} : pending_imports_.front().name;
}

void ProfileObservable::CancelPassphrase() {
    MainThread::Assert();
    if (snapshot_.busy) return;
    FinishPassphrase(true);
    changes.Emit();
}

void ProfileObservable::ImportFailed() {
    MainThread::Assert();
    Post([] {
        throw AppError(Models::AppErrorCode::importError);
    }, ErrorPresentationContext::import);
}

void ProfileObservable::Remove(std::vector<std::string> ids) {
    MainThread::Assert();
    Post([this, ids = std::move(ids)] {
        const std::set<std::string> unique_ids(ids.begin(), ids.end());
        // A menu or confirmation can outlive its targets. Validate the entire
        // request before deleting anything, on the same worker as mutations.
        for (const auto &id : unique_ids) manager_.Find(id);
        for (const auto &id : unique_ids) {
            AppLog::Append(AppLog::Level::info, AppLog::Category::profiles, "Remove profile");
            manager_.Remove(id);
        }
    });
}

ProfileObservable::State ProfileObservable::Snapshot() const {
    MainThread::Assert();
    auto result = snapshot_;
    if (executor_.IsStopping()) result.busy = false;
    return result;
}

void ProfileObservable::ClearOperationError() {
    MainThread::Assert();
    snapshot_.failure.reset();
    changes.Emit();
}

}
