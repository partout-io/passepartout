// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include "../business/strategy/ConfigurationFiles.h"
#include "../../shared/context/CrossConstants.h"
#include <functional>
#include <set>

namespace Passepartout {
// A bounded, versioned activation message contains copied configuration content,
// never sender-owned files or handles whose lifetime could end before import.
class FileActivationInbox final {
public:
    using Handler = std::function<bool(std::shared_ptr<const ConfigurationFiles>)>;
    explicit FileActivationInbox(CrossConstantsType::Imports imports) : imports_(imports) {}
    std::string Encode(const std::string &id, const ConfigurationFiles &files) const;
    bool Accept(const std::string &message, const Handler &handler);
private:
    const CrossConstantsType::Imports imports_;
    std::set<std::string> accepted_;
};
}
