// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

namespace Passepartout {
namespace Models {
struct AppConstants;
}

namespace Constants {
const Models::AppConstants &Load();
}

// Frontend-specific defaults. Shared product values belong to
// the generated AppConstants model instead.
struct CrossConstantsType {
    struct App final {
        std::string name = "Passepartout";
        std::string version_number = PASSEPARTOUT_APP_VERSION;
        int build_number = PASSEPARTOUT_APP_BUILD;
        std::wstring activation_window_class = L"Passepartout.FileActivation.1";
        std::uint32_t activation_message_type = 0x50504143;
    } app;
    struct Storage {
        std::string preferences_file = "preferences.json";
        std::wstring preferences_key = L"AppPreferences";
        std::string logs_directory = "logs";
        std::wstring import_directory = L"configuration-imports";
        std::string report_directory_prefix = "passepartout-report-";
    } storage;
    struct Imports {
        std::size_t max_files = 64;
        std::uint32_t max_file_bytes = 1024 * 1024;
        std::size_t max_name_bytes = 4096;
        std::size_t max_activation_bytes = 64 * 1024 * 1024;
        std::size_t max_activation_id_bytes = 128;
    } imports;
    struct Tunnel {
        std::string server_uri = "https://passepartout.profile";
    } tunnel;
    struct CommandLine {
        std::string demo_argument = "--demo";
    } command_line;
};
inline const CrossConstantsType CrossConstants{};
}
