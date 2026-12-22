// SPDX-FileCopyrightText: 2026 Davide De Rosa
// SPDX-License-Identifier: GPL-3.0

#include "ConfigurationPicker.h"
#include "../../../shared/context/CrossConstants.h"
#include "../extensions/Models+UI.h"
#ifdef _WIN32
#include "WindowsConfigurationPicker.h"
#include <wx/window.h>


namespace Passepartout {
std::unique_ptr<ConfigurationPicker> MakeConfigurationPicker(wxWindow &owner, const CrossConstantsType &constants) {
    return std::make_unique<Windows::ConfigurationPicker>(
        owner.GetHandle(), constants.storage.import_directory, constants.imports.max_file_bytes
    );
}
}
#else
#include "ModalConfigurationPicker.h"
#include "../../strings/Strings.h"
#include <wx/filedlg.h>

namespace Passepartout {
std::unique_ptr<ConfigurationPicker> MakeConfigurationPicker(wxWindow &owner, const CrossConstantsType &constants) {
    const auto max_file_bytes = constants.imports.max_file_bytes;
    return std::make_unique<ModalConfigurationPicker>([&owner, max_file_bytes]() -> ConfigurationPickerResult {
        wxFileDialog dialog(&owner, Localized(StringKey::ViewsAppToolbarImportFile), "", "",
            wxFileSelectorDefaultWildcardStr, wxFD_OPEN | wxFD_FILE_MUST_EXIST | wxFD_MULTIPLE);
        if (dialog.ShowModal() != wxID_OK) return {};
        wxArrayString selected;
        dialog.GetPaths(selected);
        std::vector<std::filesystem::path> paths;
        for (const auto &path : selected) paths.push_back(Paths::FromString(path));
        return {std::make_shared<FileConfigurationFiles>(std::move(paths), max_file_bytes), false};
    });
}
}
#endif
