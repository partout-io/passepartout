// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "AppError.h"
#include "../context/AppLog.h"
#include "../business/managers/ProfileManager.h"
#include "../business/strategy/HttpClient.h"
#include "../business/strategy/VersionCheckerStrategy.h"
#include <system_error>
#include <stdexcept>
#include <string_view>

namespace {
constexpr std::string_view AppCodePrefix = "App.";
constexpr std::string_view PartoutCodePrefix = "Partout.";

using AppCode = Passepartout::Models::AppErrorCode;

AppCode::eAppErrorCode SystemCode(const std::error_code &error, AppCode::eAppErrorCode fallback) {
    if (error == std::errc::permission_denied || error == std::errc::operation_not_permitted ||
        error == std::errc::read_only_file_system) return AppCode::permissionDenied;
    if (error == std::errc::timed_out) return AppCode::timeout;
    if (error == std::errc::no_such_file_or_directory || error == std::errc::not_a_directory)
        return AppCode::notFound;
    if (error == std::errc::io_error || error == std::errc::no_space_on_device) return AppCode::ioFailure;
    return fallback;
}

AppCode::eAppErrorCode StorageCode(const Passepartout::StorageException &error) {
    using Code = Passepartout::StorageException::Code;
    switch (error.code) {
        case Code::Read:
        case Code::Write: return SystemCode(error.native, AppCode::ioFailure);
        case Code::Missing: return AppCode::notFound;
        case Code::Binary:
        case Code::Encoding: return AppCode::encoding;
        case Code::InvalidFile:
        case Code::Empty:
        case Code::TooLarge:
        case Code::InvalidIdentity: return AppCode::invalidField;
    }
    return AppCode::ioFailure;
}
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
    } catch (const HttpClientException &error) {
        return error.code == HttpClientException::Code::Cancelled;
    } catch (const StorageException &error) {
        return error.native == std::errc::operation_canceled;
    } catch (const std::system_error &error) {
        return error.code() == std::errc::operation_canceled;
    } catch (...) {
        return false;
    }
}

std::string AppError::DiagnosticCode() const {
    // Only schema-owned codes are logged; parser details and native causes stay private.
    if (code_.value == Models::AppErrorCode::partout) {
        if (const auto native = PartoutError()) return std::string(PartoutCodePrefix) + native->Code().ToString();
    }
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

std::optional<AppError> AppError::FromRequestException(std::exception_ptr cause) {
    if (!cause) return {};
    const auto error = FromException(cause);
    if (!error.IsCancellation()) return error;
    AppLog::Append(AppLog::Level::info, AppLog::Category::core, "HTTP operationCancelled");
    return {};
}

AppError AppError::FromCurrentProfileException() {
    auto error = FromCurrentException();
    if (error.code_.value == Models::AppErrorCode::partout) {
        const auto native = error.PartoutError();
        if (native && native->Code().value == Partout::Models::PartoutErrorCode::conflict)
            error.code_.value = Models::AppErrorCode::existingProfileName;
    }
    return error;
}

AppError AppError::FromException(std::exception_ptr cause) {
    AppError result(Models::AppErrorCode::other, cause);
    if (!cause) return result;
    try {
        std::rethrow_exception(cause);
    } catch (const AppError &error) {
        return error;
    } catch (const StorageException &error) {
        result.code_.value = StorageCode(error);
    } catch (const ProfileManagerException &error) {
        switch (error.code) {
            case ProfileManagerException::Code::NotLoaded:
            case ProfileManagerException::Code::AlreadyImported:
                result.code_.value = AppCode::importError;
                break;
            case ProfileManagerException::Code::Changed:
                result.code_.value = AppCode::invalidField;
                break;
            case ProfileManagerException::Code::NotFound:
                result.code_.value = AppCode::notFound;
                break;
        }
    } catch (const ProfileException &error) {
        switch (error.code) {
            case ProfileException::Code::BinaryConfiguration:
                result.code_.value = AppCode::binaryFile;
                break;
            case ProfileException::Code::EmptyName:
                result.code_.value = AppCode::emptyProfileName;
                break;
            case ProfileException::Code::NotFound:
                result.code_.value = AppCode::notFound;
                break;
            case ProfileException::Code::InvalidId:
                result.code_.value = AppCode::invalidField;
                break;
        }
    } catch (const TunnelException &error) {
        switch (error.code) {
            case TunnelException::Code::InvalidStatus:
                result.code_.value = AppCode::unexpectedResponse;
                break;
        }
    } catch (const VersionCheckerException &error) {
        switch (error.code) {
            case VersionCheckerException::Code::InvalidReleaseResponse:
                result.code_.value = AppCode::unexpectedResponse;
                break;
        }
    } catch (const HttpClientException &error) {
        switch (error.code) {
            case HttpClientException::Code::Cancelled:
                // IsCancellation handles this cause without publishing a failure.
                break;
            case HttpClientException::Code::PermissionDenied:
                result.code_.value = AppCode::permissionDenied;
                break;
            case HttpClientException::Code::RateLimit:
                result.code_.value = AppCode::rateLimit;
                break;
            case HttpClientException::Code::UnexpectedResponse:
                result.code_.value = AppCode::unexpectedResponse;
                break;
            case HttpClientException::Code::Unavailable:
                result.code_.value = AppCode::urlRequestUnavailable;
                break;
            case HttpClientException::Code::Timeout:
                result.code_.value = AppCode::timeout;
                break;
            case HttpClientException::Code::RequestFailed:
                result.code_.value = AppCode::urlRequestFailed;
                break;
        }
    } catch (const Partout::PartoutError &) {
        result.code_.value = AppCode::partout;
    } catch (const std::filesystem::filesystem_error &error) {
        result.code_.value = SystemCode(error.code(), AppCode::ioFailure);
    } catch (const std::system_error &error) {
        result.code_.value = SystemCode(error.code(), AppCode::other);
    } catch (...) {}
    return result;
}
}
