// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include "../models/InteractiveLogin.h"
#include <optional>
#include <exception>
#include <stdexcept>
#include <partout/models/TaggedProfile.h>
#include <filesystem>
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
class ProfileException final : public std::exception {
public:
    enum class Code {
        BinaryConfiguration,
        EmptyName,
        InvalidId
    };

    Code code;
    std::exception_ptr reason;

    explicit ProfileException(Code code, std::exception_ptr reason = {});
};

using ConfigBundle = std::map<Models::ConfigFlag::eConfigFlag, Models::ConfigBundleConfig>;
using ConfigFlags = std::map<Models::ConfigFlag::eConfigFlag, Partout::Json>;
using Profile = Partout::Models::TaggedProfile;
using Status = Models::AppProfileStatus::eAppProfileStatus;

namespace Profiles {
Models::AppProfileHeader Header(const Profile &profile);
inline constexpr const char LastUpdateKey[] = "lastUpdate";
inline constexpr const char FingerprintKey[] = "fingerprint";
void Validate(const Profile &profile);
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

class BinaryFile final : public std::runtime_error {
public:
    BinaryFile() : std::runtime_error("The file contains null bytes.") {}
};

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
