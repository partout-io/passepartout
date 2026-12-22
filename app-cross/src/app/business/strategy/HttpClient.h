// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include <memory>
#include <exception>
#include <string>

namespace Passepartout {
class HttpClientException final : public std::exception {
public:
    enum class Code {
        PermissionDenied,
        RateLimit,
        RequestFailed,
        Unavailable,
        UnexpectedResponse,
        Timeout,
        Cancelled
    };

    Code code;
    std::exception_ptr reason;

    explicit HttpClientException(Code code, std::exception_ptr reason = {});
};

class HttpClient {
public:
    virtual ~HttpClient() = default;
    virtual std::string Get(const std::string &url) = 0;
    // Permanent cancellation, callable from the owner's shutdown thread.
    virtual void Cancel() noexcept = 0;
};
}
