// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "Theme.h"
#ifdef __WXMSW__
#include "../platform/ThemeSwitchRenderer.h"
#endif
#include "AppIconResource.h"
#include <wx/imagpng.h>
#include <wx/mstream.h>
#include <wx/settings.h>
#include <wx/artprov.h>
#include <wx/bmpbndl.h>
namespace {
wxIcon WindowIcon(wxWindow *window, const wxArtID &art, const wxString &fallback_svg) {
    const int metric = wxSystemSettings::GetMetric(wxSYS_SMALLICON_X, window);
    const int size = metric > 0 ? metric : window->FromDIP(16);
    auto icon = wxArtProvider::GetIcon(art, wxART_FRAME_ICON, wxSize(size, size));
    if (icon.IsOk()) return icon;
    const auto colour = wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOWTEXT).GetAsString(wxC2S_HTML_SYNTAX);
    const auto svg = wxString::Format(fallback_svg, colour);
    const auto bundle = wxBitmapBundle::FromSVG(svg.utf8_str(), wxSize(size, size));
    if (bundle.IsOk()) icon.CopyFromBitmap(bundle.GetBitmap(wxSize(size, size)));
    return icon;
}
}

using Passepartout::Theme;

wxIcon Theme::AppIcon(wxWindow *window, int size_dip) {
    wxMemoryInputStream stream(AppIconData, sizeof(AppIconData));
    wxPNGHandler decoder;
    wxImage image;
    if (!decoder.LoadFile(&image, stream)) return {};
    const auto fallback = window->FromDIP(16);
    const auto width = size_dip ? window->FromDIP(size_dip) : wxSystemSettings::GetMetric(wxSYS_SMALLICON_X, window);
    const auto height = size_dip ? window->FromDIP(size_dip) : wxSystemSettings::GetMetric(wxSYS_SMALLICON_Y, window);
    image.Rescale(width > 0 ? width : fallback, height > 0 ? height : fallback,
                  wxIMAGE_QUALITY_HIGH);
    wxIcon icon;
    icon.CopyFromBitmap(wxBitmap(image));
    return icon;
}



wxIcon Theme::SettingsIcon(wxWindow *window) {
    return WindowIcon(window, "preferences-system",
        R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24"><path fill="%s" fill-rule="evenodd" d="M19.500 12.000 L21.808 13.951 L21.239 15.827 L18.236 16.167 L17.303 17.303 L17.556 20.315 L15.827 21.239 L13.463 19.356 L12.000 19.500 L10.049 21.808 L8.173 21.239 L7.833 18.236 L6.697 17.303 L3.685 17.556 L2.761 15.827 L4.644 13.463 L4.500 12.000 L2.192 10.049 L2.761 8.173 L5.764 7.833 L6.697 6.697 L6.444 3.685 L8.173 2.761 L10.537 4.644 L12.000 4.500 L13.951 2.192 L15.827 2.761 L16.167 5.764 L17.303 6.697 L20.315 6.444 L21.239 8.173 L19.356 10.537 Z M16 12 A4 4 0 1 0 8 12 A4 4 0 1 0 16 12 Z"/></svg>)svg");
}

wxIcon Theme::ProfileIcon(wxWindow *window) {
    return WindowIcon(window, wxART_NORMAL_FILE,
        R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24"><g fill="none" stroke="%s" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M5 3h9l5 5v13H5z M14 3v5h5 M8 12h8 M8 16h8"/></g></svg>)svg");
}

int Theme::Spacing(wxWindow *window, Space space) {
    constexpr int unit = 6;
    switch (space) {
        case Space::SectionContent: return window->FromDIP(unit);
        case Space::Columns: return window->FromDIP(4 * unit);
        case Space::Row:
        case Space::Section: return window->FromDIP(2 * unit);
    }
    return window->FromDIP(2 * unit);
}

void Theme::Apply(wxWindow *window, Background background) {
    const auto update = [window, background] {
        const bool content = background == Background::Content;
        window->SetBackgroundColour(wxSystemSettings::GetColour(content ? wxSYS_COLOUR_WINDOW : wxSYS_COLOUR_BTNFACE));
        window->SetForegroundColour(wxSystemSettings::GetColour(content ? wxSYS_COLOUR_WINDOWTEXT : wxSYS_COLOUR_BTNTEXT));
        window->Refresh();
    };
    update();
    window->Bind(wxEVT_SYS_COLOUR_CHANGED, [update](wxSysColourChangedEvent &event) {
        update();
        event.Skip();
    });
}

void Theme::SecondaryText(wxWindow *window) {
    window->SetForegroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT));
    window->Bind(wxEVT_SYS_COLOUR_CHANGED, [window](wxSysColourChangedEvent &event) {
        window->SetForegroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT));
        window->Refresh();
        event.Skip();
    });
}

void Theme::Monospace(wxWindow *window) {
    const auto inherited = window->GetFont();
    // Request a scalable monospace family at the inherited UI text size.
    // The legacy ANSI fixed stock font may select a small bitmap face.
    auto font = wxFont(wxFontInfo(inherited.GetFractionalPointSize())
        .Family(wxFONTFAMILY_TELETYPE)
        .Weight(inherited.GetWeight())
        .Style(inherited.GetStyle()));
    window->SetFont(font);
}

wxDataViewRenderer *Theme::SwitchRenderer(const wxString &on_label, const wxString &off_label) {
#ifdef __WXMSW__
    return new ThemeSwitchRenderer(on_label, off_label);
#else
    wxUnusedVar(on_label);
    wxUnusedVar(off_label);
    return new wxDataViewToggleRenderer("bool", wxDATAVIEW_CELL_ACTIVATABLE, wxALIGN_CENTER);
#endif
}

wxActivityIndicator *Theme::ProgressView(wxWindow *parent) {
    auto *indicator = new wxActivityIndicator(parent, wxID_ANY);
    // Buffer background erasure and dot painting together where supported.
    indicator->SetDoubleBuffered(true);
    return indicator;
}

wxStaticText *Theme::EmptyMessage(wxWindow *parent, const wxString &message) {
    return new wxStaticText(parent, wxID_ANY, message, wxDefaultPosition, wxDefaultSize, wxALIGN_CENTER);
}
