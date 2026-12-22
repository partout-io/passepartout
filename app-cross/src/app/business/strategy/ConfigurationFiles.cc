// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "ConfigurationFiles.h"
#include "../../../shared/business/extensions/Models+Business.h"
#include <utility>

namespace Passepartout {
ConfigurationSource ConfigurationSource::FromFile(const std::filesystem::path &path, std::size_t max_file_bytes) {
    try {
        return {Profiles::ConfigurationName(path), Files::ReadText(path, max_file_bytes)};
    } catch (const StorageException &error) {
        if (error.code != StorageException::Code::Binary) throw;
        throw ProfileException(ProfileException::Code::BinaryConfiguration, std::current_exception());
    }
}

MemoryConfigurationFiles::MemoryConfigurationFiles(std::vector<ConfigurationSource> values, std::size_t failures)
    : sources_(std::move(values)), failures_(failures) {}

std::size_t MemoryConfigurationFiles::Count() const {
    return sources_.size();
}

ConfigurationSource MemoryConfigurationFiles::Read(std::size_t index) const {
    return sources_.at(index);
}

std::size_t MemoryConfigurationFiles::SelectionFailures() const {
    return failures_;
}

void MemoryConfigurationFiles::Cancel() const noexcept {}

FileConfigurationFiles::FileConfigurationFiles(std::vector<std::filesystem::path> values, std::size_t max_file_bytes, std::size_t failures)
    : paths(std::move(values)), max_file_bytes_(max_file_bytes), failures_(failures) {}

std::size_t FileConfigurationFiles::Count() const {
    return paths.size();
}

ConfigurationSource FileConfigurationFiles::Read(std::size_t index) const {
    return ConfigurationSource::FromFile(paths.at(index), max_file_bytes_);
}

std::size_t FileConfigurationFiles::SelectionFailures() const {
    return failures_;
}

void FileConfigurationFiles::Cancel() const noexcept {}
}
