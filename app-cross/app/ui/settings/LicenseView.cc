// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "LicenseView.h"
#include "../extensions/Models+UI.h"
#include "../../strings/Strings.h"

namespace Passepartout {
LicenseView::LicenseView(wxWindow *parent, CreditsObservable &credits, std::string url, const wxString &title)
    : ThemeLongContent(parent, title, {}), credits_(credits), url_(std::move(url)), observer_([this] { UpdateContent(); }) {
    credits_.LoadLicense(url_);
    observer_.Observe(credits_.changes);
    UpdateContent();
}

void LicenseView::UpdateContent() {
    const auto state = credits_.License(url_);
    const auto text = state.loading ? Localized(StringKey::GlobalNounsLoading) : state.failure
        ? Errors::LocalizedMessage(*state.failure) : wxString::FromUTF8(state.text);
    SetContent(text);
}
}
