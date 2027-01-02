// SPDX-FileCopyrightText: 2027 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include "ProfileListView.h"

namespace Passepartout {
class MainView final : public ATL::CWindowImpl<MainView>, public WTL::CMessageFilter {
public:
    DECLARE_WND_CLASS_EX(L"Passepartout.MainView", 0, COLOR_BTNFACE)

    int Run(const wchar_t *title, int show);

    BEGIN_MSG_MAP(MainView)
        MSG_WM_CREATE(OnCreate)
        COMMAND_ID_HANDLER(ExitId, OnExit)
        MSG_WM_SIZE(OnSize)
        MSG_WM_SETFOCUS(OnSetFocus)
        MSG_WM_GETMINMAXINFO(OnGetMinMaxInfo)
        MESSAGE_HANDLER(WM_DPICHANGED, OnDpiChanged)
        MSG_WM_DESTROY(OnDestroy)
    END_MSG_MAP()

private:
    enum { ExitId = 100, ImportId, SettingsId, HelpId };
    BOOL PreTranslateMessage(MSG *message) override;
    void UpdateFonts();
    int OnCreate(LPCREATESTRUCT);
    LRESULT OnExit(WORD, WORD, HWND, BOOL &);
    void OnSize(UINT, SIZE size);
    void OnSetFocus(HWND);
    void OnGetMinMaxInfo(LPMINMAXINFO limits);
    LRESULT OnDpiChanged(UINT, WPARAM, LPARAM bounds, BOOL &);
    void OnDestroy();

    WTL::CAccelerator accelerators_;
    WTL::CFont font_;
    ProfileListView profiles_;
    WTL::CButton import_, remove_;
};
} // namespace Passepartout
