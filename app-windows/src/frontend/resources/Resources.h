// SPDX-FileCopyrightText: 2027 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once

#define IDR_MAIN 101
#define IDM_IMPORT 40001
#define IDM_SETTINGS 40002
#define IDM_EXIT 40003
#define IDM_HELP 40004

#define IDS_SEARCH_ICON 100
#define IDS_CLEAR_ICON 101
#define IDS_ICON_FONT 102

#define IDS_APP_NAME 200
#define IDS_VERSION 201
#define IDS_IMPORT_FILE 202
#define IDS_DELETE_PROFILE 203
#define IDS_SEARCH 204
#define IDS_PROFILES 205
#define IDS_NAME 206
#define IDS_STATUS 207
#define IDS_NO_PROFILES 208
#define IDS_NO_MATCHES 209
#define IDS_UNKNOWN_CONTAINER 213
#define IDS_OUTSIDE_CONTAINER 214

#ifndef RC_INVOKED
#include <windows.h>
#include <string>

namespace Passepartout {
inline std::wstring Localized(UINT id) {
    const wchar_t *text = nullptr;
    const int length = LoadStringW(GetModuleHandleW(nullptr), id, reinterpret_cast<LPWSTR>(&text), 0);
    return length ? std::wstring(text, length) : std::wstring{};
}
} // namespace Passepartout
#endif
