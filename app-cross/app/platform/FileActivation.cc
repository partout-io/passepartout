// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "FileActivation.h"
#include "../context/ContextExtensions.h"
#include "../../shared/business/extensions/Models+Business.h"
#include "../observables/AppError.h"
#ifdef _WIN32
#include <windows.h>
#include <appmodel.h>
#include <future>
#include <chrono>
#include <atomic>
#include <thread>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.ApplicationModel.Activation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Streams.h>
#endif

#ifdef _WIN32
namespace {
using Passepartout::StorageException;
constexpr std::size_t ExecutablePathCharacters = 32768;
constexpr std::chrono::seconds ReadTimeout{5};
constexpr std::chrono::milliseconds ReadPollInterval{20};
constexpr std::chrono::seconds ForwardTimeout{5};
constexpr std::chrono::milliseconds ForwardRetryInterval{50};
constexpr std::chrono::milliseconds MessageTimeout{1000};

template<typename Operation>
auto Await(const Operation &operation, const std::atomic_bool &canceled) {
    const auto deadline = std::chrono::steady_clock::now() + ReadTimeout;
    while (operation.Status() == winrt::Windows::Foundation::AsyncStatus::Started) {
        if (canceled.load() || std::chrono::steady_clock::now() >= deadline) {
            operation.Cancel();
            throw StorageException(StorageException::Code::Read,
                std::make_error_code(canceled.load() ? std::errc::operation_canceled : std::errc::timed_out));
        }
        std::this_thread::sleep_for(ReadPollInterval);
    }
    return operation.GetResults();
}
class BrokeredFiles final : public Passepartout::ConfigurationFiles {
public:
    explicit BrokeredFiles(std::vector<winrt::Windows::Storage::StorageFile> files, std::size_t failures, std::uint32_t max_file_bytes)
        : files_(std::move(files)), failures_(failures), max_file_bytes_(max_file_bytes) {}

    std::size_t SelectionFailures() const override {
        return failures_;
    }

    std::size_t Count() const override {
        return files_.size();
    }

    Passepartout::ConfigurationSource Read(std::size_t index) const override {
        if (canceled_.load()) throw StorageException(StorageException::Code::Read, std::make_error_code(std::errc::operation_canceled));
        const Passepartout::ThreadContext thread(Passepartout::ThreadContext::Mode::worker);
        using namespace winrt::Windows::Storage::Streams;
        const auto &file = files_.at(index);
        const auto stream = Await(file.OpenReadAsync(), canceled_);
        if (!stream.Size() || stream.Size() > max_file_bytes_) throw StorageException(StorageException::Code::InvalidFile);
        // Detect files that grow after opening.
        const auto capacity = max_file_bytes_ + 1;
        const auto buffer = Await(stream.ReadAsync(Buffer(capacity), capacity, InputStreamOptions::None), canceled_);
        if (!buffer.Length() || buffer.Length() > max_file_bytes_) throw StorageException(StorageException::Code::InvalidFile);
        const auto name = std::filesystem::path(file.Name().c_str()).stem().wstring();
        return {winrt::to_string(name), std::string(reinterpret_cast<const char *>(buffer.data()), buffer.Length())};
    }

    void Cancel() const noexcept override {
        canceled_.store(true);
    }
private:
    const std::vector<winrt::Windows::Storage::StorageFile> files_;
    const std::size_t failures_;
    const std::uint32_t max_file_bytes_;
    mutable std::atomic_bool canceled_{false};
};
bool IsSameExecutable(HWND window, DWORD &pid) {
    GetWindowThreadProcessId(window, &pid);
    const winrt::handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid));
    if (!process) return false;
    std::wstring current(ExecutablePathCharacters, L'\0'), target(ExecutablePathCharacters, L'\0');
    const auto count = GetModuleFileNameW(nullptr, current.data(), static_cast<DWORD>(current.size()));
    DWORD length = static_cast<DWORD>(target.size());
    if (!count || count == current.size() || !QueryFullProcessImageNameW(process.get(), 0, target.data(), &length)) return false;
    return CompareStringOrdinal(current.data(), count, target.data(), length, TRUE) == CSTR_EQUAL;
}
}
#endif

using Passepartout::FileActivation;

FileActivation::FileActivation(const CrossConstantsType &constants)
    : app_(constants.app), imports_(constants.imports), inbox_(imports_) {}

#ifdef _WIN32

struct FileActivation::Impl {
    FileActivation &owner;
    FileActivationInbox::Handler handler;
    HWND window = nullptr;
    static LRESULT CALLBACK WindowProcedure(HWND window, UINT message, WPARAM parameter, LPARAM data) {
        if (message == WM_NCCREATE) {
            const auto *creation = reinterpret_cast<CREATESTRUCTW *>(data);
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(creation->lpCreateParams));
        }
        auto *self = reinterpret_cast<Impl *>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (message == WM_COPYDATA && self) {
            const auto *copy = reinterpret_cast<COPYDATASTRUCT *>(data);
            if (!copy || copy->dwData != self->owner.app_.activation_message_type ||
                !copy->lpData || copy->cbData > self->owner.imports_.max_activation_bytes) return FALSE;
            try {
                return self->owner.inbox_.Accept(std::string(static_cast<const char *>(copy->lpData), copy->cbData), self->handler);
            } catch (...) {
                return FALSE;
            }
        }
        return DefWindowProcW(window, message, parameter, data);
    }

    Impl(FileActivation &activation, const std::wstring &service, FileActivationInbox::Handler on_files)
        : owner(activation), handler(std::move(on_files)) {
        WNDCLASSW type{};
        type.hInstance = GetModuleHandleW(nullptr);
        type.lpszClassName = owner.app_.activation_window_class.c_str();
        type.lpfnWndProc = WindowProcedure;
        if (!RegisterClassW(&type) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
            throw AppError(Models::AppErrorCode::couldNotLaunch);
        window = CreateWindowExW(0, type.lpszClassName, service.c_str(), 0, 0, 0, 0, 0, HWND_MESSAGE,
            nullptr, type.hInstance, this);
        if (!window) throw AppError(Models::AppErrorCode::couldNotLaunch);
    }

    ~Impl() {
        if (window) DestroyWindow(window);
    }
};

void FileActivation::Listen(const std::string &service, FileActivationInbox::Handler handler) {
    impl_ = std::make_unique<Impl>(*this, std::wstring(winrt::to_hstring(service).c_str()), std::move(handler));
}

bool FileActivation::Forward(const std::string &service, std::shared_ptr<const ConfigurationFiles> files) {
    try {
        GUID uuid{};
        winrt::check_hresult(CoCreateGuid(&uuid));
        const auto id = winrt::to_string(winrt::to_hstring(uuid));
        // Read brokered files on an MTA, then transfer a copy before the sender exits.
        const auto message = std::async(std::launch::async, [this, id, files] {
            return inbox_.Encode(id, *files);
        }).get();
        const auto deadline = std::chrono::steady_clock::now() + ForwardTimeout;
        do {
            const auto window = FindWindowExW(HWND_MESSAGE, nullptr, app_.activation_window_class.c_str(), winrt::to_hstring(service).c_str());
            DWORD pid = 0;
            if (window && IsSameExecutable(window, pid)) {
                AllowSetForegroundWindow(pid);
                COPYDATASTRUCT copy{};
                copy.dwData = app_.activation_message_type;
                copy.cbData = static_cast<DWORD>(message.size());
                copy.lpData = const_cast<char *>(message.data());
                DWORD_PTR accepted = 0;
                if (SendMessageTimeoutW(window, WM_COPYDATA, 0, reinterpret_cast<LPARAM>(&copy),
                    SMTO_ABORTIFHUNG | SMTO_BLOCK, static_cast<UINT>(MessageTimeout.count()), &accepted) && accepted) return true;
            }
            std::this_thread::sleep_for(ForwardRetryInterval);
        } while (std::chrono::steady_clock::now() < deadline);
    } catch (...) {}
    return false;
}

std::shared_ptr<const Passepartout::ConfigurationFiles> FileActivation::ReadFiles() const {
    UINT32 size = 0;
    if (GetCurrentPackageFullName(&size, nullptr) == APPMODEL_ERROR_NO_PACKAGE) return {};
    const Passepartout::ThreadContext thread(Passepartout::ThreadContext::Mode::ui);
    using namespace winrt::Windows::ApplicationModel;
    const auto args = AppInstance::GetActivatedEventArgs();
    if (!args || args.Kind() != Activation::ActivationKind::File) return {};
    const auto items = args.as<Activation::IFileActivatedEventArgs>().Files();
    if (items.Size() > imports_.max_files) throw StorageException(StorageException::Code::TooLarge);
    std::vector<winrt::Windows::Storage::StorageFile> files;
    std::size_t failures = 0;
    for (const auto &item : items) {
        const auto file = item.try_as<winrt::Windows::Storage::StorageFile>();
        if (file) files.push_back(file);
        else ++failures;
    }
    return std::make_shared<BrokeredFiles>(std::move(files), failures, imports_.max_file_bytes);
}
#else
struct FileActivation::Impl {};

void FileActivation::Listen(const std::string &, FileActivationInbox::Handler) {}

bool FileActivation::Forward(const std::string &, std::shared_ptr<const ConfigurationFiles>) {
    return false;
}

std::shared_ptr<const Passepartout::ConfigurationFiles> FileActivation::ReadFiles() const {
    return {};
}
#endif

FileActivation::~FileActivation() = default;
