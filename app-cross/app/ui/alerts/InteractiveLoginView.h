// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include "../theme/ThemeDetailView.h"
#include "../../../shared/business/models/InteractiveLogin.h"

namespace Passepartout {
class InteractiveLoginView final : public ThemeDetailView {
public:
    InteractiveLoginView(wxWindow *parent, InteractiveLogin &login);
};
}
