// SPDX-FileCopyrightText: 2026 Davide De Rosa
// SPDX-License-Identifier: GPL-3.0

#include "WindowsConfigurationPicker.h"
#include "../../../shared/business/extensions/Models+Business.h"
#include "../../context/ContextExtensions.h"
#include "../../business/strategy/ConfigurationFiles.h"
#include "../extensions/Models+UI.h"
#include <shobjidl.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Pickers.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.System.Threading.h>
#include <mutex>

namespace {
using Passepartout::StorageException;

struct RequestDirectory {
    RequestDirectory(const std::wstring &folder, const std::wstring &request)
        : temporary(Passepartout::TemporaryDirectory()), import_directory(folder), path(temporary / folder / request) {}

    ~RequestDirectory() {
        // The path is constructed locally from a generated ID.
        std::error_code error;
        std::filesystem::remove_all(path, error);
    }
    const std::filesystem::path temporary;
    const std::wstring import_directory;
    const std::filesystem::path path;
};
struct StagedFiles final : Passepartout::ConfigurationFiles {
    StagedFiles(Passepartout::FileConfigurationFiles files, std::shared_ptr<RequestDirectory> owner)
        : files_(std::move(files)), directory(std::move(owner)) {}

    std::size_t Count() const override {
        return files_.Count();
    }

    std::size_t SelectionFailures() const override {
        return files_.SelectionFailures();
    }

    Passepartout::ConfigurationSource Read(std::size_t index) const override {
        return files_.Read(index);
    }

    void Cancel() const noexcept override {
        files_.Cancel();
    }
    const Passepartout::FileConfigurationFiles files_;
    const std::shared_ptr<RequestDirectory> directory;
};

std::wstring NewRequestId() {
    GUID identifier{};
    winrt::check_hresult(CoCreateGuid(&identifier));
    wchar_t text[39]{};
    if (!StringFromGUID2(identifier, text, 39)) throw StorageException(StorageException::Code::Write);
    return text;
}

Passepartout::ConfigurationPickerResult Collect(const winrt::Windows::Foundation::Collections::IVectorView<winrt::Windows::Storage::StorageFile> &files, const std::wstring &request,
                                  const std::shared_ptr<RequestDirectory> &directory, std::uint32_t max_file_bytes) {
    if (!files || !files.Size()) return {};
    const auto count = files.Size();
    const auto temporary = winrt::Windows::Storage::StorageFolder::GetFolderFromPathAsync(
        directory->temporary.native()).get();
    const auto root = temporary.CreateFolderAsync(
        directory->import_directory, winrt::Windows::Storage::CreationCollisionOption::OpenIfExists).get();
    const auto destination = root.CreateFolderAsync(request, winrt::Windows::Storage::CreationCollisionOption::FailIfExists).get();
    auto selected = Passepartout::CollectConfigurationFiles(count, max_file_bytes, [&](std::size_t index) {
        const auto file = files.GetAt(static_cast<std::uint32_t>(index));
        const auto stream = file.OpenReadAsync().get();
        if (!stream.Size() || stream.Size() > max_file_bytes) throw StorageException(StorageException::Code::InvalidFile);
        const auto buffer = stream.ReadAsync(winrt::Windows::Storage::Streams::Buffer(max_file_bytes + 1),
            max_file_bytes + 1, winrt::Windows::Storage::Streams::InputStreamOptions::None).get();
        if (!buffer.Length() || buffer.Length() > max_file_bytes) throw StorageException(StorageException::Code::InvalidFile);
        const auto folder = destination.CreateFolderAsync(std::to_wstring(index)).get();
        const auto copy = folder.CreateFileAsync(file.Name()).get();
        winrt::Windows::Storage::FileIO::WriteBufferAsync(copy, buffer).get();
        return std::filesystem::path(copy.Path().c_str());
    });
    return {std::make_shared<StagedFiles>(std::move(selected), directory), false};
}

}

namespace Passepartout::Windows {
void ConfigurationPicker::SelectionState::Finish(ConfigurationPickerResult value) {
    std::lock_guard lock(mutex);
    if (!cancelled) result = std::move(value);
}

ConfigurationPicker::ConfigurationPicker(HWND owner, std::wstring import_directory, std::uint32_t max_file_bytes)
    : owner_(owner), import_directory_(std::move(import_directory)), max_file_bytes_(max_file_bytes) {}

ConfigurationPicker::~ConfigurationPicker() {
    Cancel();
}

void ConfigurationPicker::Start() {
    Cancel();
    state_ = std::make_shared<SelectionState>();
    const auto state = state_;
    try {
        const ThreadContext thread(ThreadContext::Mode::ui);
        const auto request = NewRequestId();
        auto directory = std::make_shared<RequestDirectory>(import_directory_, request);
        // Use the owner's native window without depending on its UI toolkit.
        winrt::Windows::Storage::Pickers::FileOpenPicker picker;
        winrt::check_hresult(picker.as<IInitializeWithWindow>()->Initialize(owner_));
        picker.FileTypeFilter().Append(L"*");
        operation_ = picker.PickMultipleFilesAsync();
        operation_.Completed([state, directory, request, max_file_bytes = max_file_bytes_](const auto &completed, auto) {
            // Completion may run on the STA. Keep filesystem I/O off the UI
            // thread and never capture the picker or its owner in callbacks.
            try {
                winrt::Windows::System::Threading::ThreadPool::RunAsync([state, directory, request, max_file_bytes, completed](auto) {
                    try {
                        state->Finish(Collect(completed.GetResults(), request, directory, max_file_bytes));
                    } catch (...) {
                        state->Finish({nullptr, true});
                    }
                });
            } catch (...) {
                state->Finish({nullptr, true});
            }
        });
    } catch (...) {
        state->Finish({nullptr, true});
    }
}

std::optional<ConfigurationPickerResult> ConfigurationPicker::Poll() {
    if (!state_) return std::nullopt;
    std::optional<Passepartout::ConfigurationPickerResult> result;
    {
        std::lock_guard lock(state_->mutex);
        result = std::move(state_->result);
        state_->result.reset();
    }
    if (result) operation_ = nullptr;
    return result;
}

void ConfigurationPicker::Cancel() {
    if (state_) {
        std::lock_guard lock(state_->mutex);
        state_->cancelled = true;
        state_->result.reset();
    }
    if (operation_) {
        try {
            operation_.Cancel();
        } catch (...) {}
        operation_ = nullptr;
    }
    state_.reset();
}
}
