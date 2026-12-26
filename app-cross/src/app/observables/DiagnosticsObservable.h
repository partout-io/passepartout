// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include "MainThread.h"
#include "Issue.h"
#include "../../shared/context/CrossConstants.h"
#include <functional>
#include <string>
#include <optional>
#include <partout/shared/Log.h>

namespace Passepartout {
class DiagnosticsObservable final {
public:
    using IssueHandoff = std::function<bool(const Models::Issue &)>;
    explicit DiagnosticsObservable(IssueHandoff handoff, std::filesystem::path tunnel_log = {});
    std::string ApplicationLog() const;
    std::optional<std::string> TunnelLog() const;
    std::vector<Partout::Log::FileEntry> AvailableLogs() const;
    std::string ReadLog(const std::filesystem::path &file) const;
    void DeleteLog(const std::filesystem::path &file) const;
    void PurgeLogs() const;
    // The native handler must present a draft and own temporary attachment files.
    bool Report(const std::string &comment, const CrossConstantsType::App &app,
                const std::string &app_log_filename
    ) const;
private:
    MainThread delivery_;
    IssueHandoff handoff_;
    std::filesystem::path tunnel_log_;
};
}
