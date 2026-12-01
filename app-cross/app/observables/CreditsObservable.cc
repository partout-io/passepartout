// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "CreditsObservable.h"
#include <algorithm>

namespace Passepartout {
CreditsObservable::CreditsObservable(std::string resource, std::unique_ptr<HttpClient> client,
                                     Models::Platform::ePlatform platform)
    : client_(std::move(client)), worker_([this] {
        client_->Cancel();
    }) {
    try {
        auto json = Partout::Json::Parse(resource);
        credits_ = Models::Credits::FromJson(json);
        Credits::Filter(credits_, platform);
        Credits::Sort(credits_);
    } catch (...) {
        load_error_ = true;
        load_failure_ = AppError::FromCurrentException();
    }
}

const Models::Credits &CreditsObservable::Snapshot() const {
    MainThread::Assert();
    return credits_;
}

std::optional<AppError> CreditsObservable::LoadError() const {
    MainThread::Assert();
    return load_failure_;
}

bool CreditsObservable::HasLoadError() const {
    MainThread::Assert();
    return load_error_;
}

CreditsObservable::Content CreditsObservable::License(const std::string &url) const {
    MainThread::Assert();
    const auto found = content_.find(url);
    return found == content_.end() ? Content{} : found->second;
}

void CreditsObservable::LoadLicense(const std::string &url) {
    MainThread::Assert();
    if (std::none_of(credits_.licenses.begin(), credits_.licenses.end(), [&](const auto &license) {
        return license.licenseURL == url;
    })) return;
    auto &content = content_[url];
    if (content.loading || content.loaded) return;
    content.loading = true;
    changes.Emit();
    worker_.Post([this, url] {
        Content result;
        try {
            result.text = client_->Get(url);
            result.loaded = true;
        } catch (...) {
            result.failure = AppError::FromCurrentException();
            result.operation_failed = !result.failure->IsCancellation();
            if (!result.operation_failed) result.failure.reset();
        }
        delivery_.Post([this, url, result = std::move(result)]() mutable {
            content_[url] = std::move(result);
            changes.Emit();
        });
    });
}
}
