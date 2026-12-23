// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

import SwiftUI

public protocol InteractiveViewProviding {
    associatedtype InteractiveContent: View

    @MainActor
    func prepareForInteractiveLogin(in editor: ProfileEditor)

    @MainActor
    func interactiveView(with editor: ProfileEditor, onSubmit: @escaping () -> Void) -> InteractiveContent
}

extension InteractiveViewProviding {
    @MainActor
    public func prepareForInteractiveLogin(in editor: ProfileEditor) {}
}
