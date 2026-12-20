// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include "../models/InteractiveLogin.h"
#include <optional>
#include <exception>
#include <stdexcept>
#include <system_error>
#include <partout/Json.h>
#include <partout/models/Helpers.h>
#include <partout/models/TaggedProfile.h>
#include <filesystem>
#include <functional>
#include "AppPreferences.h"
#include "AppProfileHeader.h"
#include "ChangelogEntry.h"
#include "ConfigBundleConfig.h"
#include "ConfigFlag.h"
#include <map>
#include "Issue.h"
#include "AppTunnelInfo.h"
#include "../../../models/Credits.h"
#include <partout/models/TunnelSnapshot.h>
#include <string>

namespace Passepartout {
class StorageException final : public std::exception {
public:
    enum class Code {
        Read, Write, Missing, InvalidFile, Empty, TooLarge, Binary, Encoding, InvalidIdentity
    };

    Code code;
    std::error_code native;
    std::exception_ptr reason;

    explicit StorageException(Code code, std::error_code native = {}, std::exception_ptr reason = {});
};

namespace Storage {
// Keep codec failures separate from filesystem and domain validation errors.
template<typename Action>
auto WithCodec(Action action) {
    try {
        return action();
    } catch (const Partout::Json::Error &) {
        throw StorageException(StorageException::Code::Encoding, {}, std::current_exception());
    } catch (const Partout::Helpers::ValidationException &) {
        throw StorageException(StorageException::Code::Encoding, {}, std::current_exception());
    } catch (const std::invalid_argument &) {
        // Generated model codecs reject invalid enum tokens and field values.
        throw StorageException(StorageException::Code::Encoding, {}, std::current_exception());
    }
}
}

class TunnelException final : public std::exception {
public:
    enum class Code {
        InvalidStatus
    };

    Code code;
    std::exception_ptr reason;

    explicit TunnelException(Code code, std::exception_ptr reason = {});
};

class ProfileException final : public std::exception {
public:
    enum class Code {
        BinaryConfiguration,
        EmptyName,
        InvalidId,
        NotFound
    };

    Code code;
    std::exception_ptr reason;

    explicit ProfileException(Code code, std::exception_ptr reason = {});
};

using ConfigBundle = std::map<Models::ConfigFlag::eConfigFlag, Models::ConfigBundleConfig>;
using ConfigFlags = std::map<Models::ConfigFlag::eConfigFlag, Partout::Json>;
using Profile = Partout::Models::TaggedProfile;
using Status = Models::AppProfileStatus::eAppProfileStatus;
// A partially completed Windows rename can leave two names for the same ID.
using TunnelRegistrations = std::multimap<std::string, std::string>;
using RegistrationReader = std::function<TunnelRegistrations()>;

namespace Profiles {
Models::AppProfileHeader Header(const Profile &profile);
inline constexpr const char LastUpdateKey[] = "lastUpdate";
inline constexpr const char FingerprintKey[] = "fingerprint";
void Validate(const Profile &profile);
bool NamesEqual(const std::string &a, const std::string &b);
std::string ConfigurationName(const std::filesystem::path &path);
void Sort(std::vector<Profile> &profiles);
std::optional<Passepartout::InteractiveLogin> InteractiveLoginFor(const Profile &profile);
}

namespace Preferences {
Models::AppPreferences Defaults();
Models::AppPreferences FromJson(const Partout::Json &data);
}

namespace Credits {
void Sort(Models::Credits &credits);
void Filter(Models::Credits &credits, Models::Platform::ePlatform platform);
}

namespace Tunnels {
std::vector<Models::AppTunnelInfo> Info(const std::vector<Partout::Models::TunnelSnapshot> &snapshots);
}
}

namespace Passepartout::Paths {
std::filesystem::path FromUtf8(const std::string &value);
}

namespace Passepartout::Files {
inline constexpr std::size_t MaxTextBytes = 1024 * 1024;

std::string ReadText(const std::filesystem::path &path, std::size_t max_bytes = MaxTextBytes);
}

namespace Passepartout::AtomicFile {
void Write(const std::filesystem::path &path, const std::string &content);
}

namespace Passepartout::Issues {
std::string Subject(const Models::Issue &issue);
std::string Body(const Models::Issue &issue, const std::string &text);
}

namespace Passepartout::Changelogs {
std::vector<Models::ChangelogEntry> Parse(const std::string &text);
}
