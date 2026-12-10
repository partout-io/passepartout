// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "DiagnosticsObservable.h"
#include "../context/AppLog.h"
#include "SettingsResources.h"
#include <stdexcept>

namespace {
constexpr std::size_t MaxCommentBytes = 64 * 1024;
}

namespace Passepartout {
DiagnosticsObservable::DiagnosticsObservable(IssueHandoff handoff) : handoff_(std::move(handoff)) {
    MainThread::Assert();
}

std::string DiagnosticsObservable::ApplicationLog() const {
    MainThread::Assert();
    return AppLog::Live();
}

std::optional<std::string> DiagnosticsObservable::TunnelLog() const {
    MainThread::Assert();
    // FIXME: ###, Tunnel runtime logs are not available to the frontend process.
    return {};
}

bool DiagnosticsObservable::Report(const std::string &comment, const CrossConstantsType::App &app,
                                   const std::string &app_log_filename
) const {
    MainThread::Assert();
    if (comment.size() > MaxCommentBytes) throw std::invalid_argument("The comment is too long.");
    Models::Issue issue;
    issue.comment = comment;
    issue.appLine = app.name + " " + app.version_number + " (" + std::to_string(app.build_number) + ")";
    issue.osLine = IssuePlatform;
    if (!AppLog::LogsPrivateData()) {
        const auto runtime_log = AppLog::Live();
        if (!runtime_log.empty()) {
            issue.attachments.push_back({app_log_filename, runtime_log});
        }
    }
    return handoff_(issue);
}
}
