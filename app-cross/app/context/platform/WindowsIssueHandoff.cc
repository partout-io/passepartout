// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "../../../shared/context/Storage.h"
#include "../../../shared/context/CrossConstants.h"
#include "../../../shared/business/extensions/Models+Business.h"
#include "SettingsResources.h"
#include <random>
#include <windows.h>
#include <mapi.h>
#include <winrt/base.h>

namespace Passepartout {
bool ReviewIssue(const std::string &recipient_address, const Models::Issue &issue, const CrossConstantsType &constants) {
    const auto module = LoadLibraryExW(L"mapi32.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!module) return false;
    struct Library {
        HMODULE module;
        ~Library() {
            FreeLibrary(module);
        }
    } library{module};
    const auto send = reinterpret_cast<LPMAPISENDMAILW>(GetProcAddress(module, "MAPISendMailW"));
    if (!send) return false;
    std::random_device random;
    std::filesystem::path directory;
    for (int attempt = 0; attempt < 20; ++attempt) {
        auto candidate = TemporaryDirectory() /
            (constants.storage.report_directory_prefix + std::to_string(random()) + "-" + std::to_string(random()));
        if (std::filesystem::create_directory(candidate)) {
            directory = std::move(candidate);
            break;
        }
    }
    if (directory.empty()) throw StorageException(StorageException::Code::Write);
    struct Cleanup {
        std::filesystem::path directory;
        ~Cleanup() {
            std::error_code ignored;
            std::filesystem::remove_all(directory, ignored);
        }
    } cleanup{directory};
    auto recipient = std::wstring(winrt::to_hstring("SMTP:" + recipient_address));
    auto subject = std::wstring(winrt::to_hstring(Issues::Subject(issue, constants.app.name)));
    auto body = std::wstring(winrt::to_hstring(Issues::Body(issue, IssueTemplateResource)));
    MapiRecipDescW address{};
    address.ulRecipClass = MAPI_TO;
    address.lpszAddress = recipient.data();
    std::vector<std::wstring> paths;
    for (const auto &attachment : issue.attachments) {
        const auto filename = Paths::FromUtf8(attachment.filename);
        if (filename.empty() || filename.has_parent_path() || filename == "." || filename == "..") {
            throw StorageException(StorageException::Code::InvalidFile);
        }
        const auto path = directory / filename;
        AtomicFile::Write(path, attachment.content);
        paths.push_back(path.wstring());
    }
    std::vector<MapiFileDescW> files;
    for (auto &path : paths) {
        MapiFileDescW file{};
        file.nPosition = static_cast<ULONG>(-1);
        file.lpszPathName = path.data();
        files.push_back(file);
    }
    MapiMessageW message{};
    message.lpszSubject = subject.data();
    message.lpszNoteText = body.data();
    message.nRecipCount = 1;
    message.lpRecips = &address;
    message.nFileCount = static_cast<ULONG>(files.size());
    message.lpFiles = files.data();
    // MAPI_DIALOG is mandatory: the user reviews and decides whether to send.
    const auto result = send(0, 0, &message, MAPI_DIALOG | MAPI_LOGON_UI, 0);
    return result == SUCCESS_SUCCESS || result == MAPI_E_USER_ABORT;
}
}
