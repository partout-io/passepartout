// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

package com.algoritmico.passepartout

import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import io.partout.PartoutLog
import io.partout.PartoutRuntime
import io.partout.models.LogLevel
import io.partout.models.LogOptions
import java.io.File
import java.util.UUID
import org.junit.Assert.*
import org.junit.Test
import org.junit.runner.RunWith

@RunWith(AndroidJUnit4::class)
class NativeLoggingInstrumentedTest {
    @Test
    fun nativeLoggingPreservesUnicodeFiltersAndResetsPrivateHistory() {
        val context = InstrumentationRegistry.getInstrumentation().targetContext
        val file = File(context.cacheDir, "logging-${UUID.randomUUID()}/test.log")
        val options = LogOptions("%m", LogLevel.info, 1024 * 1024, 0, 0, 262144, 262144)
        PartoutLog.configure(PartoutRuntime(), "NativeLoggingTest", file, options, true)
        try {
            PartoutLog.d("test", "filtered")
            PartoutLog.i("test", "Unicode: café 🔒")
            val lines = PartoutLog.live(0)
            assertEquals(listOf("Partout initialized", "Unicode: café 🔒"), lines.map { it.message })
            assertEquals("test", lines.last().context?.category)
            PartoutLog.flush()
            assertTrue(file.readText().contains("Unicode: café 🔒"))

            PartoutLog.update(LogLevel.debug, true)
            PartoutLog.d("test", "debug enabled")
            assertEquals(3, PartoutLog.live(0).size)
            PartoutLog.update(LogLevel.debug, false)
            assertTrue(PartoutLog.live(0).isEmpty())
            assertEquals("", file.readText())

            PartoutLog.e("test", "Failure", IllegalStateException("secret"))
            val redacted = PartoutLog.live(0).single().message
            assertFalse(redacted.contains("secret"))
            assertTrue(redacted.contains("IllegalStateException"))
            PartoutLog.flush()
        } finally {
            file.parentFile?.deleteRecursively()
        }
    }
}
