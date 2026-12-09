// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

import Partout

public func pspLog(
    _ category: ABI.AppLogCategory,
    _ level: ABI.AppLogLevel,
    _ message: @autoclosure () -> String
) {
    pspLog(nil, category, level, message())
}

public func pspLog(
    _ profileId: Profile.ID?,
    _ category: ABI.AppLogCategory,
    _ level: ABI.AppLogLevel,
    _ message: @autoclosure () -> String
) {
    pp_log_id(profileId, category.partoutCategory, level.partoutLevel, message())
}

public func pspLogLevel(
    extensiveLogging: Bool,
    defaultLevel: LogLevel
) -> LogLevel {
    extensiveLogging ? .debug : defaultLevel
}

public var pspLogsPrivateData: Bool {
    PartoutLogger.default.logsPrivateData
}

public func pspLogUpdate(maxLevel: LogLevel? = nil, logsPrivateData: Bool? = nil) {
    PartoutLogger.update(maxLevel: maxLevel, logsPrivateData: logsPrivateData)
}

public func pspLogReset(at url: URL) throws {
    try PartoutLogger.reset(at: url)
}

public func pspLogLive(sinceLast: TimeInterval) -> [LogLine] {
    let logger = PartoutLogger.default
    return logger.backend?.live(sinceLast: sinceLast, maxLevel: logger.maxLevel) ?? []
}

public func pspLogFlush() {
    PartoutLogger.default.backend?.flush()
}

public func pspLogEntriesAvailable(at url: URL) -> [ABI.LogEntry] {
    PartoutLogger
        .availableLogs(at: url)
        .sorted {
            $0.key > $1.key
        }
        .map {
            ABI.LogEntry(date: $0, url: $1)
        }
}

public func pspLogEntriesPurge(at url: URL) {
    PartoutLogger
        .purgeLogs(at: url)
}

// MARK: - Registration

public enum LoggingTarget {
    case app
    case tunnel
}

@discardableResult
public func pspLogRegister(
    for target: LoggingTarget,
    with appConfiguration: ABI.AppConfiguration,
    preferences: AppPreferencesStore,
    localURL: URL?,
    backendFactory: (URL, LogOptions, Bool) throws -> any LoggingBackend
) rethrows -> PartoutLoggerContext {
    let logger = try PartoutLogger.logger(
        preferences: preferences,
        parameters: appConfiguration.constants.log,
        localURL: localURL,
        messageFormatter: target == .tunnel ? tunnelLogMessage : nil,
        backendFactory: backendFactory
    )
    PartoutLogger.register(logger)
    logger.logPreamble(
        versionString: appConfiguration.bundle.versionString,
        parameters: appConfiguration.constants.log
    )
    return .global
}

/// Format profile context consistently for Swift and native records.
func tunnelLogMessage(_ context: PartoutLoggerContext, _ message: String) -> String {
    let prefix = "[\(context.profileId?.uuidString.prefix(8) ?? "GLOBAL")]"
    return "\(prefix) \(message)"
}

// MARK: - Helpers

extension PartoutLogger {
    static func logger(
        preferences: AppPreferencesStore,
        parameters: ABI.AppConstants.Log,
        localURL: URL?,
        messageFormatter: PrintFunction? = nil,
        backendFactory: (URL, LogOptions, Bool) throws -> any LoggingBackend
    ) rethrows -> PartoutLogger {
        var options = parameters.options
        options.maxLevel = pspLogLevel(
            extensiveLogging: preferences[\.extensiveLogging],
            defaultLevel: options.maxLevel
        )
        let privateData = preferences[\.logsPrivateData]
        return PartoutLogger(
            backend: try localURL.map { try backendFactory($0, options, privateData) },
            maxLevel: options.maxLevel,
            logsPrivateData: privateData,
            willPrint: messageFormatter ?? { $1 }
        )
    }

    fileprivate func logPreamble(versionString: String, parameters: ABI.AppConstants.Log) {
        let level = parameters.options.maxLevel
        appendLog(level, message: "")
        appendLog(level, message: "--- BEGIN ---")
        appendLog(level, message: "")

        let systemInfo = SystemInformation()
        appendLog(level, message: "App: \(versionString)")
        appendLog(level, message: "OS: \(systemInfo.osString)")
        if let deviceString = systemInfo.deviceString {
            appendLog(level, message: "Device: \(deviceString)")
        }
        appendLog(level, message: "")

        if let url = backend?.url {
            pspLog(.app, .debug, "Log to: \(url)")
        }
    }
}

// MARK: - Mappers

private extension ABI.AppLogCategory {
    var partoutCategory: LoggerCategory {
        LoggerCategory(rawValue: id)
    }
}

private extension ABI.AppLogLevel {
    var partoutLevel: LogLevel {
        switch self {
        case .debug: .debug
        case .info: .info
        case .notice: .notice
        case .error: .error
        case .fault: .fault
        }
    }
}
