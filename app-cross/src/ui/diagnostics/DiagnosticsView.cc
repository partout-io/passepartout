// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "DiagnosticsView.h"
#include "RuntimeLogView.h"
#include "LogFilesView.h"
#include "../platform/Presentation.h"

namespace Passepartout {
DiagnosticsView::DiagnosticsView(wxWindow *parent, DiagnosticsObservable &diagnostics,
    UserPreferencesObservable &preferences, ProfileObservable &profiles, TunnelObservable &tunnel,
    SettingsPresentation present, std::function<void()> report_issue
) : ThemeDetailView(parent, Presentation::Plain), preferences_(preferences), observer_([this] { RefreshLogging(); }) {
    Section(Localized(StringKey::ViewsDiagnosticsSectionsLive));
    for (const bool tunnel_log : {false, true}) {
        const auto title = Localized(tunnel_log ? StringKey::ViewsDiagnosticsRowsTunnel : StringKey::ViewsDiagnosticsRowsApp);
        ButtonRow(title, [title, tunnel_log, &diagnostics, present] {
            present(title, [&diagnostics, tunnel_log](wxWindow *parent) {
                return new RuntimeLogView(parent, diagnostics, tunnel_log);
            });
        });
    }
    Section({});
    extensive_ = Toggle(Localized(StringKey::ViewsDiagnosticsRowsExtensiveLogging),
        Localized(StringKey::ViewsDiagnosticsRowsExtensiveLoggingSubtitle), false
    );
    extensive_->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent &) {
        try {
            preferences_.SetExtensiveLogging(extensive_->GetValue());
        } catch (...) {
            RefreshLogging();
            PresentError(this, AppError::FromCurrentException());
        }
    });
    privacy_ = Toggle(Localized(StringKey::ViewsDiagnosticsRowsIncludePrivateData),
        Localized(StringKey::ViewsDiagnosticsRowsIncludePrivateDataSubtitle), false
    );
    privacy_->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent &) {
        try {
            preferences_.SetLogsPrivateData(privacy_->GetValue());
        } catch (...) {
            RefreshLogging();
            PresentError(this, AppError::FromCurrentException());
        }
    });
    observer_.Observe(preferences.changes);
    observer_.Observe(profiles.changes);
    observer_.Observe(tunnel.changes);
    RefreshLogging();
    EndSection();
    ButtonRow(Localized(StringKey::ViewsDiagnosticsSectionsTunnel), [&diagnostics, present] {
        present(Localized(StringKey::ViewsDiagnosticsSectionsTunnel), [&diagnostics, present](wxWindow *parent) {
            return new LogFilesView(parent, diagnostics, present);
        });
    });
    ButtonRow(Localized(StringKey::ViewsDiagnosticsReportIssueTitle), std::move(report_issue));
    Finish();
}

void DiagnosticsView::RefreshLogging() {
    const auto snapshot = preferences_.Snapshot();
    privacy_->SetValue(snapshot.logsPrivateData);
    extensive_->SetValue(snapshot.extensiveLogging);
    const bool can_change = preferences_.CanChangeLogging();
    privacy_->Enable(can_change);
    extensive_->Enable(can_change);
    SetToggleSupport(privacy_, Localized(can_change
        ? StringKey::ViewsDiagnosticsRowsIncludePrivateDataSubtitle
        : StringKey::ViewsDiagnosticsRowsIncludePrivateDataDisableProfiles)
    );
    SetToggleSupport(extensive_, Localized(can_change
        ? StringKey::ViewsDiagnosticsRowsExtensiveLoggingSubtitle
        : StringKey::ViewsDiagnosticsRowsIncludePrivateDataDisableProfiles)
    );
}
}
