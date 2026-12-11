// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

import AppResources
import AppStrings
import CommonLibrary
@preconcurrency import NetworkExtension
import os
import Partout
import PartoutRuntime
import TunnelLibrary

extension NSObject: @retroactive @unchecked Sendable {}

final class PacketTunnelProvider: NEPacketTunnelProvider, @unchecked Sendable {
    private var context: TunnelContextProtocol?

    override func startTunnel(options: [String: NSObject]? = nil) async throws {
        let distributionTarget: ABI.DistributionTarget
#if PP_BUILD_MAC
        distributionTarget = .developerID
#else
        distributionTarget = .appStore
#endif
        let appConfiguration = Resources.newAppConfiguration(
            distributionTarget: distributionTarget,
            buildTarget: .tunnel
        )
        // The app may propagate its local preferences on manual start
        let isInteractive = options?[TunnelObservable.Options.isManualKey] == true as NSNumber
        var invalidStartPreferences = false
        let startPreferences: ABI.AppPreferences? = {
            guard let encodedPreferences = options?[TunnelObservable.Options.appPreferences] as? Data else {
                return nil
            }
            do {
                return try ABI.decode(ABI.AppPreferences.self, from: encodedPreferences)
            } catch {
                invalidStartPreferences = true
                return nil
            }
        }()

        // Update or fetch existing preferences
        let preferences = AppPreferencesStore({
            let persistedPreferences = UserDefaultsAppPreferences(defaults: .standard)
            if let startPreferences {
                persistedPreferences.copy(startPreferences)
                assert(persistedPreferences.serialized() == startPreferences)
            }
            return persistedPreferences
        }())

        // Register once with the loaded preferences, before decoding the profile.
        pspLogRegister(
            for: .tunnel,
            with: appConfiguration,
            preferences: preferences,
            localURL: appConfiguration.urlForTunnelLog,
            configure: { PartoutLoggingBackend.configure(url: $0, options: $1, privateData: $2) }
        )
        pspLog(.app, .notice, "Partout version: \(PartoutRuntime.version)")
        pspLog(.app, .notice, "Partout version (Swift): \(PartoutCore.version)")
        if invalidStartPreferences {
            pspLog(.app, .error, "Unable to decode startTunnel() preferences")
        }

        let preferenceSource = startPreferences == nil ? "persisted" : "app start"
        pspLog(.app, .info, "PTP: Preferences (\(preferenceSource)): \(preferences.serialized())")

        // Create the tunnel context
        do {
            context = try await TunnelContext.forProduction(
                neProvider: self,
                appConfiguration: appConfiguration,
                preferences: preferences
            )
        } catch TunnelContext.RuntimeError.unsupportedProviders {
            //
        }
        context?.log(.app, .notice, "Start PTP")
        do {
            try await context?.start(isInteractive: isInteractive)
        } catch ABI.AppError.interactiveLogin {
            await displayInteractiveLoginMessage()
            throw ABI.AppError.interactiveLogin
        }
    }

    override func stopTunnel(with reason: NEProviderStopReason) async {
        guard let context else { return }
        pspLog(.app, .notice, "Stop PTP, reason: \(String(describing: reason))")
        await context.stop()
    }

    override func cancelTunnelWithError(_ error: Error?) {
        guard let context else { return }
        pspLog(.app, .info, "Cancel PTP, error: \(String(describing: error))")
        context.cancel(error)
        super.cancelTunnelWithError(error)
    }

    override func handleAppMessage(_ messageData: Data) async -> Data? {
        guard let context else { return nil }
        return await context.sendMessage(messageData)
    }

    /// Asks NetworkExtension to present the system VPN message, then returns.
    /// The completion handler runs for both acknowledgement and presentation
    /// failure, so startup cannot remain waiting when the message is dismissed
    /// or cannot be shown.
    private func displayInteractiveLoginMessage() async {
        let message = Strings.Errors.App.interactiveLogin
        await withCheckedContinuation { (continuation: CheckedContinuation<Void, Never>) in
            let resumed = OSAllocatedUnfairLock(initialState: false)
            displayMessage(message) { _ in
                let shouldResume = resumed.withLock { didResume -> Bool in
                    if didResume {
                        return false
                    }
                    didResume = true
                    return true
                }
                if shouldResume {
                    continuation.resume()
                }
            }
        }
    }

//    override func wake() {
//        if let runtime {
//            runtime.wake()
//            return
//        }
//    }
//
//    override func sleep() async {
//        if let runtime {
//            await runtime.sleep()
//            return
//        }
//    }
}
