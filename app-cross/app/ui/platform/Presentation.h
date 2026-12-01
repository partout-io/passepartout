// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include "../../strings/Strings.h"
#include <wx/wx.h>
#include "../../business/models/AppError.h"

namespace Passepartout {
void PresentError(wxWindow *parent, const AppError &error, const wxString &title = {});
void UseSystemAppearance(wxApp &app);
void PresentError(wxWindow *parent, StringKey message = StringKey::ErrorsAppOther);
void OpenURL(wxWindow *parent, const std::string &url);
}
