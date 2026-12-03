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
AppError::AppError(Models::AppErrorCode::eAppErrorCode value) : code{value} {}

bool AppError::IsCancellation() const {
    return partout && partout->Code().value == Partout::Models::PartoutErrorCode::operationCancelled;
}

std::string AppError::DiagnosticCode() const {
    // Only schema-owned codes are logged; parser details and native causes stay private.
    if (partout) return std::string(PartoutCodePrefix) + partout->Code().ToString();
    return std::string(AppCodePrefix) + code.ToString();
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
    AppError result;
    result.reason = cause;
    if (!cause) return result;
    try {
        std::rethrow_exception(cause);
    } catch (const AppError &error) {
        return error;
    } catch (const ProfileManagerException &error) {
        switch (error.code) {
            case ProfileManagerException::Code::NotFound:
                result.code.value = Models::AppErrorCode::notFound;
                break;
        }
    } catch (const ProfileException &error) {
        switch (error.code) {
            case ProfileException::Code::BinaryConfiguration:
                result.code.value = Models::AppErrorCode::binaryFile;
                break;
            case ProfileException::Code::EmptyName:
                result.code.value = Models::AppErrorCode::emptyProfileName;
                break;
            case ProfileException::Code::InvalidId:
                result.code.value = Models::AppErrorCode::invalidField;
                break;
        }
    } catch (const HttpClientException &error) {
        switch (error.code) {
            case HttpClientException::Code::PermissionDenied:
                result.code.value = Models::AppErrorCode::permissionDenied;
                break;
            case HttpClientException::Code::RateLimit:
                result.code.value = Models::AppErrorCode::rateLimit;
                break;
            case HttpClientException::Code::RequestFailed:
                result.code.value = Models::AppErrorCode::urlRequestFailed;
                break;
        }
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
