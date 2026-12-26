// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "ObservableFixture.h"

namespace Passepartout::Tests {
ObservableFixture::ObservableFixture(std::unique_ptr<ProfileRepository> repository, ProfileImporter importer,
                                     std::unique_ptr<Partout::BaseTunnel> backend, CrossConstantsType::Imports imports
) : tunnel_backend(std::move(backend)),
    profile_manager(
        std::move(repository), std::move(importer),
        [this](const Profile &candidate, const std::vector<Profile> &committed) {
            tunnel_backend->Validate(candidate, committed);
        },
        imports.max_file_bytes
    ),
    profiles(executor, profile_manager),
    tunnel(executor, *tunnel_backend, profile_manager) {
    tunnel.Refresh();
    profiles.Load();
}

ObservableFixture::~ObservableFixture() {
    executor.RequestStop();
    profiles.Cancel();
    tunnel.Cancel();
    executor.Join();
}

void ObservableFixture::ClearOperationErrors() {
    profiles.ClearOperationError();
    tunnel.ClearOperationError();
}
}
