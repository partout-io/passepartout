// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include "../src/shared/context/CrossConstants.h"
#include "observables/ProfileObservable.h"
#include "observables/TunnelObservable.h"

namespace Passepartout::Tests {
// Portable composition of the production observables with injected dependencies.
class ObservableFixture final {
public:
    ObservableFixture(std::unique_ptr<ProfileRepository> repository, ProfileImporter importer,
                      std::unique_ptr<Partout::Tunnel> tunnel, CrossConstantsType::Imports imports = {}
    );
    ~ObservableFixture();
    void ClearOperationErrors();
    Worker executor;
    std::unique_ptr<Partout::Tunnel> tunnel_backend;
    ProfileManager profile_manager;
    ProfileObservable profiles;
    TunnelObservable tunnel;
};
}
