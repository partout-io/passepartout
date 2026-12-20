// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "OfflineHttpClient.h"

namespace Passepartout {
std::string OfflineHttpClient::Get(const std::string &) {
    throw HttpClientException(HttpClientException::Code::Unavailable);
}

void OfflineHttpClient::Cancel() noexcept {}
}
