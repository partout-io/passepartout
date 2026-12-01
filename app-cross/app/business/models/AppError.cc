// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "AppError.h"
#include <system_error>

namespace Passepartout {
AppError::AppError(Models::AppErrorCode::eAppErrorCode value) : code{value} {}

const char *AppError::what() const noexcept {
    return "Application operation failed";
}

bool AppError::IsCancellation() const {
    return partout && partout->Code().value == Partout::Models::PartoutErrorCode::operationCancelled;
}

std::string AppError::DiagnosticCode() const {
    if (!partout) return "App." + code.ToString();
    // Only schema-owned codes are logged; parser details and native causes stay private.
    return "Partout." + partout->Code().ToString();
}

AppError AppError::FromException(std::exception_ptr cause) {
    AppError result;
    result.reason = cause;
    if (!cause) return result;
    try {
        std::rethrow_exception(cause);
    } catch (const AppError &error) {
        return error;
    } catch (const Partout::PartoutError &error) {
        result.code.value = Models::AppErrorCode::partout;
        result.partout = error;
        using Code = Partout::Models::PartoutErrorCode;
        switch (error.Code().value) {
            case Code::ioFailure:
                if (error.reason && FromException(error.reason).code.value == Models::AppErrorCode::permissionDenied)
                    result.code.value = Models::AppErrorCode::permissionDenied;
                break;
            case Code::timeout:
                result.code.value = Models::AppErrorCode::timeout;
                break;
            case Code::noActiveModules:
                result.code.value = Models::AppErrorCode::noActiveModules;
                break;
            case Code::invalidField:
                result.code.value = Models::AppErrorCode::invalidField;
                break;
            case Code::unknownImportedModule:
                result.code.value = Models::AppErrorCode::importError;
                break;
            case Code::unhandled:
                result.code.value = Models::AppErrorCode::other;
                break;
            default: break;
        }
    } catch (const std::system_error &error) {
        if (error.code() == std::errc::permission_denied) result.code.value = Models::AppErrorCode::permissionDenied;
        else if (error.code() == std::errc::timed_out) result.code.value = Models::AppErrorCode::timeout;
        else if (error.code() == std::errc::operation_canceled)
            result.partout.emplace(Partout::Models::PartoutErrorCode{Partout::Models::PartoutErrorCode::operationCancelled});
    } catch (...) {}
    return result;
}
}
