// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "RuntimeLogView.h"
#include "../../strings/Strings.h"

namespace Passepartout {
RuntimeLogView::RuntimeLogView(wxWindow *parent, DiagnosticsObservable &diagnostics, bool tunnel)
    : ThemeLongContent(parent, Localized(tunnel ? StringKey::ViewsDiagnosticsRowsTunnel : StringKey::ViewsDiagnosticsRowsApp), {}) {
    const auto log = tunnel ? diagnostics.TunnelLog() : std::optional(diagnostics.ApplicationLog());
    SetContent(log ? wxString::FromUTF8(*log) : Localized(StringKey::ViewsDiagnosticsRuntimeUnavailable));
}
}
