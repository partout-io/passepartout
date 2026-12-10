// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

package com.algoritmico.passepartout

import io.partout.PartoutLog
import java.io.File
import java.nio.file.Files
import org.junit.Assert.*
import org.junit.Test

class LogFilesUnitTest {
    @Test
    fun listsAndPurgesArchivesWhilePreservingCurrentAndUnrelatedFiles() {
        val directory = Files.createTempDirectory("log-files").toFile()
        try {
            val current = File(directory, "app.log")
            val expired = File(directory, "app.log.old")
            val recent = File(directory, "app.log.recent")
            val unrelated = File(directory, "other.log")
            val now = System.currentTimeMillis()
            listOf(current, expired, recent, unrelated).forEachIndexed { index, file ->
                file.writeText("content")
                assertTrue(file.setLastModified(now - (4 - index) * 10000))
            }
            assertEquals(setOf(current, expired, recent), PartoutLog.availableLogs(current).map { it.second }.toSet())
            PartoutLog.purgeLogs(current, maxAge = 25, includingCurrent = false)
            assertTrue(current.exists())
            assertFalse(expired.exists())
            assertTrue(recent.exists())
            assertTrue(unrelated.exists())
            PartoutLog.purgeLogs(current)
            assertFalse(current.exists())
            assertFalse(recent.exists())
            assertTrue(unrelated.exists())
        } finally {
            directory.deleteRecursively()
        }
    }

    @Test
    fun listsAndPurgesFilesWithIdenticalModificationDates() {
        val directory = Files.createTempDirectory("log-dates").toFile()
        try {
            val current = File(directory, "app.log")
            val archive = File(directory, "app.log.archive")
            val timestamp = System.currentTimeMillis()
            listOf(current, archive).forEach {
                it.writeText("content")
                assertTrue(it.setLastModified(timestamp))
            }
            assertEquals(setOf(current, archive), PartoutLog.availableLogs(current).map { it.second }.toSet())
            PartoutLog.purgeLogs(current)
            assertFalse(current.exists())
            assertFalse(archive.exists())
        } finally {
            directory.deleteRecursively()
        }
    }

    @Test
    fun resetEmptiesOnlyAnExistingFile() {
        val directory = Files.createTempDirectory("log-reset").toFile()
        try {
            val file = File(directory, "app.log")
            PartoutLog.reset(file)
            assertFalse(file.exists())
            file.writeText("private content")
            PartoutLog.reset(file)
            assertEquals("", file.readText())
            assertEquals(listOf(file), directory.listFiles()!!.toList())
        } finally {
            directory.deleteRecursively()
        }
    }
}
