// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#ifdef _WIN32
#include "../business/strategy/FilePreferencesRepository.h"
#include "../business/extensions/Models+Business.h"
#include "CrossConstants.h"
#include "Storage.h"
#include <windows.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Storage.h>

namespace {
auto LocalSettings() {
    return winrt::Windows::Storage::ApplicationData::Current().LocalSettings().Values();
}

std::error_code NativeError(const winrt::hresult_error &error) {
    const HRESULT result = error.code();
    if (HRESULT_FACILITY(result) != FACILITY_WIN32) return {};
    return {static_cast<int>(HRESULT_CODE(result)), std::system_category()};
}
}

namespace Passepartout::Windows {
class PreferencesRepository final : public Passepartout::PreferencesRepository {
public:
    explicit PreferencesRepository(std::wstring key);
    Models::AppPreferences Fetch() override;
    void Save(const Models::AppPreferences &preferences) override;
private:
    const std::wstring key_;
};

PreferencesRepository::PreferencesRepository(std::wstring key) : key_(std::move(key)) {}

Passepartout::Models::AppPreferences PreferencesRepository::Fetch() try {
    const auto values = LocalSettings();
    if (!values.HasKey(key_)) return Preferences::Defaults();
    const auto encoded = winrt::unbox_value<winrt::hstring>(values.Lookup(key_));
    return Storage::WithCodec([&] { return Preferences::FromJson(Partout::Json::Parse(winrt::to_string(encoded))); });
} catch (const winrt::hresult_error &error) {
    throw StorageException(StorageException::Code::Read, NativeError(error),
                           std::current_exception());
}

void PreferencesRepository::Save(const Models::AppPreferences &preferences) try {
    const auto text = Storage::WithCodec([&] { return preferences.ToJson().Encode(); });
    LocalSettings().Insert(
        key_, winrt::box_value(winrt::to_hstring(text))
    );
} catch (const winrt::hresult_error &error) {
    throw StorageException(StorageException::Code::Write, NativeError(error),
                           std::current_exception());
}
}

namespace Passepartout {
std::unique_ptr<PreferencesRepository> MakePreferencesRepository(
    const std::filesystem::path &directory, const CrossConstantsType &constants
) {
    if (!IsPackaged()) {
        return std::make_unique<FilePreferencesRepository>(directory / constants.storage.preferences_file);
    }
    return std::make_unique<Windows::PreferencesRepository>(constants.storage.preferences_key);
}
}
#endif
