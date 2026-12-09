// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

@testable import CommonLibraryCore
import Partout
import Testing

struct LoggingTests {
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
                format: .init(app: "%t - %m", tunnel: "%t - %c %m"),
                sinceLast: 0,
                options: .withDefaults(
                    maxLevel: .info,
                    maxSize: 0,
                    maxHistoryLines: 0
                ),
                filenames: .init(app: "", tunnel: "")
            ),
            localURL: url,
            target: .app,
            backendFactory: { url, options, privateData in
                #expect(options.format == "%t - %m")
                receivedOptions = options
                receivedPrivateData = privateData
                return MemoryLoggingBackend(url: url, options: options, privateData: privateData)
            }
        )

        #expect(sut.logsPrivateData)
        #expect(receivedPrivateData == true)
        #expect(receivedOptions?.maxLevel == (extensiveLogging ? .debug : .info))
        #expect(receivedOptions?.maxSize == 0)
        #expect(receivedOptions?.maxHistoryLines == 0)
        #expect(sut.maxLevel == receivedOptions?.maxLevel)
        #expect(sut.backend?.url == url)
    }
}
