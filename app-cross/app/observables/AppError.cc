// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "AppError.h"
#include "../business/managers/ProfileManager.h"
#include "../business/strategy/HttpClient.h"
#include <system_error>
#include <stdexcept>
#include <string_view>

namespace {
constexpr std::string_view AppCodePrefix = "App.";
constexpr std::string_view PartoutCodePrefix = "Partout.";
}

namespace Passepartout {
AppError::AppError(Models::AppErrorCode::eAppErrorCode value, std::exception_ptr cause)
    : code_{value}, cause_(cause) {}

Models::AppErrorCode AppError::Code() const {
    return code_;
}

std::exception_ptr AppError::Cause() const {
    return cause_;
}

std::optional<Partout::PartoutError> AppError::PartoutError() const {
    if (!cause_) return {};
    try {
        std::rethrow_exception(cause_);
    } catch (const Partout::PartoutError &error) {
        return error;
    } catch (...) {
        return {};
    }
}

bool AppError::IsCancellation() const {
    if (!cause_) return false;
    try {
        std::rethrow_exception(cause_);
    } catch (const Partout::PartoutError &error) {
        return error.Code().value == Partout::Models::PartoutErrorCode::operationCancelled;
    } catch (const std::system_error &error) {
        return error.code() == std::errc::operation_canceled;
    } catch (...) {
        return false;
    }
}

std::string AppError::DiagnosticCode() const {
    // Only schema-owned codes are logged; parser details and native causes stay private.
    if (const auto native = PartoutError()) return std::string(PartoutCodePrefix) + native->Code().ToString();
    return std::string(AppCodePrefix) + code_.ToString();
}

std::optional<Models::AppErrorCode> AppError::ParseCode(const std::string &code) {
    if (code.compare(0, AppCodePrefix.size(), AppCodePrefix) != 0) return {};
    try {
        return Models::AppErrorCode::FromString(code.substr(AppCodePrefix.size()));
    } catch (const std::invalid_argument &) {
        return {};
    }
}

AppError AppError::FromException(std::exception_ptr cause) {
    AppError result(Models::AppErrorCode::other, cause);
    if (!cause) return result;
    try {
        std::rethrow_exception(cause);
    } catch (const AppError &error) {
        return error;
    } catch (const ProfileManagerException &error) {
        switch (error.code) {
            case ProfileManagerException::Code::NotFound:
                result.code_.value = Models::AppErrorCode::notFound;
                break;
        }
    } catch (const ProfileException &error) {
        switch (error.code) {
            case ProfileException::Code::BinaryConfiguration:
                result.code_.value = Models::AppErrorCode::binaryFile;
                break;
            case ProfileException::Code::EmptyName:
                result.code_.value = Models::AppErrorCode::emptyProfileName;
                break;
            case ProfileException::Code::InvalidId:
                result.code_.value = Models::AppErrorCode::invalidField;
                break;
        }
    } catch (const HttpClientException &error) {
        switch (error.code) {
            case HttpClientException::Code::PermissionDenied:
                result.code_.value = Models::AppErrorCode::permissionDenied;
                break;
            case HttpClientException::Code::RateLimit:
                result.code_.value = Models::AppErrorCode::rateLimit;
                break;
            case HttpClientException::Code::RequestFailed:
                result.code_.value = Models::AppErrorCode::urlRequestFailed;
                break;
        }
    } catch (const Partout::PartoutError &) {
        result.code_.value = Models::AppErrorCode::partout;
    } catch (const std::system_error &error) {
        if (error.code() == std::errc::permission_denied) result.code_.value = Models::AppErrorCode::permissionDenied;
        else if (error.code() == std::errc::timed_out) result.code_.value = Models::AppErrorCode::timeout;
    } catch (...) {}
    return result;
}
}
