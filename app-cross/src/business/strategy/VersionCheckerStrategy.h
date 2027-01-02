// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include "ChangelogEntry.h"
#include <string>
#include <exception>
#include <vector>

namespace Passepartout {
class VersionCheckerException final : public std::exception {
public:
    enum class Code {
        InvalidReleaseResponse
    };

    Code code;
    std::exception_ptr reason;

    explicit VersionCheckerException(Code code, std::exception_ptr reason = {});
};

class VersionCheckerStrategy {
public:
    virtual ~VersionCheckerStrategy() = default;
    virtual std::string LatestVersion() = 0;
    virtual std::vector<Models::ChangelogEntry> FetchChangelog(const std::string &build) = 0;
    virtual void Cancel() noexcept = 0;
};
}
