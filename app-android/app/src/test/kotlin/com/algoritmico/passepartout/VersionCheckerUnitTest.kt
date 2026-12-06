// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

package com.algoritmico.passepartout

import androidx.datastore.core.DataStore
import androidx.datastore.preferences.core.Preferences
import androidx.datastore.preferences.core.emptyPreferences
import com.algoritmico.passepartout.business.strategy.GitHubReleaseStrategy
import com.algoritmico.passepartout.business.managers.VersionChecker
import com.algoritmico.passepartout.business.managers.VersionCheckerException
import com.algoritmico.passepartout.business.managers.VersionCheckerStrategy
import com.algoritmico.passepartout.context.AndroidConstants
import com.algoritmico.passepartout.context.AppLog
import com.algoritmico.passepartout.context.NoOpAppLogBackend
import com.algoritmico.passepartout.models.ChangelogEntry
import com.algoritmico.passepartout.models.SemanticVersion
import com.algoritmico.passepartout.observables.VersionObservable
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.cancel
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.runBlocking
import org.junit.Assert.assertNotNull
import org.junit.Assert.fail
import org.junit.Assert.assertNull
import org.junit.Test

class VersionCheckerUnitTest {
    @Test
    fun malformedPayloadIsClassifiedAsUnexpectedResponse() = runBlocking {
        for (response in listOf("invalid JSON", "[]", "{}", "{\"name\":null}", "{\"name\":12}")) {
            val strategy = GitHubReleaseStrategy(
                logTag = "test", releaseURL = "https://example.invalid/release",
                changelogURL = { "" }, rateLimit = 0.0,
                fetcher = { response.toByteArray() }
            )
            try {
                strategy.latestVersion(null)
                fail("Expected malformed response rejection")
            } catch (error: VersionCheckerException.UnexpectedResponse) {
                // The manager regression test verifies this error clears the cache and UI.
            }
        }
    }

    @Test
    fun clearsUpdateAfterEqualOlderOrMalformedRelease() = runBlocking {
        val previousBackend = AppLog.setBackend(NoOpAppLogBackend)
        val scope = CoroutineScope(SupervisorJob() + Dispatchers.Unconfined)
        val store = object : DataStore<Preferences> {
            override val data = MutableStateFlow(emptyPreferences())
            override suspend fun updateData(transform: suspend (Preferences) -> Preferences): Preferences {
                return transform(data.value).also { data.value = it }
            }
        }
        val strategy = object : VersionCheckerStrategy {
            var version = SemanticVersion(2, 0, 0)
            var error: Exception? = null
            override suspend fun latestVersion(sinceTimestamp: Long?): SemanticVersion {
                error?.let { throw it }
                return version
            }
            override suspend fun fetchChangelog(build: String): List<ChangelogEntry> = emptyList()
        }
        val checker = VersionChecker(
            logTag = "test", store = store, coroutineScope = scope,
            strategy = strategy, currentVersion = "1.2.3",
            downloadURL = "https://example.invalid/android", eventConstants = AndroidConstants.Events()
        )
        val observable = VersionObservable(checker, scope)
        try {
            for (version in listOf(SemanticVersion(1, 2, 3), SemanticVersion(1, 0, 0), null)) {
                strategy.version = SemanticVersion(2, 0, 0)
                strategy.error = null
                checker.checkLatestRelease()
                assertNotNull(observable.state.value.latestRelease)

                strategy.error = VersionCheckerException.RateLimit
                checker.checkLatestRelease()
                assertNotNull(observable.state.value.latestRelease)
                strategy.error = IllegalStateException("Network failure")
                checker.checkLatestRelease()
                assertNotNull(observable.state.value.latestRelease)

                strategy.error = if (version == null) VersionCheckerException.UnexpectedResponse else null
                if (version != null) strategy.version = version
                checker.checkLatestRelease()
                assertNull(observable.state.value.latestRelease)
            }
        } finally {
            observable.close()
            checker.close()
            scope.cancel()
            AppLog.setBackend(previousBackend)
        }
    }
}
