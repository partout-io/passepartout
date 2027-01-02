// SPDX-FileCopyrightText: 2027 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include <exception>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <winrt/base.h>

namespace Passepartout::ProfileConfiguration {
class ABIException final : public std::exception {
public:
    const char *what() const noexcept override { return "Partout ABI call failed"; }
};

class DecodeException final : public std::exception {
public:
    static std::string PayloadOrThrow(const char *json);
    const std::optional<std::string> &Code() const noexcept { return code_; }
    const std::string &Envelope() const noexcept { return envelope_; }
    const char *what() const noexcept override { return envelope_.c_str(); }

private:
    explicit DecodeException(const char *envelope, std::optional<std::string> code = std::nullopt)
        : envelope_(envelope), code_(std::move(code)) {}

    std::string envelope_;
    std::optional<std::string> code_;
};

winrt::hstring Encode(std::string_view text);
std::string Decode(const winrt::hstring &configuration);
}
