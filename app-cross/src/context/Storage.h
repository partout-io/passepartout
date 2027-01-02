// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include <filesystem>
#include <string>

namespace Passepartout {
struct CrossConstantsType;
namespace Models {
struct AppConstants;
}

#ifdef _WIN32
bool IsPackaged();
#endif
std::filesystem::path DataRoot(std::filesystem::path fallback = {});
std::filesystem::path TemporaryDirectory();

namespace AppLog {
std::filesystem::path File(const std::filesystem::path &data_root, const std::string &filename,
                           const CrossConstantsType &constants);
}

namespace Profiles {
std::filesystem::path Directory(const std::filesystem::path &root, const Models::AppConstants &constants);
}
}
