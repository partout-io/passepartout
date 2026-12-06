// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include "ChangelogEntry.h"
#include <string>
#include <stdexcept>
#include <vector>

namespace Passepartout {
class InvalidReleaseResponse final : public std::runtime_error {
public:
    InvalidReleaseResponse() : std::runtime_error("Invalid release response.") {}
};

class VersionCheckerStrategy {
public:
    virtual ~VersionCheckerStrategy() = default;
    virtual std::string LatestVersion() = 0;
    virtual std::vector<Models::ChangelogEntry> FetchChangelog(const std::string &build) = 0;
    virtual void Cancel() noexcept = 0;
};
}
