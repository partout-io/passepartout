// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

import Partout

@BusinessActor
public final class GitHubReleaseStrategy: VersionCheckerStrategy {
    private let releaseURL: URL

    private let changelogURL: @Sendable (_ build: String) -> URL

    private let rateLimit: TimeInterval

    private let fetcher: @Sendable (URL, _ cached: Bool) async throws -> Data

    public nonisolated init(
        releaseURL: URL,
        changelogURL: @escaping @Sendable (_ build: String) -> URL,
        rateLimit: TimeInterval,
        fetcher: @escaping @Sendable (URL, _ cached: Bool) async throws -> Data
    ) {
        self.releaseURL = releaseURL
        self.changelogURL = changelogURL
        self.rateLimit = rateLimit
        self.fetcher = fetcher
    }

    public func latestVersion(since: Date) async throws -> ABI.SemanticVersion {
        if since > .distantPast {
            let elapsed = -since.timeIntervalSinceNow
            guard elapsed >= rateLimit else {
                pspLog(.app, .debug, "Version (GitHub): elapsed \(elapsed) < \(rateLimit)")
                throw ABI.AppError.rateLimit
            }
        }
        let data = try await fetcher(releaseURL, true)
        let json: VersionJSON
        do {
            json = try ABI.decode(VersionJSON.self, from: data)
        } catch is DecodingError {
            throw ABI.AppError.unexpectedResponse
        }
        let newVersion = json.name
        guard let semNew = ABI.SemanticVersion(newVersion) else {
            pspLog(.app, .error, "Version (GitHub): unparsable release name '\(newVersion)'")
            throw ABI.AppError.unexpectedResponse
        }
        return semNew
    }

    public func fetchChangelog(of build: String) async throws -> [ABI.ChangelogEntry] {
        pspLog(.app, .info, "CHANGELOG: Load for build \(build)")
        let url = changelogURL(build)
        pspLog(.app, .info, "CHANGELOG: Fetching \(url)")
        do {
            let data = try await fetcher(url, false)
            guard let text = String(data: data, encoding: .utf8) else {
                throw ABI.AppError.notFound
            }
            pspLog(.app, .info, "CHANGELOG: Fetched \(data.count) bytes")
            return text
                .split(separator: "\n")
                .enumerated()
                .compactMap {
                    ABI.ChangelogEntry($0.offset, line: String($0.element))
                }
        } catch {
            pspLog(.app, .error, "CHANGELOG: Unable to fetch: \(error)")
            throw error
        }
    }
}

private extension GitHubReleaseStrategy {
    struct VersionJSON: Decodable, Sendable {
        enum CodingKeys: String, CodingKey {
            case name

            case tagName = "tag_name"
        }

        let name: String

        let tagName: String
    }
}
