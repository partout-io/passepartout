// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include "AppErrorCode.h"
#include <partout/PartoutError.h>
#include <exception>
#include <vector>

namespace Passepartout {
class AppError final : public std::exception {
public:
    Models::AppErrorCode code;
    std::optional<Partout::PartoutError> partout;
    std::exception_ptr reason;
    std::optional<Partout::Models::ModuleType> module_type;
    std::vector<AppError> failures;

    explicit AppError(Models::AppErrorCode::eAppErrorCode code = Models::AppErrorCode::other);
    bool IsCancellation() const;
    std::string DiagnosticCode() const;
    static std::optional<Models::AppErrorCode> ParseCode(const std::string &code);
    static AppError FromException(std::exception_ptr reason);

    static AppError FromCurrentException() {
        return FromException(std::current_exception());
    }
};
}
