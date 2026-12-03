// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "HttpClient.h"

namespace Passepartout {
HttpClientException::HttpClientException(Code value, std::exception_ptr cause) : code(value), reason(cause) {}

const char *HttpClientException::what() const noexcept {
    return "HTTP request failed";
}
}
