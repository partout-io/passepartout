// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "../extensions/Models+Business.h"
#include "../../context/CrossConstants.h"
#include "FilePreferencesRepository.h"

namespace Passepartout {
#ifndef _WIN32
std::unique_ptr<PreferencesRepository> MakePreferencesRepository(
    const std::filesystem::path &directory,
    const CrossConstantsType &constants
) {
    return std::make_unique<FilePreferencesRepository>(directory / constants.storage.preferences_file);
}
#endif

FilePreferencesRepository::FilePreferencesRepository(std::filesystem::path path) : path_(std::move(path)) {
    std::filesystem::create_directories(path_.parent_path());
}

Models::AppPreferences FilePreferencesRepository::Fetch() {
    if (!std::filesystem::exists(path_)) return Preferences::Defaults();
    const auto text = Files::ReadText(path_);
    return Storage::WithCodec([&] { return Preferences::FromJson(Partout::Json::Parse(text)); });
}

void FilePreferencesRepository::Save(const Models::AppPreferences &preferences) {
    AtomicFile::Write(path_, Storage::WithCodec([&] { return preferences.ToJson().Encode(); }));
}
}
