// SPDX-FileCopyrightText: 2027 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include "PackageConstants.h"
#include <partout.h>
#include <chrono>
#include <string>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.System.Threading.h>

namespace Passepartout {
class LogFlusher final {
public:
    LogFlusher(const char *fileName, std::chrono::seconds interval) noexcept : interval_(interval) {
        try {
            const auto local = winrt::Windows::Storage::ApplicationData::Current().LocalFolder().Path();
            path_ = winrt::to_string(local) + "\\" APP_LOGS_DIRECTORY "\\" + fileName;
        } catch (...) {
            // Unavailable storage must not prevent startup.
        }
    }

    LogFlusher(const LogFlusher &) = delete;
    LogFlusher &operator=(const LogFlusher &) = delete;

    const std::string &Path() const noexcept { return path_; }

    void Start() noexcept {
        if (path_.empty() || timer_) return;
        partout_log_flush(path_.c_str());
        try {
            timer_ = winrt::Windows::System::Threading::ThreadPoolTimer::CreatePeriodicTimer(
                [path = path_](auto const &) { partout_log_flush(path.c_str()); }, interval_);
        } catch (...) {
            // Still flush on shutdown if the timer is unavailable.
        }
    }

    ~LogFlusher() {
        try {
            if (timer_) timer_.Cancel();
        } catch (...) {}
        if (!path_.empty()) partout_log_flush(path_.c_str());
    }

private:
    const std::chrono::seconds interval_;
    std::string path_;
    winrt::Windows::System::Threading::ThreadPoolTimer timer_{nullptr};
};
} // namespace Passepartout
