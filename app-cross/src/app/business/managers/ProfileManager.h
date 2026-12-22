// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include "../../../shared/business/strategy/ProfileRepository.h"
#include "../extensions/EventEmitter.h"
#include "Event.h"
#include <functional>
#include <exception>
#include <memory>

namespace Passepartout {
class ProfileManagerException final : public std::exception {
public:
    enum class Code {
        NotFound,
        NotLoaded,
        AlreadyImported,
        Changed
    };

    Code code;
    std::string profile_id;

    ProfileManagerException(Code code, std::string profile_id);
};

// Keep import/configuration conversion in Partout, including in tests.
using ProfileImporter = std::function<Profile(const std::string &, const std::string &, const std::optional<std::string> &)>;
using ProfileValidator = std::function<void(const Profile &, const std::vector<Profile> &)>;

class ProfileManager final {
public:
    EventEmitter<const Models::Event &> events;
    ProfileManager(
        std::unique_ptr<ProfileRepository> repository, ProfileImporter importer,
        ProfileValidator validator, std::size_t max_file_bytes
    );
    std::size_t MaxFileBytes() const { return max_file_bytes_; }
    void Load();
    Profile Import(const std::filesystem::path &path);
    Profile ImportText(const std::string &text, const std::string &name, const std::optional<std::string> &passphrase = {});
    void Update(const Profile &original, const Profile &replacement);
    void Remove(const std::string &id);
    const Profile &Find(const std::string &id) const;
    const std::vector<Profile> &Profiles() const;
private:
    std::unique_ptr<ProfileRepository> repository_;
    ProfileImporter importer_;
    ProfileValidator validator_;
    const std::size_t max_file_bytes_;
    std::vector<Profile> profiles_;
    bool loaded_ = false;
};
}
