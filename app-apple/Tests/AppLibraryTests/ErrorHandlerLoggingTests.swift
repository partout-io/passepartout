// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

@testable import AppLibrary
import CommonLibrary
import Partout
import Testing

@MainActor
@Suite(.serialized)
struct ErrorHandlerLoggingTests {
    @Test(arguments: [false, true])
    func alertLogFollowsPreferenceWhileUIDetailRemainsAvailable(logsPrivateData: Bool) throws {
        let previous = PartoutLogger.default
        defer { PartoutLogger.register(previous) }
        let backend = MemoryLoggingBackend(privateData: logsPrivateData)
        let logger = PartoutLogger(backend: backend, logsPrivateData: logsPrivateData)
        PartoutLogger.register(logger)

        let reason = NSError(domain: "test", code: 1, userInfo: [NSLocalizedDescriptionKey: "private-ui-detail"])
        let error = ABI.AppError.encoding(reason: reason)
        #expect(error.localizedDescription(style: .errorHandler) == "private-ui-detail")
        ErrorHandler.default().handle(error, message: "private-profile-name")

        let line = try #require(backend.live(sinceLast: 60, maxLevel: .debug).last?.message)
        #expect(line.contains("private-ui-detail") == logsPrivateData)
        #expect(line.contains("private-profile-name") == logsPrivateData)
    }
}
