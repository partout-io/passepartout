// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "../../app/context/ContextExtensions.h"
#include "CrossConstants.h"
#include <algorithm>
#include <cctype>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#include <appmodel.h>
#include <winrt/Windows.Storage.h>

namespace {
bool Packaged() {
    UINT32 length = 0;
    const auto status = GetCurrentPackageFullName(&length, nullptr);
    if (status == APPMODEL_ERROR_NO_PACKAGE) return false;
    if (status != ERROR_INSUFFICIENT_BUFFER) winrt::throw_hresult(HRESULT_FROM_WIN32(status));
    return true;
}
}
#endif

namespace Passepartout {
std::filesystem::path DataRoot(std::filesystem::path fallback) {
#ifdef _WIN32
    if (Packaged()) {
        const ThreadContext thread(ThreadContext::Mode::any);
        return winrt::Windows::Storage::ApplicationData::Current().LocalFolder().Path().c_str();
    }
#endif
    if (fallback.empty()) throw std::invalid_argument("Missing data root");
    return fallback;
}

std::filesystem::path TemporaryDirectory() {
#ifdef _WIN32
    if (Packaged()) {
        const ThreadContext thread(ThreadContext::Mode::any);
        return winrt::Windows::Storage::ApplicationData::Current().TemporaryFolder().Path().c_str();
    }
#endif
    return std::filesystem::temp_directory_path();
}

std::filesystem::path AppLog::File(
    const std::filesystem::path &data_root, const std::string &filename, const CrossConstantsType &constants
) {
    return data_root / constants.storage.logs_directory / filename;
}

std::filesystem::path Profiles::Directory(
    const std::filesystem::path &root, const Models::AppConstants &constants
) {
    auto name = constants.containers.local;
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    if (name.empty() || name == "." || name == ".." ||
        name.find_first_of("/\\:") != std::string::npos)
        throw StorageException(StorageException::Code::InvalidFile);
    return root / Paths::FromUtf8(name);
}
}
