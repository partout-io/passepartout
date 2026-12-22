// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "CrossConstants.h"
#include "AppConstants.h"
#include "AppConstantsResource.h"

namespace Passepartout {
const Models::AppConstants &Constants::Load() {
    static const auto constants = Models::AppConstants::FromJson(Partout::Json::Parse(AppConstantsResource));
    return constants;
}
}
