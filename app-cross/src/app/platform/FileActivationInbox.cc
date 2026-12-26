// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "../../shared/business/extensions/Models+Business.h"
#include "../business/strategy/ConfigurationFiles.h"
#include "FileActivationInbox.h"
#include <partout/shared/Json.h>

namespace {
constexpr int MessageVersion = 1;
// Reserve space for envelope fields and count the comma between encoded files.
constexpr std::size_t EnvelopeByteAllowance = 1024;
constexpr std::size_t EntrySeparatorBytes = 1;

namespace MessageFields {
constexpr const char Version[] = "version";
constexpr const char Id[] = "id";
constexpr const char Files[] = "files";
constexpr const char Failures[] = "failures";
constexpr const char Name[] = "name";
constexpr const char Text[] = "text";
}

void ValidateActivationId(const std::string &id, std::size_t max_bytes) {
    using Passepartout::StorageException;
    if (id.empty()) throw StorageException(StorageException::Code::Empty);
    if (id.size() > max_bytes) throw StorageException(StorageException::Code::TooLarge);
}
}

namespace Passepartout {
std::string FileActivationInbox::Encode(const std::string &id, const ConfigurationFiles &files) const {
    ValidateActivationId(id, imports_.max_activation_id_bytes);
    if (files.Count() > imports_.max_files) throw StorageException(StorageException::Code::TooLarge);
    auto sources = Partout::Json::Array();
    std::size_t failures = files.SelectionFailures();
    std::size_t encoded_bytes = EnvelopeByteAllowance;
    for (std::size_t index = 0; index < files.Count(); ++index) {
        try {
            const auto source = files.Read(index);
            if (source.text.empty() || source.text.size() > imports_.max_file_bytes || source.name.size() > imports_.max_name_bytes)
                throw StorageException(StorageException::Code::InvalidFile);
            const Partout::Json entry = {{MessageFields::Name, source.name}, {MessageFields::Text, source.text}};
            const auto size = entry.Encode().size(); // Validate UTF-8 independently for mixed batches.
            if (encoded_bytes + size + EntrySeparatorBytes > imports_.max_activation_bytes) throw StorageException(StorageException::Code::TooLarge);
            encoded_bytes += size + EntrySeparatorBytes;
            sources.Append(entry);
        } catch (...) {
            ++failures;
        }
    }
    auto result = Partout::Json{{MessageFields::Version, MessageVersion}, {MessageFields::Id, id}, {MessageFields::Files, sources}, {MessageFields::Failures, failures}}.Encode();
    if (result.size() > imports_.max_activation_bytes) throw StorageException(StorageException::Code::TooLarge);
    return result;
}

bool FileActivationInbox::Accept(const std::string &message, const Handler &handler) {
    if (message.size() > imports_.max_activation_bytes) return false;
    try {
        const auto json = Partout::Json::Parse(message);
        if (json.At(MessageFields::Version) != MessageVersion) return false;
        const auto id = json.At(MessageFields::Id).Get<std::string>();
        ValidateActivationId(id, imports_.max_activation_id_bytes);
        if (accepted_.count(id)) return true;
        const auto &files = json.At(MessageFields::Files);
        if (!files.IsArray() || files.Size() > imports_.max_files) return false;
        const auto failures = json.At(MessageFields::Failures).Get<std::size_t>();
        if (failures > imports_.max_files || files.Size() > imports_.max_files - failures) return false;
        std::vector<ConfigurationSource> sources;
        for (const auto &file : files.Elements()) {
            ConfigurationSource source{file.At(MessageFields::Name).Get<std::string>(), file.At(MessageFields::Text).Get<std::string>()};
            if (source.name.size() > imports_.max_name_bytes || source.text.size() > imports_.max_file_bytes) return false;
            sources.push_back(std::move(source));
        }
        accepted_.insert(id);
        try {
            if (handler(std::make_shared<MemoryConfigurationFiles>(std::move(sources), failures))) return true;
        } catch (...) {}
        accepted_.erase(id);
        return false;
    } catch (...) {
        return false;
    }
}
}
