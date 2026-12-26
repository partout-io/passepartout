// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include "../../shared/context/ThreadContext.h"
#include "../../shared/business/extensions/Models+Business.h"
#include "../business/strategy/HttpClient.h"
#include "AppConstants.h"
#include "Issue.h"
#include "Platform.h"
#include <partout/frontend/BaseTunnel.h>
#include <memory>
#include <optional>
#include <string>

namespace Passepartout {
struct CrossConstantsType;

Models::Platform::ePlatform ApplicationPlatform();
Profile ImportProfile(const std::string &text, const std::string &name, const std::optional<std::string> &passphrase = {});
std::unique_ptr<HttpClient> MakeHttpClient(const Models::AppConstants &constants);
std::unique_ptr<Partout::BaseTunnel> MakeTunnel(bool demo, const CrossConstantsType &constants);
bool ReportIssue(const std::string &recipient, const Models::Issue &issue, const CrossConstantsType &constants);
}
