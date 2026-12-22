// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include "FileActivationInbox.h"
#include <string>

namespace Passepartout {
class FileActivation final {
public:
    explicit FileActivation(const CrossConstantsType &constants);
    void Listen(const std::string &service, FileActivationInbox::Handler handler);
    ~FileActivation();
    bool Forward(const std::string &service, std::shared_ptr<const ConfigurationFiles> files);
    // Call once early on the UI thread. Brokered files are read later on a worker.
    std::shared_ptr<const ConfigurationFiles> ReadFiles() const;
private:
    struct Impl;
    const CrossConstantsType::App app_;
    const CrossConstantsType::Imports imports_;
    FileActivationInbox inbox_;
    std::unique_ptr<Impl> impl_;
};
}
