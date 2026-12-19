// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

import CommonLibrary
import SwiftUI

public struct OpenVPNCredentialsGroup: View {
    enum Field: Hashable {
        case username

        case password

        case otp
    }

    static func loginFields(for credentials: OpenVPN.Credentials.Builder, authUserPass: Bool) -> [Field] {
        if credentials.otpMethod == .none {
            return [.username, .password]
        }
        return authUserPass && credentials.username.isEmpty ? [.username, .otp] : [.otp]
    }

    @State
    private var fields: [Field] = [.username, .password]

    @Environment(\.appConfiguration)
    private var appConfiguration

    @ObservedObject
    private var draft: ModuleDraft<OpenVPNModule.Builder>

    private let isAuthenticating: Bool

    private let onSubmit: (() -> Void)?

    @State
    private var builder = OpenVPN.Credentials.Builder()

    @State
    private var paywallReason: PaywallReason?

    @FocusState
    private var focusedField: Field?

    public init(
        draft: ModuleDraft<OpenVPNModule.Builder>,
        isAuthenticating: Bool = false,
        onSubmit: (() -> Void)? = nil
    ) {
        self.draft = draft
        self.isAuthenticating = isAuthenticating
        self.onSubmit = onSubmit
    }

    public var body: some View {
        debugChanges()
        return Group {
#if !os(tvOS)
            if !isAuthenticating {
                interactiveSection
            }
#endif
            inputSection
        }
        .themeAnimation(on: draft.module.isInteractive, category: .modules)
        .themeAnimation(on: builder, category: .modules)
        .onLoad(perform: onLoad)
        .onChange(of: builder, onChange)
        .modifier(ModuleDynamicPaywallModifier(reason: $paywallReason))
    }
}

private extension OpenVPNCredentialsGroup {
    var interactiveSection: some View {
        Group {
            Toggle(isOn: $draft.module.isInteractive) {
                HStack {
                    Text(Strings.Modules.Openvpn.Credentials.interactive)
                    PurchaseRequiredView(
                        requiring: requiredFeatures,
                        reason: $paywallReason
                    )
                }
            }
            .themeContainerEntry(subtitle: Strings.Modules.Openvpn.Credentials.Interactive.footer)

            if appConfiguration.bundle.distributionTarget.supportsAllFeatures &&
                draft.module.isInteractive && !isAuthenticating {
                Picker(Strings.Unlocalized.otp, selection: $builder.otpMethod) {
                    ForEach(otpMethods, id: \.self) {
                        Text($0.localizedDescription(style: .entity))
                    }
                }
                .themeContainerEntry(subtitle: builder.otpMethod.localizedDescription(style: .approachDescription).nilIfEmpty)
            }
        }
        .themeContainer()
    }

    var inputSection: some View {
        Group {
            if fields.contains(.username) {
                usernameField
            }
            if fields.contains(.password) {
                passwordField
            }
            if fields.contains(.otp) {
                otpField
            }
        }
        .themeSection(footer: inputFooter)
    }

    var inputFooter: String? {
        if isAuthenticating {
            return builder.otpMethod.localizedDescription(style: .approachDescription)
                .nilIfEmpty
        }
        return nil
    }

    var usernameField: some View {
        ThemeTextField(Strings.Global.Nouns.username, text: $builder.username, placeholder: Strings.Placeholders.username)
            .textContentType(.username)
            .focused($focusedField, equals: .username)
    }

    var passwordField: some View {
        ThemeSecureField(title: Strings.Global.Nouns.password, text: $builder.password, placeholder: Strings.Placeholders.secret)
            .textContentType(.password)
            .focused($focusedField, equals: .password)
            .onSubmit {
                if builder.otpMethod == .none {
                    onSubmit?()
                }
            }
    }

    var otpField: some View {
        ThemeSecureField(
            title: Strings.Unlocalized.otp,
            text: $builder.otp ?? "",
            placeholder: Strings.Placeholders.secret
        )
        .textContentType(.oneTimeCode)
        .focused($focusedField, equals: .otp)
        .onSubmit {
            if builder.otpMethod != .none {
                onSubmit?()
            }
        }
    }
}

private extension OpenVPNCredentialsGroup {
    var requiredFeatures: Set<ABI.AppFeature>? {
        draft.module.isInteractive && builder.otpMethod != .none ? [.otp] : nil
    }

    var otpMethods: [OpenVPN.Credentials.OTPMethod] {
        [.none, .append, .encode]
    }

    func onLoad() {
        builder = draft.module.credentials?.builder() ?? OpenVPN.Credentials.Builder()
        builder.otp = nil
        if isAuthenticating {
            fields = Self.loginFields(
                for: builder,
                authUserPass: draft.module.configurationBuilder?.authUserPass == true
            )
            if fields.contains(.password) {
                builder.password = ""
            }
            focusedField = fields.first
        }
    }

    func onChange() {
        draft.module.credentials = builder.build()
    }
}

// MARK: - Previews

#Preview {
    let module = OpenVPNModule.Builder()
    let editor = ProfileEditor(modules: [module])

    struct ContentView: View {
        let editor: ProfileEditor

        let module: OpenVPNModule.Builder

        var body: some View {
            NavigationStack {
                OpenVPNCredentialsGroup(
                    draft: editor[module]
                )
            }
        }
    }

    return ContentView(editor: editor, module: module)
        .withMockEnvironment()
}
