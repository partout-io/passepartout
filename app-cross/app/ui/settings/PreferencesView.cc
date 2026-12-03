// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "PreferencesView.h"
#include "../extensions/Models+UI.h"
#include "../platform/Presentation.h"

namespace Passepartout {
PreferencesView::PreferencesView(wxWindow *parent, UserPreferencesObservable &preferences) : ThemeDetailView(parent, Presentation::Plain), preferences_(preferences), observer_([this] { UpdateContent(); }) {
    Section(Localized(StringKey::GlobalNounsGeneral));
    if (const auto error = preferences.LoadError()) Message(Errors::LocalizedMessage(*error));
    dns_ = Toggle(Localized(StringKey::ViewsPreferencesDnsFallsBack),
        Localized(StringKey::ViewsPreferencesDnsFallsBackFooter), false
    );
    dns_->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent &) {
        try {
            preferences_.SetDNSFallback(dns_->GetValue());
        } catch (...) {
            UpdateContent();
            PresentError(this, AppError::FromCurrentException());
        }
    });
    observer_.Observe(preferences_.changes);
    UpdateContent();
    Finish();
}

void PreferencesView::UpdateContent() {
    dns_->SetValue(preferences_.Snapshot().dnsFallsBack);
}
}
