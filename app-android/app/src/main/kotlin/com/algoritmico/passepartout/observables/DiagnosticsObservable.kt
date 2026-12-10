// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

package com.algoritmico.passepartout.observables

import android.annotation.SuppressLint
import com.algoritmico.passepartout.context.AppLog
import io.partout.PartoutLog
import io.partout.models.LogLine
import kotlinx.serialization.json.Json
import android.app.ActivityManager
import android.app.ApplicationExitInfo
import android.content.ClipData
import android.content.Context
import android.content.Intent
import android.net.Uri
import android.os.Build
import androidx.core.content.FileProvider
import com.algoritmico.passepartout.business.extensions.body
import com.algoritmico.passepartout.business.extensions.issues
import com.algoritmico.passepartout.business.extensions.runCatchingNonFatal
import com.algoritmico.passepartout.business.extensions.subject
import com.algoritmico.passepartout.business.extensions.versionString
import com.algoritmico.passepartout.context.AndroidConstants
import com.algoritmico.passepartout.context.androidSystemInformation
import com.algoritmico.passepartout.models.AppConfiguration
import com.algoritmico.passepartout.models.Issue
import com.algoritmico.passepartout.models.IssueAttachment
import com.algoritmico.passepartout.ui.Strings
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.async
import kotlinx.coroutines.coroutineScope
import kotlinx.coroutines.withContext
import java.io.File
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import java.util.UUID
import java.util.concurrent.TimeUnit

class DiagnosticsObservable(
    private val tags: AndroidConstants.Tags,
    private val diagnosticsConstants: AndroidConstants.Diagnostics,
    private val tunnelLog: suspend (Long) -> String?,
    private val tunnelLogFile: File
) {
    suspend fun availableTunnelLogs(): List<Pair<Date, File>> = withContext(Dispatchers.IO) {
        PartoutLog.availableLogs(tunnelLogFile).sortedByDescending { it.first }
    }

    suspend fun removeTunnelLog(file: File) = withContext(Dispatchers.IO) {
        check(file.delete() || !file.exists()) { "Unable to delete log: ${file.name}" }
    }

    suspend fun purgeTunnelLogs() = withContext(Dispatchers.IO) {
        PartoutLog.purgeLogs(tunnelLogFile)
    }

    suspend fun issue(
        context: Context,
        appConfiguration: AppConfiguration,
        comment: String
    ): Issue = coroutineScope {
        val appContext = context.applicationContext
        val appLog = async {
            logs(tags.appTags, diagnosticsConstants.logViewHours)
                .toIssueAttachment(appConfiguration.appLogPath)
        }
        val tunnelLog = async {
            logs(tags.serviceTags, diagnosticsConstants.logViewHours)
                .toIssueAttachment(appConfiguration.tunnelLogPath)
        }
        val exitReasons = async(Dispatchers.IO) {
            appContext.exitReasonsAttachment(diagnosticsConstants)
        }
        val systemInformation = context.androidSystemInformation()
        Issue(
            id = UUID.randomUUID(),
            comment = comment,
            appLine = "${appConfiguration.bundle.displayName} ${appConfiguration.bundle.versionString} [${appConfiguration.bundle.distributionTarget}]",
            purchasedProducts = emptyList(),
            attachments = if (AppLog.logsPrivateData) {
                listOfNotNull(exitReasons.await())
            } else {
                listOfNotNull(appLog.await(), tunnelLog.await(), exitReasons.await())
            },
            osLine = systemInformation.osLine,
            deviceLine = systemInformation.deviceLine
        )
    }

    suspend fun sendEmail(
        context: Context,
        appConfiguration: AppConfiguration,
        comment: String
    ) {
        val report = issue(
            context = context.applicationContext,
            appConfiguration = appConfiguration,
            comment = comment
        )
        val attachments = withContext(Dispatchers.IO) {
            report.attachmentUris(context, diagnosticsConstants)
        }
        context.openIssueEmail(
            appConfiguration = appConfiguration,
            issue = report,
            attachments = attachments,
            diagnosticsConstants = diagnosticsConstants
        )
    }

    suspend fun logs(tags: Collection<String>, hours: Long): List<String> {
        val since = System.currentTimeMillis() - TimeUnit.HOURS.toMillis(hours)
        if (tags.any { it in this.tags.serviceTags }) {
            val live = runCatchingNonFatal { tunnelLog(since) }.getOrNull()
            if (live != null) return Json.decodeFromString<List<LogLine>>(live).map { it.message }
            return withContext(Dispatchers.IO) {
                tunnelLogFile.takeIf { it.exists() }?.readLines() ?: emptyList()
            }
        }
        return withContext(Dispatchers.IO) {
            PartoutLog.flush()
            PartoutLog.live(since).map { it.message }
        }
    }

    private fun List<String>.toIssueAttachment(filename: String): IssueAttachment? {
        if (isEmpty()) {
            return null
        }
        val content = joinToString(separator = "\n")
            .toByteArray(Charsets.UTF_8)
        return IssueAttachment(
            filename = filename,
            content = content
        )
    }
}

private fun Context.openIssueEmail(
    appConfiguration: AppConfiguration,
    issue: Issue,
    attachments: List<Uri>,
    diagnosticsConstants: AndroidConstants.Diagnostics
) {
    val template = assets.open(diagnosticsConstants.issueTemplateFilename).bufferedReader(Charsets.UTF_8).use { it.readText() }
    val intent = Intent(Intent.ACTION_SEND_MULTIPLE).apply {
        type = diagnosticsConstants.issueEmailMimeType
        putExtra(Intent.EXTRA_EMAIL, arrayOf(appConfiguration.constants.emails.issues))
        putExtra(Intent.EXTRA_SUBJECT, issue.subject)
        putExtra(Intent.EXTRA_TEXT, issue.body(template))
        if (attachments.isNotEmpty()) {
            putParcelableArrayListExtra(Intent.EXTRA_STREAM, ArrayList(attachments))
            addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
            clipData = attachments.toClipData(this@openIssueEmail, diagnosticsConstants)
        }
    }
    startActivity(Intent.createChooser(intent, Strings.Unlocalized.Issues.emailChooserTitle))
}

private fun Issue.attachmentUris(
    context: Context,
    diagnosticsConstants: AndroidConstants.Diagnostics
): List<Uri> {
    return attachments.map {
        it.toAttachmentUri(context, diagnosticsConstants)
    }
}

private fun IssueAttachment.toAttachmentUri(
    context: Context,
    diagnosticsConstants: AndroidConstants.Diagnostics
): Uri {
    val directory = File(context.cacheDir, diagnosticsConstants.issueCacheDirectory).apply {
        mkdirs()
    }
    val file = File(directory, File(filename).name).apply {
        writeBytes(content)
    }
    return FileProvider.getUriForFile(
        context,
        "${context.packageName}.fileprovider",
        file
    )
}

private fun List<Uri>.toClipData(
    context: Context,
    diagnosticsConstants: AndroidConstants.Diagnostics
): ClipData? {
    val first = firstOrNull() ?: return null
    return ClipData.newUri(context.contentResolver, Strings.Unlocalized.Issues.logsClipLabel, first).apply {
        drop(1).forEach {
            addItem(ClipData.Item(it))
        }
    }
}

private val AppConfiguration.appLogPath: String
    get() = constants.log.filenames.app

private val AppConfiguration.tunnelLogPath: String
    get() = constants.log.filenames.tunnel

@SuppressLint("NewApi")
private fun Context.exitReasonsAttachment(
    diagnosticsConstants: AndroidConstants.Diagnostics
): IssueAttachment? {
    if (Build.VERSION.SDK_INT < Build.VERSION_CODES.R) {
        return null
    }
    val exitReasons = runCatchingNonFatal {
        getSystemService(ActivityManager::class.java)
            ?.getHistoricalProcessExitReasons(packageName, 0, diagnosticsConstants.exitReasonsLimit)
    }.getOrNull()
        ?.takeIf {
            it.isNotEmpty()
        } ?: return null

    return IssueAttachment(
        filename = diagnosticsConstants.exitReasonsFilename,
        content = exitReasons.toExitReasonsText().toByteArray(Charsets.UTF_8)
    )
}

@SuppressLint("NewApi")
private fun List<ApplicationExitInfo>.toExitReasonsText(): String {
    return mapIndexed { index, exitInfo ->
        exitInfo.toDiagnosticsText(index)
    }.joinToString(separator = "\n")
}

@SuppressLint("NewApi")
private fun ApplicationExitInfo.toDiagnosticsText(index: Int): String {
    return buildString {
        appendLine("#${index + 1}")
        appendLine("timestamp: ${exitReasonTimestampFormatter.format(Date(timestamp))}")
        appendLine("process: ${processName}")
        appendLine("pid: $pid")
        appendLine("reason: ${reason.exitReasonDescription()} ($reason)")
        appendLine("status: $status")
        appendLine("importance: $importance")
        appendLine("pss: $pss KB")
        appendLine("rss: $rss KB")
        val exitDescription = description
        if (!exitDescription.isNullOrBlank()) {
            appendLine("description: $exitDescription")
        }
    }
}

@SuppressLint("NewApi")
private fun Int.exitReasonDescription(): String {
    return when (this) {
        ApplicationExitInfo.REASON_ANR -> "ANR"
        ApplicationExitInfo.REASON_CRASH -> "crash"
        ApplicationExitInfo.REASON_CRASH_NATIVE -> "native crash"
        ApplicationExitInfo.REASON_DEPENDENCY_DIED -> "dependency died"
        ApplicationExitInfo.REASON_EXCESSIVE_RESOURCE_USAGE -> "excessive resource usage"
        ApplicationExitInfo.REASON_EXIT_SELF -> "exit self"
        ApplicationExitInfo.REASON_FREEZER -> "freezer"
        ApplicationExitInfo.REASON_INITIALIZATION_FAILURE -> "initialization failure"
        ApplicationExitInfo.REASON_LOW_MEMORY -> "low memory"
        ApplicationExitInfo.REASON_OTHER -> "other"
        ApplicationExitInfo.REASON_PACKAGE_STATE_CHANGE -> "package state change"
        ApplicationExitInfo.REASON_PACKAGE_UPDATED -> "package updated"
        ApplicationExitInfo.REASON_PERMISSION_CHANGE -> "permission change"
        ApplicationExitInfo.REASON_SIGNALED -> "signaled"
        ApplicationExitInfo.REASON_UNKNOWN -> "unknown"
        ApplicationExitInfo.REASON_USER_REQUESTED -> "user requested"
        ApplicationExitInfo.REASON_USER_STOPPED -> "user stopped"
        else -> "unrecognized"
    }
}

private val exitReasonTimestampFormatter: SimpleDateFormat
    get() = SimpleDateFormat("yyyy-MM-dd HH:mm:ss.SSS Z", Locale.US)
