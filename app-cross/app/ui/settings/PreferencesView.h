// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include "../theme/ThemeDetailView.h"
#include "../extensions/StateObserver.h"
#include "../../observables/UserPreferencesObservable.h"
#include "../../observables/ConfigObservable.h"
#include "SettingsPresentation.h"

namespace Passepartout {
class PreferencesView final : public ThemeDetailView {
public:
    static const std::vector<Models::ConfigFlag> &AdvancedFlags();
    PreferencesView(wxWindow *parent, UserPreferencesObservable &preferences,
                    ConfigObservable &config, SettingsPresentation present);
private:
    void UpdateContent();
    UserPreferencesObservable &preferences_;
    wxCheckBox *dns_;
    StateObserver observer_;
};
}
