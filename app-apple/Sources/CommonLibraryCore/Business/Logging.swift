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
    PartoutLogger.shared.logsPrivateData
}

public func pspLogUpdate(maxLevel: LogLevel? = nil, logsPrivateData: Bool? = nil) {
    PartoutLogger.shared.update(maxLevel, logsPrivateData)
}

public func pspLogReset(at url: URL) throws {
    try PartoutLogger.reset(at: url)
}

public func pspLogLive(sinceLast: TimeInterval) -> [LogLine] {
    PartoutLogger.shared.live(sinceLast, PartoutLogger.shared.maxLevel)
}

public func pspLogLiveFormatted(_ parameters: ABI.AppConstants.Log) -> [String] {
    pspLogLive(sinceLast: parameters.sinceLast).map(\.message)
}

public func pspLogFlush() {
    PartoutLogger.shared.flush()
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

public func pspLogRegister(
    for target: LoggingTarget,
    with appConfiguration: ABI.AppConfiguration,
    preferences: AppPreferencesStore,
    localURL: URL?,
    configure: (URL, LogOptions, Bool) -> Void
) {
    PartoutLogger.configure(
        preferences: preferences,
        parameters: appConfiguration.constants.log,
        localURL: localURL,
        target: target,
        configure: configure
    )
    PartoutLogger.shared.logPreamble(
        versionString: appConfiguration.bundle.versionString,
        parameters: appConfiguration.constants.log
    )
    if let localURL {
        pspLog(.app, .debug, "Log to: \(localURL)")
    }
}

// MARK: - Helpers

extension PartoutLogger {
    static func configure(
        preferences: AppPreferencesStore,
        parameters: ABI.AppConstants.Log,
        localURL: URL?,
        target: LoggingTarget,
        configure: (URL, LogOptions, Bool) -> Void
    ) {
        var options = parameters.options
        options.format = target == .tunnel ? parameters.format.tunnel : parameters.format.app
        options.maxLevel = pspLogLevel(
            extensiveLogging: preferences[\.extensiveLogging],
            defaultLevel: options.maxLevel
        )
        let privateData = preferences[\.logsPrivateData]
        if let localURL { configure(localURL, options, privateData) }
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
