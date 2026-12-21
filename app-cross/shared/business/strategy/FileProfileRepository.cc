// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "FileProfileRepository.h"
#include "../extensions/Models+Business.h"
#include <algorithm>
#include <cctype>
#ifdef _WIN32
#include <objbase.h>
#endif
#include <set>

namespace {
constexpr const char ObjectsDirectory[] = "objects";
constexpr const char IndexFilename[] = "index.json";
constexpr const char ObjectExtension[] = ".json";
constexpr int IndexVersion = 1;

namespace IndexFields {
constexpr const char Version[] = "version";
constexpr const char Profiles[] = "profiles";
constexpr const char Id[] = "id";
constexpr const char Name[] = "name";
}

// Repository-owned wire records, matching Android's private index format.
struct IndexEntry final {
    std::string id;
    std::string name;
    std::optional<Partout::Json> last_update;
    std::optional<std::string> fingerprint;
    static IndexEntry FromProfile(const Passepartout::Profile &profile);
    static IndexEntry FromJson(const Partout::Json &json);
    Partout::Json ToJson() const;
};

struct IndexFile final {
    std::vector<IndexEntry> profiles;
    static IndexFile FromJson(const Partout::Json &json);
    Partout::Json ToJson() const;
};

IndexEntry IndexEntry::FromProfile(const Passepartout::Profile &profile) {
    IndexEntry entry{profile.id, profile.name, {}, {}};
    if (!profile.userInfo || !profile.userInfo->IsObject()) return entry;
    if (const auto value = profile.userInfo->Find(Passepartout::Profiles::LastUpdateKey)) {
        if (!value->IsNull()) entry.last_update = *value;
    }
    if (const auto value = profile.userInfo->Find(Passepartout::Profiles::FingerprintKey)) {
        if (!value->IsNull() && value->IsPrimitive())
            entry.fingerprint = value->IsString() ? value->Get<std::string>() : value->Encode();
    }
    return entry;
}

IndexEntry IndexEntry::FromJson(const Partout::Json &json) {
    IndexEntry entry{json.At(IndexFields::Id).Get<std::string>(), json.At(IndexFields::Name).Get<std::string>(), {}, {}};
    if (const auto value = json.Find(Passepartout::Profiles::LastUpdateKey)) {
        if (!value->IsNull()) entry.last_update = *value;
    }
    if (const auto value = json.Find(Passepartout::Profiles::FingerprintKey)) {
        if (!value->IsNull()) entry.fingerprint = value->Get<std::string>();
    }
    return entry;
}

Partout::Json IndexEntry::ToJson() const {
    Partout::Json json = {{IndexFields::Id, id}, {IndexFields::Name, name}};
    if (last_update) json.Set(Passepartout::Profiles::LastUpdateKey, *last_update);
    if (fingerprint) json.Set(Passepartout::Profiles::FingerprintKey, *fingerprint);
    return json;
}

IndexFile IndexFile::FromJson(const Partout::Json &json) {
    if (json.At(IndexFields::Version) != IndexVersion || !json.At(IndexFields::Profiles).IsArray())
        throw Passepartout::StorageException(Passepartout::StorageException::Code::Encoding);
    IndexFile index;
    for (const auto &entry : json.At(IndexFields::Profiles).Elements()) {
        index.profiles.push_back(IndexEntry::FromJson(entry));
    }
    return index;
}

Partout::Json IndexFile::ToJson() const {
    auto entries = Partout::Json::Array();
    for (const auto &entry : profiles) entries.Append(entry.ToJson());
    return {{IndexFields::Version, IndexVersion}, {IndexFields::Profiles, entries}};
}
}

namespace Passepartout {
static Profile ReadProfile(const std::filesystem::path &path) {
    const auto text = Files::ReadText(path);
    auto profile = Storage::WithCodec([&] { return Profile::FromJson(Partout::Json::Parse(text)); });
    Profiles::Validate(profile);
    return profile;
}

FileProfileRepository::FileProfileRepository(std::filesystem::path directory)
    : objects_directory_(directory / ObjectsDirectory), index_file_(directory / IndexFilename) {
    std::filesystem::create_directories(objects_directory_);
#ifndef _WIN32
    std::filesystem::permissions(objects_directory_.parent_path(), std::filesystem::perms::owner_all);
    std::filesystem::permissions(objects_directory_, std::filesystem::perms::owner_all);
#endif
}

bool FileProfileRepository::IsValidId(const std::string &id) {
    if (id.size() != 36 || id.find('\0') != std::string::npos) return false;
#ifdef _WIN32
    const auto text = L"{" + std::wstring(id.begin(), id.end()) + L"}";
    GUID guid{};
    return SUCCEEDED(CLSIDFromString(text.c_str(), &guid));
#else
    for (std::size_t i = 0; i < id.size(); ++i) {
        const bool separator = i == 8 || i == 13 || i == 18 || i == 23;
        if (separator ? id[i] != '-' : !std::isxdigit(static_cast<unsigned char>(id[i]))) return false;
    }
    return true;
#endif
}

std::string FileProfileRepository::ObjectFilename(const std::string &id) {
    if (!IsValidId(id)) throw ProfileException(ProfileException::Code::InvalidId);
    return id + ObjectExtension;
}

Profile FileProfileRepository::Fetch(const std::filesystem::path &directory, const std::string &id) {
    const auto path = directory / ObjectsDirectory / ObjectFilename(id);
    if (std::filesystem::is_symlink(path)) throw StorageException(StorageException::Code::InvalidFile);
    auto profile = ReadProfile(path);
    if (profile.id != id) throw StorageException(StorageException::Code::InvalidIdentity);
    return profile;
}

std::filesystem::path FileProfileRepository::ObjectPath(const std::string &id) const {
    return objects_directory_ / ObjectFilename(id);
}

std::vector<Profile> FileProfileRepository::ReadObjects() {
    std::vector<Profile> profiles;
    std::set<std::string> identities;
    for (const auto &entry : std::filesystem::directory_iterator(objects_directory_)) {
        if (entry.path().extension() != ObjectExtension) continue;
        if (!entry.is_regular_file() || entry.is_symlink())
            throw StorageException(StorageException::Code::InvalidFile);
        auto profile = ReadProfile(entry.path());
        if (ObjectPath(profile.id).filename() != entry.path().filename() || !identities.insert(profile.id).second)
            throw StorageException(StorageException::Code::InvalidIdentity);
        profiles.push_back(std::move(profile));
    }
    Profiles::Sort(profiles);
    return profiles;
}

void FileProfileRepository::PersistIndex(const std::vector<Profile> &profiles) {
    IndexFile index;
    for (const auto &profile : profiles) index.profiles.push_back(IndexEntry::FromProfile(profile));
    AtomicFile::Write(index_file_, Storage::WithCodec([&] { return index.ToJson().Encode(); }));
}

std::vector<Profile> FileProfileRepository::Fetch() {
    auto objects = ReadObjects();
    std::vector<std::string> ordered_ids;
    bool rebuild = false;
    try {
        const auto text = Files::ReadText(index_file_);
        const auto index = Storage::WithCodec([&] { return IndexFile::FromJson(Partout::Json::Parse(text)); });
        std::set<std::string> seen;
        for (const auto &entry : index.profiles) {
            if (!IsValidId(entry.id) || !seen.insert(entry.id).second)
                throw StorageException(StorageException::Code::InvalidIdentity);
            ordered_ids.push_back(entry.id);
        }
    } catch (const StorageException &error) {
        // A missing or malformed index is recoverable. Never overwrite an unreadable one.
        if (error.code == StorageException::Code::Read || error.code == StorageException::Code::InvalidFile) throw;
        rebuild = true;
    }
    for (const auto &profile : objects) {
        if (std::find(ordered_ids.begin(), ordered_ids.end(), profile.id) == ordered_ids.end()) rebuild = true;
    }
    if (rebuild) {
        PersistIndex(objects);
        return objects;
    }
    std::vector<Profile> ordered;
    for (const auto &id : ordered_ids) {
        const auto found = std::find_if(objects.begin(), objects.end(), [&](const auto &p) { return p.id == id; });
        if (found == objects.end()) throw StorageException(StorageException::Code::Missing);
        ordered.push_back(*found);
    }
    return ordered;
}

void FileProfileRepository::Save(const Profile &profile) {
    Profiles::Validate(profile);
    const auto path = ObjectPath(profile.id);
    auto profiles = ReadObjects();
    if (std::filesystem::exists(path) && ReadProfile(path).id != profile.id)
        throw StorageException(StorageException::Code::InvalidIdentity);
    const auto content = Storage::WithCodec([&] { return profile.ToJson().Encode(); });
    if (content.size() > Files::MaxTextBytes)
        throw StorageException(StorageException::Code::TooLarge);
    AtomicFile::Write(path, content);
    profiles.erase(std::remove_if(profiles.begin(), profiles.end(), [&](const auto &p) { return p.id == profile.id; }), profiles.end());
    profiles.push_back(profile);
    Profiles::Sort(profiles);
    PersistIndex(profiles);
}

void FileProfileRepository::Remove(const std::string &id) {
    const auto path = ObjectPath(id);
    auto profiles = ReadObjects();
    std::filesystem::remove(path);
    profiles.erase(std::remove_if(profiles.begin(), profiles.end(), [&](const auto &p) { return p.id == id; }), profiles.end());
    PersistIndex(profiles);
}
}
