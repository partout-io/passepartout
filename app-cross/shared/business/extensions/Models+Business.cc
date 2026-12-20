// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "Models+Business.h"
#include <partout.h>
#include <algorithm>
#include <cctype>
#include <fstream>
#include <type_traits>
#include <stdexcept>
#include <limits>
#include <cmath>
#ifdef _WIN32
#include <windows.h>
#include <system_error>
#else
#include <fcntl.h>
#include <unistd.h>
#endif
#include <cerrno>
#include <cstdio>
#include <random>
#include <regex>
#include <sstream>
#include <iomanip>

namespace {
#ifdef _WIN32
std::wstring WideString(const std::string &value) {
    using Passepartout::StorageException;
    if (value.empty()) return {};
    if (value.size() > static_cast<std::size_t>((std::numeric_limits<int>::max)())) {
        throw StorageException(StorageException::Code::InvalidFile);
    }
    const auto length = static_cast<int>(value.size());
    const auto size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), length, nullptr, 0);
    if (!size) throw StorageException(StorageException::Code::InvalidFile, {static_cast<int>(GetLastError()), std::system_category()});
    std::wstring native(size, L'\0');
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), length, native.data(), size)) {
        throw StorageException(StorageException::Code::InvalidFile, {static_cast<int>(GetLastError()), std::system_category()});
    }
    return native;
}
#endif

std::string LowerName(std::string name) {
    // Fold ASCII case without modifying UTF-8 multibyte sequences.
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) {
        return static_cast<char>(c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c);
    });
    return name;
}

double LastUpdate(const Passepartout::Profile &profile) {
    if (profile.userInfo && profile.userInfo->IsObject()) {
        const auto value = profile.userInfo->Find(Passepartout::Profiles::LastUpdateKey);
        if (value) {
            if (value->IsNumber()) return value->Get<double>();
            if (value->IsString()) {
                try {
                    std::size_t length;
                    const auto text = value->Get<std::string>();
                    const auto number = std::stod(text, &length);
                    if (length == text.size() && std::isfinite(number)) return number;
                } catch (...) {}
            }
        }
    }
    return -std::numeric_limits<double>::infinity();
}
}

using Passepartout::Models::AppTunnelInfo;
using Passepartout::Models::ProfileTransfer;

std::string Passepartout::Profiles::ConfigurationName(const std::filesystem::path &path) {
    const auto name = path.stem().u8string();
    return std::string(reinterpret_cast<const char *>(name.data()), name.size());
}

std::optional<Passepartout::InteractiveLogin> Passepartout::Profiles::InteractiveLoginFor(const Profile &profile) {
    for (const auto &tagged : profile.modules) {
        const auto *openvpn = std::get_if<Partout::Models::TaggedModuleOpenVpn>(&tagged);
        if (!openvpn) continue;
        const auto &module = openvpn->value;
        if (std::find(profile.activeModulesIds.begin(), profile.activeModulesIds.end(), module.id) == profile.activeModulesIds.end()) continue;
        const auto &saved = module.credentials;
        const bool missing = !saved || (saved->username.empty() && saved->password.empty());
        if (!module.requiresInteractiveCredentials.value_or(false) &&
            !(module.configuration && (module.configuration->staticChallenge.value_or(false) ||
                (module.configuration->authUserPass.value_or(false) && missing)))) continue;
        Passepartout::InteractiveLogin login{};
        login.original = profile;
        if (saved) {
            login.credentials.username = saved->username;
            // FIXME: ###, Support unimplemented features later
            // Restore together with removing OTP suppression in the VPN plugin:
            // login.needs_otp = saved->otpMethod.value != Partout::Models::OpenVpnCredentialsOTPMethod::none;
            login.needs_otp = false;
        }
        // Start every password prompt empty; login.original still holds the saved password.
        // FIXME: ###, Retain the password
        // When restoring append/encode OTP, use the saved base password from
        // login.original; the prompt response must populate credentials.otp instead.
        return login;
    }
    return std::nullopt;
}

void Passepartout::Profiles::Sort(std::vector<Profile> &profiles) {
    std::sort(profiles.begin(), profiles.end(), [](const auto &a, const auto &b) {
        const auto left = LowerName(a.name);
        const auto right = LowerName(b.name);
        if (left != right) return left < right;
        const auto left_date = LastUpdate(a);
        const auto right_date = LastUpdate(b);
        if (left_date != right_date) return left_date > right_date;
        return a.id < b.id;
    });
}

Passepartout::StorageException::StorageException(Code value, std::error_code error, std::exception_ptr cause)
    : code(value), native(error), reason(cause) {}

Passepartout::ProfileException::ProfileException(Code value, std::exception_ptr cause) : code(value), reason(cause) {}

void Passepartout::Profiles::Validate(const Profile &profile) {
    if (profile.name.empty()) throw ProfileException(ProfileException::Code::EmptyName);
}

bool Passepartout::Profiles::NamesEqual(const std::string &a, const std::string &b) {
#ifdef _WIN32
    // Match WinRTTunnelStrategy's ordinal comparison, including non-ASCII names.
    return CompareStringOrdinal(WideString(a).c_str(), -1, WideString(b).c_str(), -1, TRUE) == CSTR_EQUAL;
#else
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](unsigned char x, unsigned char y) {
        return std::tolower(x) == std::tolower(y);
    });
#endif
}

Passepartout::TunnelException::TunnelException(Code value, std::exception_ptr cause)
    : code(value), reason(cause) {}

namespace Passepartout {
Models::AppPreferences Preferences::Defaults() {
    Models::AppPreferences preferences{};
    preferences.dnsFallsBack = true;
    preferences.cryptoBackend = PartoutCryptoMbedTLS;
    return preferences;
}

Models::AppPreferences Preferences::FromJson(const Partout::Json &data) {
    if (!data.IsObject()) throw StorageException(StorageException::Code::Encoding);
    const auto defaults = Defaults();
    auto merged = defaults.ToJson();
    merged.Merge(data);
    auto preferences = Models::AppPreferences::FromJson(merged);
    preferences.cryptoBackend = defaults.cryptoBackend;
    return preferences;
}

void Credits::Sort(Models::Credits &credits) {
    const auto by_name = [](const auto &left, const auto &right) {
        return LowerName(left.name) < LowerName(right.name);
    };
    std::stable_sort(credits.licenses.begin(), credits.licenses.end(), by_name);
    std::stable_sort(credits.notices.begin(), credits.notices.end(), by_name);
}

void Credits::Filter(Models::Credits &credits, Models::Platform::ePlatform platform) {
    auto &licenses = credits.licenses;
    licenses.erase(std::remove_if(licenses.begin(), licenses.end(), [platform](const auto &license) {
        return license.platforms && std::none_of(license.platforms->begin(), license.platforms->end(), [platform](const auto &value) {
            return value.value == platform;
        });
    }), licenses.end());
}
}

std::vector<AppTunnelInfo> Passepartout::Tunnels::Info(const std::vector<Partout::Models::TunnelSnapshot> &snapshots) {
    using Connection = Partout::Models::ConnectionStatus;
    std::vector<AppTunnelInfo> result;
    for (const auto &snapshot : snapshots) {
        AppTunnelInfo info{};
        info.id = snapshot.id;
        info.isEnabled = snapshot.isEnabled;
        info.onDemand = snapshot.onDemand;
        if (snapshot.environment) {
            ProfileTransfer transfer{};
            transfer.received = snapshot.environment->dataCount.received;
            transfer.sent = snapshot.environment->dataCount.sent;
            info.transfer = transfer;
            info.lastErrorCode = snapshot.environment->lastErrorCode;
        }
        switch (snapshot.status.value) {
            case Partout::Models::TunnelStatus::inactive:
                info.status.value = Status::disconnected;
                break;
            case Partout::Models::TunnelStatus::activating:
                info.status.value = Status::connecting;
                break;
            case Partout::Models::TunnelStatus::active:
                info.status.value = Status::connected;
                // Like Swift's TunnelStatus.considering, only refine an active OS tunnel.
                if (snapshot.environment) {
                    switch (snapshot.environment->connectionStatus.value) {
                        case Connection::connecting: info.status.value = Status::connecting; break;
                        case Connection::disconnecting: info.status.value = Status::disconnecting; break;
                        case Connection::disconnected: info.status.value = Status::disconnected; break;
                        default: break;
                    }
                }
                break;
            case Partout::Models::TunnelStatus::deactivating:
                info.status.value = Status::disconnecting;
                break;
            default:
                throw TunnelException(TunnelException::Code::InvalidStatus);
        }
        result.push_back(std::move(info));
    }
    return result;
}

namespace Passepartout::Paths {
std::filesystem::path FromUtf8(const std::string &value) {
#ifdef _WIN32
    return std::filesystem::path(WideString(value));
#else
    return std::filesystem::path(value);
#endif
}
}

namespace Passepartout {
std::string Files::ReadText(const std::filesystem::path &path, std::size_t max_bytes) {
    using Code = StorageException::Code;
    const auto status = std::filesystem::status(path);
    if (!std::filesystem::exists(status)) throw StorageException(Code::Missing);
    if (!std::filesystem::is_regular_file(status)) throw StorageException(Code::InvalidFile);
    errno = 0;
    std::ifstream input(path, std::ios::binary);
    if (!input) throw StorageException(Code::Read, {errno, std::generic_category()});

    // Bound the actual read even if the file grows after opening.
    std::string content;
    char buffer[8192];
    while (input.read(buffer, sizeof(buffer)) || input.gcount() > 0) {
        const auto count = static_cast<std::size_t>(input.gcount());
        if (count > max_bytes - content.size())
            throw StorageException(Code::TooLarge);
        content.append(buffer, count);
    }
    if (input.bad() || !input.eof()) throw StorageException(Code::Read);
    if (content.empty()) throw StorageException(Code::Empty);
    if (content.find('\0') != std::string::npos) throw StorageException(Code::Binary);
    return content;
}

void AtomicFile::Write(const std::filesystem::path &path, const std::string &content) {
    std::random_device random;
    std::ostringstream uuid;
    uuid << std::hex << std::setfill('0');
    for (int i = 0; i < 16; ++i) {
        if (i == 4 || i == 6 || i == 8 || i == 10) uuid << '-';
        auto byte = random() & 0xff;
        if (i == 6) byte = (byte & 0x0f) | 0x40;
        if (i == 8) byte = (byte & 0x3f) | 0x80;
        uuid << std::setw(2) << byte;
    }
    const auto temporary = path.parent_path() / (uuid.str() + ".tmp");
    // Never delete the destination before replacement; failure leaves the last
    // committed file intact. The caller serializes writes to the same path.
#ifdef _WIN32
    const auto last_error = [] { return std::error_code(static_cast<int>(GetLastError()), std::system_category()); };
    HANDLE file = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                             FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) throw StorageException(StorageException::Code::Write, last_error());
    DWORD written = 0;
    std::error_code failure;
    if (!WriteFile(file, content.data(), static_cast<DWORD>(content.size()), &written, nullptr))
        failure = last_error();
    else if (written != content.size()) failure = std::make_error_code(std::errc::io_error);
    else if (!FlushFileBuffers(file)) failure = last_error();
    if (!CloseHandle(file) && !failure) failure = last_error();
    if (!failure && !MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        failure = last_error();
    if (failure) {
        DeleteFileW(temporary.c_str());
        throw StorageException(StorageException::Code::Write, failure);
    }
#else
    const int file = open(temporary.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
    if (file < 0) throw StorageException(StorageException::Code::Write, {errno, std::generic_category()});
    std::size_t offset = 0;
    while (offset < content.size()) {
        const auto written = write(file, content.data() + offset, content.size() - offset);
        if (written < 0 && errno == EINTR) continue;
        if (written == 0) errno = EIO;
        if (written <= 0) break;
        offset += static_cast<std::size_t>(written);
    }
    int failure = offset == content.size() && fsync(file) == 0 ? 0 : errno;
    if (close(file) != 0 && !failure) failure = errno;
    if (!failure && rename(temporary.c_str(), path.c_str()) != 0) failure = errno;
    if (failure) {
        unlink(temporary.c_str());
        throw StorageException(StorageException::Code::Write, {failure, std::generic_category()});
    }
#endif
}

}

namespace Passepartout {
std::string Issues::Subject(const Models::Issue &issue) {
    return issue.appLine.value_or("Passepartout");
}

std::string Issues::Body(const Models::Issue &issue, const std::string &text) {
    std::ostringstream products;
    products << '[';
    for (size_t index = 0; index < issue.purchasedProducts.size(); ++index) {
        if (index) products << ", ";
        products << std::quoted(issue.purchasedProducts[index]);
    }
    products << ']';
    const std::regex placeholder(R"(\$([A-Za-z]+))");
    std::string body;
    size_t offset = 0;
    for (auto it = std::sregex_iterator(text.begin(), text.end(), placeholder);
         it != std::sregex_iterator(); ++it) {
        const auto &match = *it;
        body.append(text, offset, match.position() - offset);
        const auto field = match[1].str();
        if (field == "comment") body += issue.comment;
        else if (field == "appLine") body += issue.appLine.value_or("unknown");
        else if (field == "osLine") body += issue.osLine;
        else if (field == "deviceLine") body += issue.deviceLine.value_or("unknown");
        else if (field == "purchasedProducts") body += products.str();
        else body += match.str();
        offset = match.position() + match.length();
    }
    body.append(text, offset, std::string::npos);
    return body;
}
}

namespace Passepartout::Changelogs {
std::vector<Models::ChangelogEntry> Parse(const std::string &text) {
    std::vector<Models::ChangelogEntry> entries;
    std::istringstream lines(text);
    std::string line;
    int32_t index = 0;
    while (std::getline(lines, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        const auto id = index++;
        if (line.compare(0, 2, "* ") != 0) continue;
        std::istringstream words(line.substr(2));
        std::vector<std::string> components;
        std::string word;
        while (words >> word) components.push_back(word);
        Models::ChangelogEntry entry{};
        entry.id = id;
        if (components.size() >= 2) {
            const auto &last = components.back();
            if (last.size() > 3 && last.compare(0, 2, "(#") == 0 && last.back() == ')') {
                try {
                    const auto number = last.substr(2, last.size() - 3);
                    std::size_t count = 0;
                    const auto issue = std::stoi(number, &count);
                    if (count == number.size()) {
                        entry.issue = issue;
                        components.pop_back();
                    }
                } catch (const std::invalid_argument &) {
                } catch (const std::out_of_range &) {}
            }
        }
        for (const auto &component : components) {
            if (!entry.comment.empty()) entry.comment += " ";
            entry.comment += component;
        }
        entries.push_back(std::move(entry));
    }
    return entries;
}
}

namespace Passepartout::Profiles {
Models::AppProfileHeader Header(const Profile &profile) {
    Models::AppProfileHeader header{};
    header.id = profile.id;
    header.name = profile.name;
    header.fingerprint = profile.id;
    if (profile.userInfo && profile.userInfo->IsObject()) {
        const auto fingerprint = profile.userInfo->Find(Profiles::FingerprintKey);
        if (fingerprint && fingerprint->IsString())
            header.fingerprint = fingerprint->Get<std::string>();
    }
    for (const auto &module : profile.modules) {
        std::visit([&](const auto &value) {
            Partout::Models::ModuleType type;
            std::string id;
            if constexpr (std::is_same_v<std::decay_t<decltype(value)>, Partout::Models::TaggedModuleCustom>) {
                type = value.value.innerType;
                if (value.value.json.IsObject()) {
                    const auto field = value.value.json.Find("id");
                    if (field && field->IsString()) id = field->template Get<std::string>();
                }
            } else {
                type = Partout::Models::ModuleType::FromJson(value.type);
                id = value.value.id;
            }
            header.moduleTypes.push_back(type);
            if (!header.primaryModuleType && !id.empty() &&
                std::find(profile.activeModulesIds.begin(), profile.activeModulesIds.end(), id)
                    != profile.activeModulesIds.end()) header.primaryModuleType = type;
        }, module);
    }
    if (!header.primaryModuleType && !header.moduleTypes.empty())
        header.primaryModuleType = header.moduleTypes.front();
    for (const auto &type : header.moduleTypes) {
        if (!header.primaryModuleType || type != *header.primaryModuleType)
            header.secondaryModuleTypes.push_back(type);
    }
    return header;
}
}
