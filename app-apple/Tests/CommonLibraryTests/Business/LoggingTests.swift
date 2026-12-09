// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

@testable import CommonLibraryCore
import Partout
import Testing

struct LoggingTests {
    @Test
    func givenLogContext_whenFormatting_thenUsesOnlyItsProfileIdentity() {
        #expect(tunnelLogMessage(.global, "Initialized") == "[GLOBAL] Initialized")
        let context = PartoutLoggerContext(Profile.ID(uuidString: "abcdef12-1111-1111-1111-111111111111")!)
        #expect(tunnelLogMessage(context, "Connected") == "[ABCDEF12] Connected")
        // Message text cannot impersonate record context.
        #expect(tunnelLogMessage(.global, "[ABCDEF12] Connected") == "[GLOBAL] [ABCDEF12] Connected")
    }

    @Test(arguments: [false, true])
    func givenPreferences_whenConfigureLogging_thenFactoryReceivesResolvedSettings(extensiveLogging: Bool) {
        var preferences = ABI.AppPreferences.default()
        preferences.logsPrivateData = true
        preferences.extensiveLogging = extensiveLogging
        var receivedOptions: LogOptions?
        var receivedPrivateData: Bool?
        let url = URL(fileURLWithPath: "unused")
        let sut = PartoutLogger.logger(
            preferences: AppPreferencesStore(preferences),
            parameters: .init(
                tag: "tests",
                formatter: .init(timestamp: "", message: ""),
                sinceLast: 0,
                options: .init(
                    maxLevel: .info,
                    maxSize: 0,
                    maxBufferedLines: 0
                ),
                filenames: .init(app: "", tunnel: "")
            ),
            localURL: url,
            backendFactory: { url, options, privateData in
                receivedOptions = options
                receivedPrivateData = privateData
                return MemoryLoggingBackend(url: url, options: options, privateData: privateData)
            }
        )

        #expect(sut.logsPrivateData)
        #expect(receivedPrivateData == true)
        #expect(receivedOptions?.maxLevel == (extensiveLogging ? .debug : .info))
        #expect(receivedOptions?.maxSize == 0)
        #expect(receivedOptions?.maxBufferedLines == 0)
        #expect(sut.maxLevel == receivedOptions?.maxLevel)
        #expect(sut.backend?.url == url)
    }
}
