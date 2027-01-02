// SPDX-FileCopyrightText: 2027 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "ProfileConfiguration.h"
#include <partout/shared/Json.h>
#include <windows.h>
#include <winrt/Windows.Data.Xml.Dom.h>

namespace {
namespace Xml = winrt::Windows::Data::Xml::Dom;
constexpr wchar_t RootElement[] = L"PartoutProfile";
constexpr size_t ProfileIdLength = 36;
constexpr size_t MaxProfileBytes = 1024 * 1024;
// XML escaping can expand each ampersand to five characters.
constexpr size_t MaxConfigurationLength = 5 * MaxProfileBytes + 128;

void CheckProfile(const Partout::Models::TaggedProfile &profile) {
    if (profile.id.size() != ProfileIdLength || profile.id.find('\0') != std::string::npos || profile.name.empty() ||
        profile.name.find('\0') != std::string::npos) {
        throw winrt::hresult_invalid_argument();
    }
    const auto guid = L"{" + winrt::to_hstring(profile.id) + L"}";
    GUID parsed{};
    if (FAILED(CLSIDFromString(guid.c_str(), &parsed))) throw winrt::hresult_invalid_argument();
}
} // namespace

namespace Passepartout::ProfileConfiguration {
winrt::hstring Encode(const Partout::Models::TaggedProfile &profile) {
    CheckProfile(profile);
    const auto json = profile.ToJson().Encode();
    if (json.size() > MaxProfileBytes) throw winrt::hresult_invalid_argument();
    const Xml::XmlDocument xml;
    const auto root = xml.CreateElement(RootElement);
    root.InnerText(winrt::to_hstring(json));
    xml.AppendChild(root);
    return xml.GetXml();
}

Partout::Models::TaggedProfile Decode(const winrt::hstring &configuration) try {
    if (configuration.empty() || configuration.size() > MaxConfigurationLength) {
        throw winrt::hresult_invalid_argument();
    }
    const Xml::XmlLoadSettings options;
    options.ProhibitDtd(true);
    options.ResolveExternals(false);
    options.MaxElementDepth(2);
    const Xml::XmlDocument xml;
    xml.LoadXml(configuration, options);
    const auto root = xml.DocumentElement();
    if (!root || root.TagName() != RootElement) throw winrt::hresult_invalid_argument();
    const auto json = winrt::to_string(root.InnerText());
    if (json.size() > MaxProfileBytes) throw winrt::hresult_invalid_argument();
    auto profile = Partout::Models::TaggedProfile::FromJson(Partout::Json::Parse(json));
    CheckProfile(profile);
    return profile;
} catch (...) {
    // XML and JSON parser errors may contain credentials.
    throw winrt::hresult_invalid_argument(L"Missing or invalid PartoutProfile configuration.");
}
} // namespace Passepartout::ProfileConfiguration
