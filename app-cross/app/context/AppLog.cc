// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "AppLog.h"
#include <mutex>
#include <utility>

namespace {
std::mutex sink_mutex;
Passepartout::AppLog::Sink sink;

const char *CategoryName(Passepartout::AppLog::Category category) {
    switch (category) {
    case Passepartout::AppLog::Category::core: return "core";
    case Passepartout::AppLog::Category::tunnel: return "tunnel";
    case Passepartout::AppLog::Category::profiles: return "profiles";
    case Passepartout::AppLog::Category::partout: return "partout";
    }
    return "unknown";
}

}

namespace Passepartout::AppLog {
std::filesystem::path File(const std::filesystem::path &data_root, const std::string &filename) {
    return data_root / "logs" / filename;
}

void Configure(const std::filesystem::path &file, const Partout::Models::LogOptions &options, bool private_data) noexcept {
    try {
        Partout::Log::Configure(file, options, private_data);
    } catch (...) {}
}

void Update(Partout::Models::LogLevel level, bool private_data) noexcept {
    try {
        Partout::Log::Update(level, private_data);
    } catch (...) {}
}

void Flush() noexcept {
    try {
        Partout::Log::Flush();
    } catch (...) {}
}

std::string Live(bool include_private_data) {
    if (!include_private_data && Partout::Log::LogsPrivateData()) return {};
    Flush();
    std::string result;
    for (const auto &line : Partout::Log::Live(0, Partout::Log::MaxLevel())) result += line.message + '\n';
    return result;
}

Sink SetSink(Sink replacement) {
    std::lock_guard lock(sink_mutex);
    return std::exchange(sink, std::move(replacement));
}

void Append(Level level, Category category, const std::string &message) noexcept {
    try {
        std::lock_guard lock(sink_mutex);
        if (sink) {
            sink(level, category, message);
            return;
        }
        using LogLevel = Partout::Models::LogLevel;
        const LogLevel severity{level == Level::error ? LogLevel::error :
            level == Level::info ? LogLevel::info : LogLevel::debug};
        Partout::Models::LogContext context{};
        context.category = CategoryName(category);
        Partout::Log::Append(severity, context, message);
    } catch (...) {
        // Diagnostics must not affect the operation being observed.
    }
}
}
