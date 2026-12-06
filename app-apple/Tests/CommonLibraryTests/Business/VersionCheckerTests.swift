// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

import Partout
import Testing

@BusinessActor
struct VersionCheckerTests {
    let downloadURL = URL(string: "http://")!

    @Test
    func detectUpdate() async throws {
        let preferences = AppPreferencesStore()
        let sut = VersionChecker(
            preferences: preferences,
            strategy: MockStrategy(),
            currentVersion: "1.2.3",
            downloadURL: downloadURL
        )
        #expect(sut.latestRelease == nil)
        await sut.checkLatestRelease()
        let latest = try #require(sut.latestRelease)
        #expect(latest.url == downloadURL)
        #expect(latest == sut.latestRelease)
        #expect(preferences[\.lastCheckedVersion] == "4.10.20")
    }

    @Test
    func ignoreUpdateIfUpToDate() async throws {
        let preferences = AppPreferencesStore()
        let sut = VersionChecker(
            preferences: preferences,
            strategy: MockStrategy(),
            currentVersion: "5.0.0",
            downloadURL: downloadURL
        )
        #expect(sut.latestRelease == nil)
        await sut.checkLatestRelease()
        let latest = sut.latestRelease
        #expect(latest == nil)
        #expect(sut.latestRelease == nil)
    }

    @Test
    func triggerRateLimitOnMultipleChecks() async throws {
        let preferences = AppPreferencesStore()
        let strategy = MockStrategy()
        let sut = VersionChecker(
            preferences: preferences,
            strategy: strategy,
            currentVersion: "5.0.0",
            downloadURL: downloadURL
        )
        #expect(sut.latestRelease == nil)

        var lastChecked = preferences[\.lastCheckedVersionDate]
        #expect(lastChecked == nil)

        _ = await sut.checkLatestRelease()
        lastChecked = preferences[\.lastCheckedVersionDate]
        _ = try #require(lastChecked)
        #expect(!strategy.didHitRateLimit)

        _ = await sut.checkLatestRelease()
        #expect(strategy.didHitRateLimit)
    }

    @Test
    func emitCachedUpdateOnRateLimit() async throws {
        var storedPreferences = ABI.AppPreferences.default()
        storedPreferences.lastCheckedVersionDate = Date()
        storedPreferences.lastCheckedVersion = "4.10.20"
        let preferences = AppPreferencesStore(storedPreferences)
        let sut = VersionChecker(
            preferences: preferences,
            strategy: RateLimitedStrategy(),
            currentVersion: "1.2.3",
            downloadURL: downloadURL
        )
        let events = sut.didChange.subscribe()

        async let receivedEvent = firstEvent(in: events)
        await sut.checkLatestRelease()

        let event = try await receivedEvent
        switch event {
        case .new(let payload):
            #expect(payload.release?.version == ABI.SemanticVersion("4.10.20"))
            #expect(payload.release?.url == downloadURL)
        }
    }

    @Test
    func clearsPreviouslyPublishedUpdate() async throws {
        let strategy = MockStrategy()
        let sut = VersionChecker(
            preferences: AppPreferencesStore(),
            strategy: strategy,
            currentVersion: "1.2.3",
            downloadURL: downloadURL
        )
        let first = sut.didChange.subscribe()
        await sut.checkLatestRelease()
        if case .new(let payload) = try await firstEvent(in: first) {
            #expect(payload.release != nil)
        }

        for version in ["1.2.3", "1.0.0"] {
            strategy.version = version
            let next = sut.didChange.subscribe()
            await sut.checkLatestRelease()
            if case .new(let payload) = try await firstEvent(in: next) {
                #expect(payload.release == nil)
            }
            #expect(sut.latestRelease == nil)
        }
    }

    @Test
    func malformedResponseClearsCachedReleaseButTransientFailurePreservesIt() async throws {
        let preferences = AppPreferencesStore()
        let strategy = MockStrategy()
        let sut = VersionChecker(
            preferences: preferences,
            strategy: strategy,
            currentVersion: "1.2.3",
            downloadURL: downloadURL
        )
        await sut.checkLatestRelease()
        #expect(sut.latestRelease != nil)
        let checkedDate = preferences[\.lastCheckedVersionDate]

        strategy.error = VersionCheckerTestError.timeout
        let failedEvents = sut.didChange.subscribe()
        await sut.checkLatestRelease()
        if case .new(let payload) = try await firstEvent(in: failedEvents) {
            #expect(payload.release != nil)
        }
        #expect(preferences[\.lastCheckedVersion] == "4.10.20")
        #expect(preferences[\.lastCheckedVersionDate] == checkedDate)

        strategy.error = ABI.AppError.unexpectedResponse
        let malformedEvents = sut.didChange.subscribe()
        await sut.checkLatestRelease()
        if case .new(let payload) = try await firstEvent(in: malformedEvents) {
            #expect(payload.release == nil)
        }
        #expect(sut.latestRelease == nil)
        #expect(preferences[\.lastCheckedVersion] == nil)
        #expect(try #require(preferences[\.lastCheckedVersionDate]) >= #require(checkedDate))

        strategy.error = ABI.AppError.rateLimit
        let cachedEvents = sut.didChange.subscribe()
        await sut.checkLatestRelease()
        if case .new(let payload) = try await firstEvent(in: cachedEvents) {
            #expect(payload.release == nil)
        }
    }

    @Test
    func fetchChangelogDelegatesToStrategy() async throws {
        let sut = VersionChecker(
            preferences: AppPreferencesStore(),
            strategy: MockStrategy(),
            currentVersion: "1.2.3",
            downloadURL: downloadURL
        )

        let entries = try await sut.fetchChangelog(of: "4.10.20")

        #expect(entries == [
            ABI.ChangelogEntry(id: 0, comment: "4.10.20")
        ])
    }
}

private final class MockStrategy: VersionCheckerStrategy, @unchecked Sendable {
    // Only allow once
    var didHitRateLimit = false
    var version = "4.10.20"
    var error: (any Error)?

    func latestVersion(since: Date) async throws -> ABI.SemanticVersion {
        if let error { throw error }
        if since > .distantPast {
            didHitRateLimit = true
        }
        return ABI.SemanticVersion(version)!
    }

    func fetchChangelog(of build: String) async throws -> [ABI.ChangelogEntry] {
        [ABI.ChangelogEntry(id: 0, comment: build)]
    }
}

private final class RateLimitedStrategy: VersionCheckerStrategy {
    func latestVersion(since: Date) async throws -> ABI.SemanticVersion {
        throw ABI.AppError.rateLimit
    }

    func fetchChangelog(of build: String) async throws -> [ABI.ChangelogEntry] {
        []
    }
}

private enum VersionCheckerTestError: Error {
    case timeout
    case finished
}

private func firstEvent(in stream: AsyncStream<ABI.VersionEvent>) async throws -> ABI.VersionEvent {
    try await withThrowingTaskGroup(of: ABI.VersionEvent?.self) { group in
        group.addTask {
            var iterator = stream.makeAsyncIterator()
            return await iterator.next()
        }
        group.addTask {
            try await Task.sleep(for: .seconds(1))
            throw VersionCheckerTestError.timeout
        }

        guard let event = try await group.next() ?? nil else {
            throw VersionCheckerTestError.finished
        }
        group.cancelAll()
        return event
    }
}
