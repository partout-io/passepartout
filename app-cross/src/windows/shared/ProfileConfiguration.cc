// SPDX-FileCopyrightText: 2027 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "ProfileConfiguration.h"
#include <cstdlib>
#include <memory>
#include <partout.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Data.Xml.Dom.h>

namespace Passepartout::ProfileConfiguration {
namespace {
namespace Xml = winrt::Windows::Data::Xml::Dom;
namespace Json = winrt::Windows::Data::Json;
constexpr wchar_t RootElement[] = L"PartoutProfile";
constexpr size_t MaxTextBytes = 1024 * 1024;
// XML escaping can expand each ampersand to five characters.
constexpr size_t MaxConfigurationLength = 5 * MaxTextBytes + 128;

std::string ImportProfile(const std::string &text) {
    std::unique_ptr<char, decltype(&std::free)> json(
        partout_import_profile(text.c_str(), nullptr, nullptr, nullptr), &std::free);
    if (!json) throw ABIException();
    return DecodeException::PayloadOrThrow(json.get());
}
} // namespace

std::string DecodeException::PayloadOrThrow(const char *json) try {
    const auto envelope = Json::JsonObject::Parse(winrt::to_hstring(json));
    const auto code = envelope.GetNamedValue(L"code", nullptr);
    if (code && code.ValueType() != Json::JsonValueType::Null) {
        throw DecodeException(json, winrt::to_string(code.GetString()));
    }
    return winrt::to_string(envelope.GetNamedObject(L"payload").Stringify());
} catch (const winrt::hresult_error &) {
    throw DecodeException(json);
}

winrt::hstring Encode(std::string_view text) {
    if (text.size() > MaxTextBytes || text.find('\0') != std::string_view::npos) {
        throw winrt::hresult_invalid_argument();
    }
    const auto profile = ImportProfile(std::string(text));
    if (profile.size() > MaxTextBytes) throw winrt::hresult_invalid_argument();
    const Xml::XmlDocument xml;
    const auto root = xml.CreateElement(RootElement);
    root.InnerText(winrt::to_hstring(profile));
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
