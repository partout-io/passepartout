// SPDX-FileCopyrightText: 2027 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "../../src/windows/shared/ProfileConfiguration.h"
#include <cassert>
#include <winrt/Windows.Data.Json.h>

int main() {
    using namespace Passepartout::ProfileConfiguration;
    winrt::init_apartment();
    try {
        DecodeException::ThrowIfError("malformed");
        assert(false);
    } catch (const DecodeException &error) {
        assert(!error.Code());
        assert(error.Envelope() == "malformed");
    }
    const auto text = R"({
        "id":"00000000-0000-4000-8000-000000000001",
        "name":"Büro & <Office> ]]>",
        "modules":[],
        "activeModulesIds":[]
    })";
    assert(Decode(Encode(text)) == text);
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
