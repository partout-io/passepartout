// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "GitHubReleaseStrategy.h"
#include "../../../shared/business/extensions/Models+Business.h"
#include <partout/shared/Json.h>
#include <stdexcept>

namespace Passepartout {
GitHubReleaseStrategy::GitHubReleaseStrategy(std::unique_ptr<HttpClient> client, std::string release_url,
                                             std::function<std::string(const std::string &)> changelog_url
)
    : client_(std::move(client)), release_url_(std::move(release_url)), changelog_url_(std::move(changelog_url)) {}

std::string GitHubReleaseStrategy::LatestVersion() {
    const auto data = client_->Get(release_url_);
    try {
        const auto release = Partout::Json::Parse(data);
        if (!release.IsObject()) throw VersionCheckerException(VersionCheckerException::Code::InvalidReleaseResponse);
        const auto name = release.Find("name");
        if (!name || !name->IsString()) throw VersionCheckerException(VersionCheckerException::Code::InvalidReleaseResponse);
        return name->Get<std::string>();
    } catch (const Partout::Json::Error &) {
        throw VersionCheckerException(VersionCheckerException::Code::InvalidReleaseResponse, std::current_exception());
    }
}

std::vector<Models::ChangelogEntry> GitHubReleaseStrategy::FetchChangelog(const std::string &build) {
    return Changelogs::Parse(client_->Get(changelog_url_(build)));
}

void GitHubReleaseStrategy::Cancel() noexcept {
    client_->Cancel();
}
}
