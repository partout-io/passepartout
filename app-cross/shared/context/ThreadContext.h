// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once

namespace Passepartout {
// Keep on the creating thread until all native operations have finished.
class ThreadContext final {
public:
    enum class Mode { ui, worker, any };
    explicit ThreadContext(Mode mode);
    ~ThreadContext();
    ThreadContext(const ThreadContext &) = delete;
    ThreadContext &operator=(const ThreadContext &) = delete;
private:
    bool initialized_ = false;
};
}
