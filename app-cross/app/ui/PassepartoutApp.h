// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include <wx/wx.h>
#include <wx/snglinst.h>
#include "../context/AppContext.h"
#include "../platform/FileActivation.h"

class PassepartoutApp final : public wxApp {
public:
    explicit PassepartoutApp(const Passepartout::CrossConstantsType &constants = Passepartout::CrossConstants)
        : constants_(constants) {}
    bool OnInit() override;
    int OnExit() override;
private:
    const Passepartout::CrossConstantsType constants_;
    std::unique_ptr<wxSingleInstanceChecker> instance_;
    std::unique_ptr<Passepartout::AppContext> context_;
    std::unique_ptr<Passepartout::FileActivation> activation_;
};
