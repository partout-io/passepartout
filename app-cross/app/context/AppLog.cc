// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "AppLog.h"
#ifdef _WIN32
#include <roapi.h>
#include <winrt/Windows.Storage.h>
#endif

namespace {
const char *CategoryName(Passepartout::AppLog::Category category) {
    switch (category) {
    case Passepartout::AppLog::Category::core: return "core";
    case Passepartout::AppLog::Category::tunnel: return "tunnel";
    case Passepartout::AppLog::Category::profiles: return "profiles";
    }
    return "unknown";
}

}

namespace Passepartout::AppLog {
std::filesystem::path File(const std::filesystem::path &data_root, const std::string &filename) {
    return data_root / "logs" / filename;
}

std::filesystem::path TunnelFile(const std::filesystem::path &data_root, const std::string &filename) {
#ifdef _WIN32
    const auto result = RoInitialize(RO_INIT_MULTITHREADED);
    if (result != RPC_E_CHANGED_MODE) winrt::check_hresult(result);
    std::filesystem::path root;
    try {
        root = winrt::Windows::Storage::ApplicationData::Current().LocalFolder().Path().c_str();
    } catch (...) {
        // Unpackaged development builds have no tunnel container.
        root = data_root;
    }
    if (SUCCEEDED(result)) RoUninitialize();
    return File(root, filename);
#else
    return File(data_root, filename);
#endif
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

bool LogsPrivateData() {
    return Partout::Log::LogsPrivateData();
}

std::string Live() {
    Flush();
    std::string result;
    for (const auto &line : Partout::Log::Live(0, Partout::Log::MaxLevel())) result += line.message + '\n';
    return result;
}

void Append(Level level, Category category, const std::string &message) noexcept {
    try {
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
