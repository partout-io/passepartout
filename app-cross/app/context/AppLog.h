// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include <partout/Log.h>
#include <functional>
#include <string>

namespace Passepartout::AppLog {
enum class Level { debug, info, error };
enum class Category { core, tunnel, profiles, partout };
using Sink = std::function<void(Level, Category, const std::string &)>;

// Empty selects native persistence. Returns the previous sink for restoration.
// Replacement waits for active writes; sinks must not reenter Append or SetSink.
Sink SetSink(Sink sink);
void Append(Level level, Category category, const std::string &message) noexcept;
std::string Live(bool include_private_data = true);
std::filesystem::path File(const std::filesystem::path &data_root, const std::string &filename);
void Configure(const std::filesystem::path &file, const Partout::Models::LogOptions &options, bool private_data) noexcept;
void Update(Partout::Models::LogLevel level, bool private_data) noexcept;
void Flush() noexcept;
}
