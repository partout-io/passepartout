// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

import CommonLibrary
import Foundation

@MainActor @Observable
final class ProfileImporter {
    typealias ImportBlock = @Sendable (URL, String?) async throws -> Void

    var isPresentingPassphrase = false

    var currentPassphrase = ""

    private(set) var urlsRequiringPassphrase: [URL] = []

    var nextURL: URL? {
        urlsRequiringPassphrase.first
    }

    func tryImport(
        urls: [URL],
        block: @escaping ImportBlock
    ) async throws {
        var withPassphrase: [URL] = []

        for url in urls {
            do {
                try await importURL(
                    url,
                    withPassphrase: nil,
                    block: block
                )
            } catch {
                let appError = ABI.AppError(error)
                switch appError {
                case .partout(let error) where error.isOpenVPNPassphraseRequired:
                    withPassphrase.append(url)
                    continue
                default:
                    pspLog(.profiles, .fault, "Unable to import URL: \(error)")
                    throw appError
                }
            }
        }

        urlsRequiringPassphrase = withPassphrase
        if !urlsRequiringPassphrase.isEmpty {
            scheduleNextImport()
        }
    }

    func reImport(
        url: URL,
        block: @escaping ImportBlock
    ) async throws {
        defer { scheduleNextImport() }
        do {
            try await importURL(
                url,
                withPassphrase: currentPassphrase,
                block: block
            )
            urlsRequiringPassphrase.removeFirst()
        } catch {
            guard case .partout(let cause) = ABI.AppError(error), cause.isOpenVPNPassphraseRequired else {
                throw error
            }
        }
    }

    func cancelImport() {
        urlsRequiringPassphrase.removeFirst()
        scheduleNextImport()
    }
}

private extension ProfileImporter {
    func scheduleNextImport() {
        guard !urlsRequiringPassphrase.isEmpty else {
            return
        }
        Task {
            // XXX: re-present same alert after artificial delay
            try? await Task.sleep(for: .milliseconds(500))
            currentPassphrase = ""
            isPresentingPassphrase = true
        }
    }

    func importURL(
        _ url: URL,
        withPassphrase passphrase: String?,
        block: @escaping ImportBlock
    ) async throws {
        let didStartAccess = url.startAccessingSecurityScopedResource()
        defer {
            if didStartAccess {
                url.stopAccessingSecurityScopedResource()
            }
        }
        try await block(url, passphrase)
    }
}
