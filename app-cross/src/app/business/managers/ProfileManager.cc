// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "ProfileManager.h"
#include "../strategy/ConfigurationFiles.h"
#include <algorithm>
#include <partout/tunnel/Tunnel.h>

namespace Passepartout {
ProfileManagerException::ProfileManagerException(Code value, std::string id)
    : code(value), profile_id(std::move(id)) {}

ProfileManager::ProfileManager(
    std::unique_ptr<ProfileRepository> repository, ProfileImporter importer,
    std::size_t max_file_bytes, const Partout::Tunnel &tunnel
) : repository_(std::move(repository)), importer_(std::move(importer)), max_file_bytes_(max_file_bytes), tunnel_(tunnel) {}

void ProfileManager::Load() {
    auto profiles = repository_->Fetch();
    profiles_ = std::move(profiles);
    loaded_ = true;
    events.Emit(Models::ProfileEventReady{});
}

Profile ProfileManager::Import(const std::filesystem::path &path) {
    const auto source = ConfigurationSource::FromFile(path, max_file_bytes_);
    return ImportText(source.text, source.name);
}

Profile ProfileManager::ImportText(const std::string &text, const std::string &name, const std::optional<std::string> &passphrase) {
    if (!loaded_) throw ProfileManagerException(ProfileManagerException::Code::NotLoaded, {});
    if (text.empty() || text.size() > max_file_bytes_ || text.find('\0') != std::string::npos)
        throw ProfileException(ProfileException::Code::BinaryConfiguration);
    auto profile = importer_(text, name, passphrase);
    if (profile.name.empty()) profile.name = name;
    Profiles::Validate(profile);
    // An import must not silently replace an existing profile, especially one
    // currently in use. Explicit replacement can be added as a separate action.
    for (const auto &existing : profiles_) {
        if (existing.id == profile.id) throw ProfileManagerException(ProfileManagerException::Code::AlreadyImported, profile.id);
    }
    tunnel_.Validate(profile, profiles_);
    // Prepare the published collection before any external side effects.
    auto committed = profiles_;
    committed.push_back(profile);
    Profiles::Sort(committed);
    repository_->Save(profile);
    profiles_.swap(committed);
    Models::ProfileEventSave event;
    event.profile = profile;
    events.Emit(event);
    return profile;
}

void ProfileManager::Update(const Profile &original, const Profile &replacement) {
    if (original.id != replacement.id || Find(original.id) != original)
        throw ProfileManagerException(ProfileManagerException::Code::Changed, original.id);
    if (original == replacement) return;
    Profiles::Validate(replacement);
    tunnel_.Validate(replacement, profiles_);
    auto committed = profiles_;
    for (auto &profile : committed) {
        if (profile.id == replacement.id) profile = replacement;
    }
    Profiles::Sort(committed);
    repository_->Save(replacement);
    profiles_.swap(committed);
    Models::ProfileEventSave event;
    event.profile = replacement;
    event.previous = original;
    events.Emit(event);
}

void ProfileManager::Remove(const std::string &id) {
    Find(id);
    repository_->Remove(id);
    profiles_.erase(std::remove_if(profiles_.begin(), profiles_.end(), [&](const auto &p) {
        return p.id == id;
    }), profiles_.end());
    Models::ProfileEventDelete event;
    event.ids = {id};
    events.Emit(event);
}

const Profile &ProfileManager::Find(const std::string &id) const {
    for (const auto &profile : profiles_) {
        if (profile.id == id) return profile;
    }
    throw ProfileManagerException(ProfileManagerException::Code::NotFound, id);
}

const std::vector<Profile> &ProfileManager::Profiles() const {
    return profiles_;
}
}
