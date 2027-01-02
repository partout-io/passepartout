// SPDX-FileCopyrightText: 2027 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "ProfileConfiguration.h"
#include <winrt/Windows.Data.Xml.Dom.h>

namespace {
namespace Xml = winrt::Windows::Data::Xml::Dom;
constexpr wchar_t RootElement[] = L"PartoutProfile";
constexpr size_t MaxTextBytes = 1024 * 1024;
// XML escaping can expand each ampersand to five characters.
constexpr size_t MaxConfigurationLength = 5 * MaxTextBytes + 128;
} // namespace

namespace Passepartout::ProfileConfiguration {
winrt::hstring Encode(std::string_view text) {
    if (text.size() > MaxTextBytes || text.find('\0') != std::string_view::npos) {
        throw winrt::hresult_invalid_argument();
    }
    const Xml::XmlDocument xml;
    const auto root = xml.CreateElement(RootElement);
    root.InnerText(winrt::to_hstring(text));
    xml.AppendChild(root);
    return xml.GetXml();
}

std::string Decode(const winrt::hstring &configuration) try {
    if (configuration.empty() || configuration.size() > MaxConfigurationLength) {
        throw winrt::hresult_invalid_argument();
    }
    const Xml::XmlLoadSettings options;
    options.ProhibitDtd(true);
    options.ResolveExternals(false);
    options.ElementContentWhiteSpace(true);
    options.MaxElementDepth(2);
    const Xml::XmlDocument xml;
    xml.LoadXml(configuration, options);
    const auto root = xml.DocumentElement();
    if (!root || root.TagName() != RootElement) throw winrt::hresult_invalid_argument();
    auto text = winrt::to_string(root.InnerText());
    if (text.size() > MaxTextBytes) throw winrt::hresult_invalid_argument();
    return text;
} catch (...) {
    // XML parser errors may contain credentials.
    throw winrt::hresult_invalid_argument(L"Missing or invalid PartoutProfile configuration.");
}
} // namespace Passepartout::ProfileConfiguration
