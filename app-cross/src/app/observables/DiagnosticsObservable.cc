// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "DiagnosticsObservable.h"
#include "../context/AppLog.h"
#include "SettingsResources.h"
#include "AppError.h"
#include "../../shared/business/extensions/Models+Business.h"
#include <cerrno>
#include <algorithm>
#include <fstream>
#include <iterator>

namespace {
constexpr std::size_t MaxCommentBytes = 64 * 1024;
}

namespace Passepartout {
DiagnosticsObservable::DiagnosticsObservable(IssueHandoff handoff, std::filesystem::path tunnel_log)
    : handoff_(std::move(handoff)), tunnel_log_(std::move(tunnel_log)) {
    MainThread::Assert();
}

std::string DiagnosticsObservable::ApplicationLog() const {
    MainThread::Assert();
    return AppLog::Live();
}

std::optional<std::string> DiagnosticsObservable::TunnelLog() const {
    MainThread::Assert();
    if (tunnel_log_.empty()) return {};
    std::ifstream stream(tunnel_log_, std::ios::binary);
    if (!stream) return {};
    return std::string(std::istreambuf_iterator<char>(stream), {});
}

std::vector<Partout::Log::FileEntry> DiagnosticsObservable::AvailableLogs() const {
    MainThread::Assert();
    if (tunnel_log_.empty()) return {};
    auto files = Partout::Log::AvailableLogs(tunnel_log_);
    std::sort(files.rbegin(), files.rend());
    return files;
}

std::string DiagnosticsObservable::ReadLog(const std::filesystem::path &file) const {
    MainThread::Assert();
    errno = 0;
    std::ifstream stream(file, std::ios::binary);
    if (!stream) throw StorageException(StorageException::Code::Read, {errno, std::generic_category()});
    return std::string(std::istreambuf_iterator<char>(stream), {});
}

void DiagnosticsObservable::DeleteLog(const std::filesystem::path &file) const {
    MainThread::Assert();
    const auto files = AvailableLogs();
    if (std::none_of(files.begin(), files.end(), [&](const auto &entry) { return entry.second == file; })) return;
    std::filesystem::remove(file);
}

void DiagnosticsObservable::PurgeLogs() const {
    for (const auto &entry : AvailableLogs()) std::filesystem::remove(entry.second);
}

bool DiagnosticsObservable::Report(const std::string &comment, const CrossConstantsType::App &app,
                                   const std::string &app_log_filename
) const {
    MainThread::Assert();
    if (comment.size() > MaxCommentBytes) throw AppError(Models::AppErrorCode::invalidField);
    Models::Issue issue;
    issue.comment = comment;
    issue.appLine = app.name + " " + app.version_number + " (" + std::to_string(app.build_number) + ")";
    issue.osLine = IssuePlatform;
    if (!AppLog::LogsPrivateData()) {
        const auto runtime_log = AppLog::Live();
        if (!runtime_log.empty()) {
            issue.attachments.push_back({app_log_filename, runtime_log});
        }
        const auto tunnel_log = TunnelLog();
        if (tunnel_log && !tunnel_log->empty()) {
            issue.attachments.push_back({tunnel_log_.filename().string(), *tunnel_log});
        }
    }
    return handoff_(issue);
}
}
