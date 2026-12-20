// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "WindowsHttpClient.h"
#include <windows.h>
#include <thread>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.Web.Http.h>
#include <winrt/Windows.Web.Http.Filters.h>

namespace {
constexpr auto ReadPollInterval = std::chrono::milliseconds(20);
}

namespace Passepartout::Windows {
template<typename Operation>
auto HttpClient::Await(Operation operation, std::chrono::steady_clock::time_point deadline) {
    while (operation.Status() == winrt::Windows::Foundation::AsyncStatus::Started) {
        if (canceled_.load() || std::chrono::steady_clock::now() >= deadline) {
            operation.Cancel();
            if (canceled_.load()) throw HttpClientException(HttpClientException::Code::Cancelled);
            throw HttpClientException(HttpClientException::Code::Timeout);
        }
        std::this_thread::sleep_for(ReadPollInterval);
    }
    try {
        return operation.GetResults();
    } catch (const winrt::hresult_error &error) {
        if (error.code() == E_ABORT || canceled_.load())
            throw HttpClientException(HttpClientException::Code::Cancelled, std::current_exception());
        if (error.code() == E_ACCESSDENIED) throw HttpClientException(HttpClientException::Code::PermissionDenied, std::current_exception());
        throw HttpClientException(HttpClientException::Code::RequestFailed, std::current_exception());
    }
}

HttpClient::HttpClient(std::chrono::milliseconds timeout) : timeout_(timeout) {}

std::string HttpClient::Get(const std::string &url) {
    if (canceled_.load()) throw HttpClientException(HttpClientException::Code::Cancelled);
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    struct Apartment {
        ~Apartment() {
            winrt::uninit_apartment();
        }
    } apartment;
    using namespace winrt::Windows;
    const Foundation::Uri uri(winrt::to_hstring(url));
    if (uri.SchemeName() != L"https") throw HttpClientException(HttpClientException::Code::RequestFailed);
    Web::Http::Filters::HttpBaseProtocolFilter filter;
    filter.AllowAutoRedirect(false);
    Web::Http::HttpClient client(filter);
    const auto deadline = std::chrono::steady_clock::now() + timeout_;
    const auto response = Await(client.GetAsync(uri, Web::Http::HttpCompletionOption::ResponseHeadersRead), deadline);
    if (!response.IsSuccessStatusCode()) {
        const auto status = static_cast<int>(response.StatusCode());
        switch (status) {
            case 429: throw HttpClientException(HttpClientException::Code::RateLimit);
            case 403: throw HttpClientException(HttpClientException::Code::PermissionDenied);
            default: throw HttpClientException(HttpClientException::Code::RequestFailed);
        }
    }
    auto stream = Await(response.Content().ReadAsInputStreamAsync(), deadline);
    std::string result;
    for (;;) {
        const auto buffer = Await(stream.ReadAsync(Storage::Streams::Buffer(4096), 4096,
            Storage::Streams::InputStreamOptions::Partial
        ), deadline);
        if (!buffer.Length()) break;
        if (result.size() + buffer.Length() > 1024 * 1024) throw HttpClientException(HttpClientException::Code::UnexpectedResponse);
        result.append(reinterpret_cast<const char *>(buffer.data()), buffer.Length());
    }
    return result;
}

void HttpClient::Cancel() noexcept {
    canceled_.store(true);
}
}
