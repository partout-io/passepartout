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
        let logger = PartoutLogger.shared
        let previousSettings = logger.settings
        let previousBackend = logger.backend
        defer {
            logger.configure(backend: previousBackend, maxLevel: previousSettings.level, logsPrivateData: previousSettings.privateData)
        }
        let capture = LogCapture()
        logger.configure(backend: capture, maxLevel: .debug, logsPrivateData: logsPrivateData)

        let reason = NSError(domain: "test", code: 1, userInfo: [NSLocalizedDescriptionKey: "private-ui-detail"])
        let error = ABI.AppError.encoding(reason: reason)
        #expect(error.localizedDescription(style: .errorHandler) == "private-ui-detail")
        ErrorHandler.default().handle(error, message: "private-profile-name")

        let line = try #require(capture.message)
        #expect(line.contains("private-ui-detail") == logsPrivateData)
        #expect(line.contains("private-profile-name") == logsPrivateData)
    }
}

private final class LogCapture: LoggingBackend, @unchecked Sendable {
    var message: String?

    func append(_ level: LogLevel, context: LogContext?, message: String) { self.message = message }
    func update(level: LogLevel, privateData: Bool) {}
    func live(sinceLast: TimeInterval, maxLevel: LogLevel) -> [LogLine] { [] }
    func flush() {}
}
