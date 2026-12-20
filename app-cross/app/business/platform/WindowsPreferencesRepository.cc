// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "WindowsPreferencesRepository.h"
#include "../../../shared/business/extensions/Models+Business.h"
#include <roapi.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Storage.h>

namespace {
std::error_code NativeError(const winrt::hresult_error &error) {
    const HRESULT result = error.code();
    if (HRESULT_FACILITY(result) != FACILITY_WIN32) return {};
    return {static_cast<int>(HRESULT_CODE(result)), std::system_category()};
}

class Apartment final {
public:
    Apartment();
    ~Apartment();
private:
    bool initialized_;
};

Apartment::Apartment() {
    const auto result = RoInitialize(RO_INIT_MULTITHREADED);
    // LocalSettings works in either apartment; preserve an existing UI STA.
    if (result != RPC_E_CHANGED_MODE) winrt::check_hresult(result);
    initialized_ = SUCCEEDED(result);
}

Apartment::~Apartment() {
    if (initialized_) RoUninitialize();
}
}

using Passepartout::Windows::PreferencesRepository;

PreferencesRepository::PreferencesRepository(std::wstring key) : key_(std::move(key)) {}

Passepartout::Models::AppPreferences PreferencesRepository::Fetch() try {
    const Apartment apartment;
    const auto values = winrt::Windows::Storage::ApplicationData::Current().LocalSettings().Values();
    if (!values.HasKey(key_)) return Preferences::Defaults();
    const auto encoded = winrt::unbox_value<winrt::hstring>(values.Lookup(key_));
    return Storage::WithCodec([&] { return Preferences::FromJson(Partout::Json::Parse(winrt::to_string(encoded))); });
} catch (const winrt::hresult_error &error) {
    throw StorageException(StorageException::Code::Read, NativeError(error),
                           std::current_exception());
}

void PreferencesRepository::Save(const Models::AppPreferences &preferences) try {
    const Apartment apartment;
    const auto text = Storage::WithCodec([&] { return preferences.ToJson().Encode(); });
    winrt::Windows::Storage::ApplicationData::Current().LocalSettings().Values().Insert(
        key_, winrt::box_value(winrt::to_hstring(text))
    );
} catch (const winrt::hresult_error &error) {
    throw StorageException(StorageException::Code::Write, NativeError(error),
                           std::current_exception());
}
