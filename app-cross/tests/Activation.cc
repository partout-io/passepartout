// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "business/strategy/ConfigurationFiles.h"
#include "platform/FileActivationInbox.h"
#include "../src/shared/business/extensions/Models+Business.h"
#include "observables/AppError.h"
#include <cassert>
#include <iostream>
#include "Support.h"

using namespace Passepartout;
int main() {
    InitializeTests();
    const auto unicode_path = Paths::FromUtf8("folder/Café 日本語.ovpn");
    assert(Paths::FromUtf8("").empty());
    assert(Profiles::ConfigurationName(unicode_path) == "Café 日本語");
    CrossConstantsType::Imports imports;
    imports.max_files = 2;
    imports.max_file_bytes = 16;
    imports.max_activation_id_bytes = 9;
    FileActivationInbox inbox(imports);
    const auto expect_invalid_id = [&](const std::string &id, StorageException::Code expected) {
        try {
            inbox.Encode(id, MemoryConfigurationFiles({}));
            assert(false);
        } catch (const StorageException &error) {
            assert(error.code == expected);
        }
    };
    expect_invalid_id("", StorageException::Code::Empty);
    expect_invalid_id("request-10", StorageException::Code::TooLarge);
    const MemoryConfigurationFiles files({{"Café 日本語", "line 1\nline 2"}, {"Broken", std::string(1, '\xff')}});
    try {
        inbox.Encode("too-many", MemoryConfigurationFiles(std::vector<ConfigurationSource>(imports.max_files + 1)));
        assert(false);
    } catch (const StorageException &) {
        assert(AppError::FromCurrentException().Code().value == Models::AppErrorCode::invalidField);
    }
    const auto message = inbox.Encode("request-1", files);
    std::shared_ptr<const ConfigurationFiles> owned;
    unsigned activations = 0;
    const auto handler = [&](auto files) {
        owned = std::move(files);
        ++activations;
        return true;
    };
    auto smaller = imports;
    --smaller.max_activation_id_bytes;
    assert(!FileActivationInbox(smaller).Accept(message, handler));
    smaller = imports;
    smaller.max_file_bytes = 12;
    assert(!FileActivationInbox(smaller).Accept(message, handler));
    smaller = imports;
    smaller.max_files = 1;
    assert(!FileActivationInbox(smaller).Accept(message, handler));
    assert(inbox.Accept(message, handler));
    assert(owned->Count() == 1 && owned->SelectionFailures() == 1);
    assert(owned->Read(0).name == "Café 日本語" && owned->Read(0).text == "line 1\nline 2");
    assert(inbox.Accept(message, handler) && activations == 1);
    assert(!inbox.Accept("invalid", handler));
    assert(!inbox.Accept(R"({"version":2,"id":"request-2","files":[],"failures":0})", handler));
    assert(!inbox.Accept(R"({"version":1,"id":"request-2","files":[],"failures":-1})", handler));
    const auto focus = inbox.Encode("request-2", MemoryConfigurationFiles({}));
    assert(!inbox.Accept(focus, [](auto) { return false; }));
    assert(inbox.Accept(focus, handler) && activations == 2 && owned->Count() == 0);
    const MemoryConfigurationFiles invalid({{"Too large", std::string(imports.max_file_bytes + 1, 'x')}});
    assert(inbox.Accept(inbox.Encode("request-3", invalid), handler));
    assert(!owned->Count() && owned->SelectionFailures() == 1);
    std::cout << "Activation copying, Unicode, mixed failures, duplicates and retry passed.\n";
}
