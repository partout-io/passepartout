// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

package com.algoritmico.passepartout.context

import android.content.Context
import io.partout.PartoutLog
import io.partout.PartoutRuntimeProtocol
import io.partout.models.LogLevel
import com.algoritmico.passepartout.models.AppConstantsLog
import java.io.File

enum class AppLogLevel {
    DEBUG,
    INFO,
    WARN,
    ERROR
}

interface AppLogBackend {
    fun log(
        level: AppLogLevel,
        tag: String,
        message: String,
        error: Throwable? = null
    )
}

object AppLog {
    @Volatile
    var logsPrivateData = false

    @Volatile
    private var backend: AppLogBackend = AndroidAppLogBackend

    fun setBackend(backend: AppLogBackend): AppLogBackend {
        val previous = this.backend
        this.backend = backend
        return previous
    }

    fun resetBackend() {
        backend = AndroidAppLogBackend
    }

    private var defaultLevel = LogLevel.info
    private var tunnelFile: File? = null

    fun file(context: Context, filename: String): File = File(File(context.filesDir, "logs"), filename)

    fun configure(context: Context, runtime: PartoutRuntimeProtocol, tag: String,
                  parameters: AppConstantsLog, tunnel: Boolean, extensive: Boolean, privateData: Boolean) {
        if (!tunnel) tunnelFile = file(context, parameters.filenames.tunnel)
        defaultLevel = parameters.options.maxLevel
        logsPrivateData = privateData
        val options = parameters.options.copy(
            format = if (tunnel) parameters.format.tunnel else parameters.format.app,
            maxLevel = if (extensive) LogLevel.debug else defaultLevel
        )
        PartoutLog.configure(runtime, tag,
            file(context, if (tunnel) parameters.filenames.tunnel else parameters.filenames.app),
            options, privateData)
    }

    fun update(extensive: Boolean, privateData: Boolean) {
        val resetTunnel = logsPrivateData && !privateData
        logsPrivateData = privateData
        PartoutLog.update(if (extensive) LogLevel.debug else defaultLevel, privateData)
        if (resetTunnel) tunnelFile?.takeIf { it.exists() }?.writeText("")
    }

    fun flush() = PartoutLog.flush()

    fun d(tag: String, message: String, error: Throwable? = null) {
        log(AppLogLevel.DEBUG, tag, message, error)
    }

    fun i(tag: String, message: String, error: Throwable? = null) {
        log(AppLogLevel.INFO, tag, message, error)
    }

    fun w(tag: String, message: String, error: Throwable? = null) {
        log(AppLogLevel.WARN, tag, message, error)
    }

    fun e(tag: String, message: String, error: Throwable? = null) {
        log(AppLogLevel.ERROR, tag, message, error)
    }

    private fun log(level: AppLogLevel, tag: String, message: String, error: Throwable?) {
        if (error != null && !logsPrivateData) {
            backend.log(level, tag, "$message (${error.javaClass.name})")
            return
        }
        backend.log(level, tag, message, error)
    }
}

object NoOpAppLogBackend : AppLogBackend {
    override fun log(
        level: AppLogLevel,
        tag: String,
        message: String,
        error: Throwable?
    ) = Unit
}

private object AndroidAppLogBackend : AppLogBackend {
    override fun log(
        level: AppLogLevel,
        tag: String,
        message: String,
        error: Throwable?
    ) {
        write {
            when (level) {
                AppLogLevel.DEBUG -> PartoutLog.d(tag, message, error)
                AppLogLevel.INFO -> PartoutLog.i(tag, message, error)
                AppLogLevel.WARN -> PartoutLog.w(tag, message, error)
                AppLogLevel.ERROR -> PartoutLog.e(tag, message, error)
            }
        }
    }

    private inline fun write(block: () -> Unit) {
        try {
            block()
        } catch (error: RuntimeException) {
            // Local JVM tests use mockable android.jar, where Log methods throw.
            if (error.message?.contains("not mocked") != true) {
                throw error
            }
        }
    }
}
