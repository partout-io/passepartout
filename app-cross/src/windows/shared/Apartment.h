// SPDX-FileCopyrightText: 2026 Davide De Rosa
// SPDX-License-Identifier: GPL-3.0

#pragma once
namespace Passepartout::WinRT {
class Apartment final {
public:
    static void EnsureMultithreaded();

    explicit Apartment(bool allow_sta = false);
    ~Apartment();
    Apartment(const Apartment &) = delete;
    Apartment &operator=(const Apartment &) = delete;
private:
    bool initialized_ = false;
};
} // namespace Passepartout::WinRT
