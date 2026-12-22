// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "Strings.h"
#include "../../shared/strings/Catalog.h"
#include <wx/intl.h>

wxString Passepartout::Localized(StringKey key, const wxString &locale) {
    return wxString::FromUTF8(Strings::LocalizedUTF8(key, locale.ToStdString(wxConvUTF8)));
}

wxString Passepartout::Localized(StringKey key) {
    static const auto locale = [] {
        const auto *info = wxLocale::GetLanguageInfo(wxLocale::GetSystemLanguage());
        return info ? info->CanonicalName : wxString("en");
    }();
    return Localized(key, locale);
}
