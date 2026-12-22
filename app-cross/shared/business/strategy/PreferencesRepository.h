// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include "AppPreferences.h"
#include <filesystem>
#include <memory>

namespace Passepartout {
struct CrossConstantsType;

class PreferencesRepository {
public:
    virtual ~PreferencesRepository() = default;
    virtual Models::AppPreferences Fetch() = 0;
    virtual void Save(const Models::AppPreferences &preferences) = 0;
};

std::unique_ptr<PreferencesRepository> MakePreferencesRepository(
    const std::filesystem::path &directory,
    const CrossConstantsType &constants
);
}
