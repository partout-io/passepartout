// SPDX-FileCopyrightText: 2027 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "../../src/windows/shared/ProfileConfiguration.h"
#include <cassert>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>

int main() {
    using namespace Passepartout::ProfileConfiguration;
    winrt::init_apartment();
    for (const auto invalid : {"malformed", "{}", R"({"payload":null})"}) {
        try {
            DecodeException::PayloadOrThrow(invalid);
            assert(false);
        } catch (const DecodeException &error) {
            assert(!error.Code());
            assert(error.Envelope() == invalid);
        }
    }
    const auto text = R"({
        "id":"00000000-0000-4000-8000-000000000001",
        "name":"Büro & <Office> ]]>",
        "modules":[],
        "activeModulesIds":[]
    })";
    const auto roundTrip = [](std::string_view input) {
        return winrt::Windows::Data::Json::JsonObject::Parse(winrt::to_hstring(Decode(Encode(input))));
    };
    const auto profile = roundTrip(text);
    assert(profile.GetNamedString(L"id") == L"00000000-0000-4000-8000-000000000001");
    assert(profile.GetNamedString(L"name") == L"Büro & <Office> ]]>");
    assert(profile.GetNamedNumber(L"version") > 0);
    assert(profile.GetNamedArray(L"modules").Size() == 0);
    assert(profile.GetNamedArray(L"activeModulesIds").Size() == 0);

    const auto imported = roundTrip(R"({"type":"IP","value":{"id":"00000000-0000-4000-8000-000000000002","mtu":1350}})");
    assert(imported.GetNamedString(L"id").size() == 36);
    const auto modules = imported.GetNamedArray(L"modules");
    assert(modules.Size() == 1);
    const auto module = modules.GetObjectAt(0);
    assert(module.GetNamedString(L"type") == L"IP");
    assert(module.GetNamedObject(L"value").GetNamedNumber(L"mtu") == 1350);
    const auto active = imported.GetNamedArray(L"activeModulesIds");
    assert(active.Size() == 1);
    assert(active.GetStringAt(0) == L"00000000-0000-4000-8000-000000000002");
    for (const auto invalid : {"", "  ", "Not JSON", R"({"foo":42})"}) {
        try {
            Encode(invalid);
            assert(false);
        } catch (const DecodeException &error) {
            assert(error.Envelope() == error.what());
            const auto envelope = winrt::Windows::Data::Json::JsonObject::Parse(winrt::to_hstring(error.Envelope()));
            assert(error.Code() && !error.Code()->empty());
            assert(*error.Code() == winrt::to_string(envelope.GetNamedString(L"code")));
            if (std::string_view(invalid) == "Not JSON") {
                assert(envelope.GetNamedObject(L"payload").GetNamedString(L"line") == L"Not JSON");
            }
        }
    }
    assert(Decode(L"<PartoutProfile>A &amp; B</PartoutProfile>") == "A & B");
    for (const auto invalid : {L"<Other/>", L"<PartoutProfile>", L"<!DOCTYPE PartoutProfile><PartoutProfile/>"}) {
        try {
            Decode(invalid);
            assert(false);
        } catch (const winrt::hresult_invalid_argument &) {}
    }
}
