// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once

namespace Passepartout {
// Construct at thread entry, before creating any native objects on that thread.
class ThreadContext final {
public:
    enum class Mode { ui, worker };
    explicit ThreadContext(Mode mode);
    ~ThreadContext();
    ThreadContext(const ThreadContext &) = delete;
    ThreadContext &operator=(const ThreadContext &) = delete;
};
}
