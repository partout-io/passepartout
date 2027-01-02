// SPDX-FileCopyrightText: 2026 Davide De Rosa
// SPDX-License-Identifier: GPL-3.0

#include "LogFilesView.h"
#include "../platform/Presentation.h"
#include "../theme/Theme.h"
#include "../theme/ThemeLongContent.h"
#include "../../strings/Strings.h"
#include <chrono>

namespace Passepartout {
LogFilesView::LogFilesView(wxWindow *parent, DiagnosticsObservable &diagnostics, SettingsPresentation present)
    : wxPanel(parent), diagnostics_(diagnostics), present_(std::move(present)) {
    auto *layout = new wxBoxSizer(wxVERTICAL);
    auto *actions = new wxBoxSizer(wxHORIZONTAL);
    auto *refresh = new wxButton(this, wxID_REFRESH);
    remove_ = new wxButton(this, wxID_DELETE, Localized(StringKey::GlobalActionsDelete));
    purge_ = new wxButton(this, wxID_ANY, Localized(StringKey::ViewsDiagnosticsRowsRemoveTunnelLogs));
    actions->Add(refresh);
    actions->AddStretchSpacer();
    actions->Add(remove_, 0, wxRIGHT, Theme::Spacing(this));
    actions->Add(purge_);
    layout->Add(actions, 0, wxEXPAND | wxALL, Theme::Spacing(this));
    list_ = new ThemeList(this, wxDV_MULTIPLE);
    list_->SetName(Localized(StringKey::ViewsDiagnosticsSectionsTunnel));
    list_->AppendTextColumn(Localized(StringKey::GlobalNounsName), wxDATAVIEW_CELL_INERT, FromDIP(280));
    list_->AppendTextColumn(Localized(StringKey::GlobalNounsDate), wxDATAVIEW_CELL_INERT, FromDIP(180));
    layout->Add(list_, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, Theme::Spacing(this));
    SetSizer(layout);
    refresh->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { Reload(); });
    remove_->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { Remove(false); });
    purge_->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { Remove(true); });
    list_->Bind(wxEVT_DATAVIEW_SELECTION_CHANGED, [this](wxDataViewEvent &) {
        remove_->Enable(list_->GetSelectedItemsCount() > 0);
    });
    list_->Bind(wxEVT_DATAVIEW_ITEM_ACTIVATED, [this](wxDataViewEvent &) { Open(); });
    Reload();
}

void LogFilesView::Reload() {
    try {
        files_ = diagnostics_.AvailableLogs();
        list_->DeleteAllItems();
        for (const auto &[date, path] : files_) {
            const auto time = std::chrono::system_clock::to_time_t(
                std::chrono::time_point_cast<std::chrono::system_clock::duration>(
                    date - std::filesystem::file_time_type::clock::now() + std::chrono::system_clock::now()
                )
            );
            wxVector<wxVariant> row;
            row.push_back(wxString::FromUTF8(path.filename().string()));
            row.push_back(wxDateTime(time).Format());
            list_->AppendItem(row);
        }
        remove_->Enable(false);
        purge_->Enable(!files_.empty());
    } catch (...) {
        PresentError(this, AppError::FromCurrentException());
    }
}

void LogFilesView::Open() {
    const auto row = list_->GetSelectedRow();
    if (row == wxNOT_FOUND) return;
    try {
        const auto &file = files_.at(row).second;
        const auto title = wxString::FromUTF8(file.filename().string());
        const auto content = wxString::FromUTF8(diagnostics_.ReadLog(file));
        present_(title, [title, content](wxWindow *parent) {
            return new ThemeLongContent(parent, title, content);
        });
    } catch (...) {
        PresentError(this, AppError::FromCurrentException());
    }
}

void LogFilesView::Remove(bool all) {
    wxDataViewItemArray selected;
    list_->GetSelections(selected);
    if (!all && selected.empty()) return;
    wxMessageDialog dialog(this, Localized(StringKey::ThemeConfirmationMessage),
        Localized(StringKey::GlobalActionsDelete), wxOK | wxCANCEL | wxCANCEL_DEFAULT | wxICON_WARNING);
    dialog.SetOKCancelLabels(Localized(StringKey::ThemeConfirmationOk), Localized(StringKey::ThemeConfirmationCancel));
    if (dialog.ShowModal() != wxID_OK) return;
    try {
        if (all) {
            diagnostics_.PurgeLogs();
        } else {
            for (const auto &item : selected) diagnostics_.DeleteLog(files_.at(list_->ItemToRow(item)).second);
        }
    } catch (...) {
        PresentError(this, AppError::FromCurrentException());
    }
    Reload();
}
}
