// SPDX-FileCopyrightText: 2027 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include <atlbase.h>
#include <atlapp.h>
#include <atlwin.h>
#include <atlctrls.h>

namespace Passepartout {
class ProfileListView final : public ATL::CWindowImpl<ProfileListView, WTL::CListViewCtrl> {
public:
    DECLARE_WND_SUPERCLASS(L"Passepartout.ProfileListView", WC_LISTVIEWW)

    HWND Create(HWND parent);

    BEGIN_MSG_MAP(ProfileListView)
        DEFAULT_REFLECTION_HANDLER()
    END_MSG_MAP()
};
} // namespace Passepartout
