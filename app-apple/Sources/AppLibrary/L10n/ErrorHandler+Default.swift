// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

import CommonLibrary
import SwiftUI

extension ErrorHandler {
    public static func `default`() -> ErrorHandler {
        ErrorHandler(
            defaultTitle: Strings.Unlocalized.appName,
            dismissTitle: Strings.Global.Nouns.ok,
            errorDescription: {
                ABI.AppError($0).localizedDescription(style: .errorHandler)
            },
            beforeAlert: {
                let detail = $0.debugDescription(withSensitiveData: PartoutLogger.default.logsPrivateData)
                pspLog(.app, .error, "Error handler being presented: \(detail)")
            }
        )
    }
}
