// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include "AppErrorCode.h"
#include <partout/shared/PartoutError.h>
#include <exception>

namespace Passepartout {
class AppError final : public std::exception {
public:
    explicit AppError(Models::AppErrorCode::eAppErrorCode code = Models::AppErrorCode::other, std::exception_ptr cause = {});
    Models::AppErrorCode Code() const;
    std::exception_ptr Cause() const;
    std::optional<Partout::PartoutError> PartoutError() const;
    const std::optional<std::string> &ConnectionErrorCode() const {
        return connection_error_code_;
    }

    void SetConnectionErrorCode(const std::string &code) {
        connection_error_code_ = code;
    }

    bool IsCancellation() const;
    std::string DiagnosticCode() const;
    static std::optional<Models::AppErrorCode> ParseCode(const std::string &code);
    static std::optional<AppError> FromRequestException(std::exception_ptr cause);
    static AppError FromException(std::exception_ptr reason);
    static AppError FromCurrentProfileException();

    static AppError FromCurrentException() {
        return FromException(std::current_exception());
    }
private:
    Models::AppErrorCode code_;
    std::exception_ptr cause_;
    std::optional<std::string> connection_error_code_;
};
}
