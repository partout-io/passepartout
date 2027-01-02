// SPDX-FileCopyrightText: 2027 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include "ProfileListView.h"
#include <atlmisc.h>
#include <atlcrack.h>

namespace Passepartout {
class MainView final : public ATL::CWindowImpl<MainView> {
public:
    DECLARE_WND_CLASS(L"Passepartout.MainView")

    int Run(const wchar_t *title, int show);

    BEGIN_MSG_MAP(MainView)
        MSG_WM_CREATE(OnCreate)
        MSG_WM_SIZE(OnSize)
        MSG_WM_SETFOCUS(OnSetFocus)
        MSG_WM_GETMINMAXINFO(OnGetMinMaxInfo)
        MESSAGE_HANDLER(WM_DPICHANGED, OnDpiChanged)
        MSG_WM_DESTROY(OnDestroy)
        REFLECT_NOTIFICATIONS()
    END_MSG_MAP()

private:
    int OnCreate(LPCREATESTRUCT);
    void OnSize(UINT, SIZE size);
    void OnSetFocus(HWND);
    void OnGetMinMaxInfo(LPMINMAXINFO limits);
    LRESULT OnDpiChanged(UINT, WPARAM, LPARAM bounds, BOOL &);
    void OnDestroy();

    ProfileListView profiles_;
};
} // namespace Passepartout
