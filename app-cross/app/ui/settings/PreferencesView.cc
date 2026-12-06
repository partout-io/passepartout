// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "PreferencesView.h"
#include "../extensions/Models+UI.h"
#include "../platform/Presentation.h"
#include <wx/choicdlg.h>
#include <algorithm>

namespace Passepartout {
namespace {
using Preference = UserPreferencesObservable::ConfigFlagPreference;

bool Contains(const std::vector<Models::ConfigFlag> &flags, Models::ConfigFlag flag) {
    return std::find(flags.begin(), flags.end(), flag) != flags.end();
}

class PreferencesAdvancedView final : public ThemeDetailView {
public:
    PreferencesAdvancedView(wxWindow *parent, UserPreferencesObservable &preferences, ConfigObservable &config)
        : ThemeDetailView(parent), preferences_(preferences), config_(config), observer_([this] { UpdateContent(); }) {
#ifndef NDEBUG
        const bool can_override = true;
#else
        const bool can_override = false;
#endif
        Section(Localized(can_override ? StringKey::GlobalNounsAdvanced : StringKey::GlobalActionsAllow));
        for (const auto flag : PreferencesView::AdvancedFlags()) {
            const auto title = wxString::FromUTF8(flag.ToString());
            if (can_override) {
                auto *button = ButtonRow(title, [this, flag, title] {
                    const auto choices = Choices();
                    wxSingleChoiceDialog dialog(this, title, Localized(StringKey::GlobalNounsAdvanced), choices);
                    dialog.SetSelection(Selection(flag));
                    if (dialog.ShowModal() != wxID_OK) return;
                    Save([&] { preferences_.SetConfigFlagPreference(flag, static_cast<Preference>(dialog.GetSelection())); });
                });
                pickers_.push_back({flag, button});
            } else {
                auto *toggle = Toggle(title, {}, false);
                toggle->Bind(wxEVT_CHECKBOX, [this, flag, toggle](wxCommandEvent &) {
                    Save([&] { preferences_.SetConfigFlagAllowed(flag, toggle->GetValue()); });
                });
                toggles_.push_back({flag, toggle});
            }
        }
        Message(Localized(can_override ? StringKey::ViewsPreferencesAdvancedOverrideFooter : StringKey::ViewsPreferencesAdvancedRemoteFooter), TextStyle::Secondary);
        observer_.Observe(preferences_.changes);
        observer_.Observe(config_.changes);
        UpdateContent();
        Finish();
    }
private:
    wxArrayString Choices() const {
        return {Localized(StringKey::ViewsPreferencesAdvancedOverridePickerRemote),
                Localized(StringKey::GlobalActionsEnable), Localized(StringKey::GlobalActionsDisable)};
    }
    int Selection(Models::ConfigFlag flag) const {
        const auto preferences = preferences_.Snapshot().experimental;
        if (Contains(preferences.ignoredConfigFlags, flag)) return 2;
        return Contains(preferences.enabledConfigFlags, flag) ? 1 : 0;
    }
    wxString Status(Models::ConfigFlag flag) const {
        return Localized(config_.Snapshot().flags.count(flag.value) ? StringKey::GlobalNounsEnabled : StringKey::GlobalNounsDisabled);
    }
    void Save(const std::function<void()> &edit) {
        try { edit(); }
        catch (...) {
            UpdateContent();
            PresentError(this, AppError::FromCurrentException());
        }
    }
    void UpdateContent() {
        const auto ignored = preferences_.Snapshot().experimental.ignoredConfigFlags;
        for (const auto &[flag, toggle] : toggles_) {
            toggle->SetValue(!Contains(ignored, flag));
            SetToggleSupport(toggle, Status(flag));
        }
        const auto choices = Choices();
        for (const auto &[flag, button] : pickers_) {
            button->SetLabel(wxString::FromUTF8(flag.ToString()) + ": " + choices[Selection(flag)] + " (" + Status(flag) + ")");
        }
        Layout();
    }
    UserPreferencesObservable &preferences_;
    ConfigObservable &config_;
    std::vector<std::pair<Models::ConfigFlag, wxCheckBox *>> toggles_;
    std::vector<std::pair<Models::ConfigFlag, wxButton *>> pickers_;
    StateObserver observer_;
};
}

const std::vector<Models::ConfigFlag> &PreferencesView::AdvancedFlags() {
    static const std::vector<Models::ConfigFlag> flags;
    // static const std::vector<Models::ConfigFlag> flags{
    //     {Models::ConfigFlag::appNotWorking}
    // };
    return flags;
}

PreferencesView::PreferencesView(wxWindow *parent, UserPreferencesObservable &preferences, ConfigObservable &config, SettingsPresentation present) : ThemeDetailView(parent, Presentation::Plain), preferences_(preferences), observer_([this] { UpdateContent(); }) {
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
    if (!AdvancedFlags().empty()) {
        ContentLink(Localized(StringKey::GlobalNounsAdvanced), [present, &preferences, &config] {
            present(Localized(StringKey::GlobalNounsAdvanced), [&](wxWindow *parent) {
                return new PreferencesAdvancedView(parent, preferences, config);
            });
        });
    }
    observer_.Observe(preferences_.changes);
    UpdateContent();
    Finish();
}

void PreferencesView::UpdateContent() {
    dns_->SetValue(preferences_.Snapshot().dnsFallsBack);
}
}
