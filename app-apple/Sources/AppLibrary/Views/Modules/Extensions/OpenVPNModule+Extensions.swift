// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

import CommonLibrary
import SwiftUI

extension OpenVPNModule.Builder: InteractiveViewProviding {
    public func prepareForInteractiveLogin(in editor: ProfileEditor) {
        guard let method = credentials?.otpMethod, method != .none else { return }
        // Keep requesting fresh codes after the missing username has been supplied.
        var module = self
        module.isInteractive = true
        module.credentials?.otp = nil
        editor.saveModule(module, activating: false)
    }

    public func interactiveView(with editor: ProfileEditor, onSubmit: @escaping () -> Void) -> some View {
        OpenVPNCredentialsGroup(
            draft: editor[self],
            isAuthenticating: true,
            onSubmit: onSubmit
        )
    }
}
