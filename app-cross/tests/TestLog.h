// SPDX-FileCopyrightText: 2026 Davide De Rosa
// SPDX-License-Identifier: GPL-3.0
#pragma once
#include <partout/shared/Log.h>
#include <chrono>
#include <filesystem>

namespace Passepartout::Tests {
// Stop logging workers before destroying the temporary log directory.
class TestLog final {
public:
    TestLog() : directory_(std::filesystem::temp_directory_path() /
        ("passepartout-test-log-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))) {
        Partout::Log::Configure(directory_ / "app.log");
    }

    ~TestLog() {
        try {
            Partout::Log::Flush();
        } catch (...) {}
        std::error_code error;
        std::filesystem::remove_all(directory_, error);
    }

    TestLog(const TestLog &) = delete;
    TestLog &operator=(const TestLog &) = delete;
private:
    std::filesystem::path directory_;
};
}
