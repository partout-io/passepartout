// SPDX-FileCopyrightText: 2026 Davide De Rosa
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include "../../observables/DiagnosticsObservable.h"
#include "../settings/SettingsPresentation.h"
#include "../theme/ThemeList.h"

namespace Passepartout {
class LogFilesView final : public wxPanel {
public:
    LogFilesView(wxWindow *parent, DiagnosticsObservable &diagnostics, SettingsPresentation present);
private:
    void Reload();
    void Open();
    void Remove(bool all);
    DiagnosticsObservable &diagnostics_;
    SettingsPresentation present_;
    ThemeList *list_;
    wxButton *remove_;
    wxButton *purge_;
    std::vector<Partout::Log::FileEntry> files_;
};
}
