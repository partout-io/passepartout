// SPDX-FileCopyrightText: 2027 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "../../src/windows/shared/ProfileConfiguration.h"
#include <cassert>

int main() {
    using namespace Passepartout::ProfileConfiguration;
    winrt::init_apartment();
    for (const auto text : {"", "  ", "Not JSON", "Büro & <Office> ]]>", "a\nb", R"({"foo":42})"}) {
        assert(Decode(Encode(text)) == text);
    }
    assert(Decode(L"<PartoutProfile>A &amp; B</PartoutProfile>") == "A & B");
    for (const auto invalid : {L"<Other/>", L"<PartoutProfile>", L"<!DOCTYPE PartoutProfile><PartoutProfile/>"}) {
        try {
            Decode(invalid);
            assert(false);
        } catch (const winrt::hresult_invalid_argument &) {}
    }
}
