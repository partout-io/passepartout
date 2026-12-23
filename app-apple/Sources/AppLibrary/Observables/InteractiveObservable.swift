// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

import CommonLibrary

@MainActor @Observable
public final class InteractiveObservable {
    public typealias CompletionBlock = (Profile) throws -> Void

    public var isPresented = false

    public private(set) var editor = ProfileEditor()

    public private(set) var moduleId: UniqueID?

    var interactiveProvider: (any InteractiveViewProviding)? {
        guard let moduleId else { return nil }
        return editor.module(withId: moduleId) as? any InteractiveViewProviding
    }

    private var onComplete: CompletionBlock?

    public init() {
    }

    public func present(with profile: Profile, onComplete: CompletionBlock?) {
        moduleId = profile.interactiveModules?.first?.id
        editor = ProfileEditor()
        editor.load(profile.editable(), isShared: false)
        interactiveProvider?.prepareForInteractiveLogin(in: editor)
        self.onComplete = onComplete
        isPresented = true
    }

    public func complete() throws {
        isPresented = false
        let newProfile = try editor.buildAndUpdate()
        try onComplete?(newProfile)
    }
}
