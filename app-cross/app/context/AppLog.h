// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include <partout/Log.h>
#include <string>

namespace Passepartout::AppLog {
enum class Level { debug, info, error };
enum class Category { core, tunnel, profiles };
void Append(Level level, Category category, const std::string &message) noexcept;
bool LogsPrivateData();
std::string Live();
std::filesystem::path File(const std::filesystem::path &data_root, const std::string &filename);
std::filesystem::path TunnelFile(const std::filesystem::path &data_root, const std::string &filename);
void Configure(const std::filesystem::path &file, const Partout::Models::LogOptions &options, bool private_data) noexcept;
void Update(Partout::Models::LogLevel level, bool private_data) noexcept;
void Flush() noexcept;
}
