// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

package com.algoritmico.passepartout.ui.diagnostics

import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.layout.Box
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.MoreVert
import androidx.compose.material3.Checkbox
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.ListItemDefaults
import androidx.compose.material3.MaterialTheme
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.semantics.semantics
import com.algoritmico.passepartout.ui.theme.ThemeImage
import com.algoritmico.passepartout.ui.theme.ThemeImageName
import androidx.compose.material3.ListItem
import androidx.compose.material3.Text
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.runtime.Composable
import com.algoritmico.passepartout.business.extensions.runCatchingNonFatal
import com.algoritmico.passepartout.ui.LocalDiagnosticsObservable
import com.algoritmico.passepartout.ui.LocalErrorHandler
import kotlinx.coroutines.launch
import kotlinx.coroutines.CoroutineScope
import com.algoritmico.passepartout.observables.DiagnosticsObservable
import com.algoritmico.passepartout.observables.ErrorHandler
import java.io.File
import java.text.DateFormat
import java.util.Date
import androidx.compose.runtime.getValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.stringResource
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import com.algoritmico.passepartout.R
import com.algoritmico.passepartout.business.extensions.default
import com.algoritmico.passepartout.models.AppPreferenceKey
import com.algoritmico.passepartout.models.AppPreferences
import com.algoritmico.passepartout.ui.LocalTunnelObservable
import com.algoritmico.passepartout.ui.LocalUserPreferencesObservable
import com.algoritmico.passepartout.observables.UserPreferencesObservable
import com.algoritmico.passepartout.ui.settings.SettingsCoordinatorRoute
import com.algoritmico.passepartout.ui.theme.ThemeList
import com.algoritmico.passepartout.ui.theme.ThemeNavigatingButton
import com.algoritmico.passepartout.ui.theme.ThemeSwitchRow
import com.algoritmico.passepartout.ui.theme.themeListSection

@OptIn(ExperimentalFoundationApi::class)
@Composable
fun DiagnosticsView(
    state: DiagnosticsLogState,
    modifier: Modifier = Modifier,
    onLiveLog: (SettingsCoordinatorRoute) -> Unit,
    onLogFile: (File) -> Unit
) {
    val dateFormatter = remember { DateFormat.getDateTimeInstance(DateFormat.MEDIUM, DateFormat.MEDIUM) }
    LaunchedEffect(state) { state.refresh() }
    val userPreferencesObservable = LocalUserPreferencesObservable.current
    val preferences by userPreferencesObservable.preferences.collectAsStateWithLifecycle(
        initialValue = AppPreferences.default
    )
    val tunnelState by LocalTunnelObservable.current.state.collectAsStateWithLifecycle()
    val hasEnabledProfiles = tunnelState.activeProfiles.values.any { it.isEnabled }
    val liveLogHeader = stringResource(R.string.views_diagnostics_sections_live)
    val tunnelLogsHeader = stringResource(R.string.views_diagnostics_sections_tunnel)
    val preferencesHeader = stringResource(R.string.global_nouns_preferences)
    ThemeList(modifier = modifier) {
        themeListSection(header = liveLogHeader) {
            item {
                ThemeNavigatingButton(
                    title = stringResource(R.string.views_diagnostics_rows_app),
                    onClick = {
                        onLiveLog(SettingsCoordinatorRoute.AppLog)
                    }
                )
            }
            item {
                ThemeNavigatingButton(
                    title = stringResource(R.string.views_diagnostics_rows_tunnel),
                    onClick = {
                        onLiveLog(SettingsCoordinatorRoute.TunnelLog)
                    }
                )
            }
        }
        themeListSection(header = preferencesHeader) {
            item {
                ThemeSwitchRow(
                    title = stringResource(R.string.views_diagnostics_rows_extensive_logging),
                    supportingText = if (!hasEnabledProfiles)
                        stringResource(R.string.views_diagnostics_rows_extensive_logging_subtitle)
                    else
                        stringResource(R.string.views_diagnostics_rows_include_private_data_disable_profiles),
                    checked = preferences.extensiveLogging,
                    enabled = !hasEnabledProfiles,
                    onCheckedChange = { isChecked ->
                        userPreferencesObservable.updatePreferences(
                            fields = listOf(AppPreferenceKey.extensiveLogging)
                        ) { it.copy(extensiveLogging = isChecked) }
                    }
                )
            }
            item {
                ThemeSwitchRow(
                    title = stringResource(R.string.views_diagnostics_rows_include_private_data),
                    supportingText = if (!hasEnabledProfiles)
                        stringResource(R.string.views_diagnostics_rows_include_private_data_subtitle)
                    else
                        stringResource(R.string.views_diagnostics_rows_include_private_data_disable_profiles),
                    enabled = !hasEnabledProfiles,
                    checked = preferences.logsPrivateData,
                    onCheckedChange = { isChecked ->
                        userPreferencesObservable.updateLogsPrivateData(isChecked)
                    }
                )
            }
        }
        themeListSection(header = tunnelLogsHeader) {
            items(state.tunnelLogs.size, key = { state.tunnelLogs[it].second.absolutePath }) { index ->
                val (date, file) = state.tunnelLogs[index]
                val isSelected = file.absolutePath in state.selectedPaths
                ListItem(
                    modifier = Modifier
                        .combinedClickable(
                            enabled = !state.isUpdating,
                            onClick = { if (state.isSelecting) state.toggleSelection(file) else onLogFile(file) },
                            onLongClick = { state.toggleSelection(file) },
                            onLongClickLabel = stringResource(R.string.global_actions_select)
                        )
                        .semantics { selected = isSelected },
                    colors = ListItemDefaults.colors(
                        containerColor = if (isSelected) MaterialTheme.colorScheme.secondaryContainer
                        else MaterialTheme.colorScheme.surface
                    ),
                    headlineContent = { Text(dateFormatter.format(date)) },
                    leadingContent = if (state.isSelecting) ({
                        Checkbox(checked = isSelected, onCheckedChange = null)
                    }) else null,
                    trailingContent = if (!state.isSelecting) ({
                        ThemeImage(ThemeImageName.navigate, null)
                    }) else null
                )
            }
        }
        themeListSection {
            item {
                ReportIssueButton()
            }
        }
    }
}

private suspend fun UserPreferencesObservable.updateLogsPrivateData(
    isEnabled: Boolean
) {
    updatePreferences(
        fields = listOf(AppPreferenceKey.logsPrivateData)
    ) {
        it.copy(logsPrivateData = isEnabled)
    }
}


@Composable
fun rememberDiagnosticsLogState(): DiagnosticsLogState {
    val diagnostics = LocalDiagnosticsObservable.current
    val errorHandler = LocalErrorHandler.current
    val scope = rememberCoroutineScope()
    return remember(diagnostics, errorHandler, scope) { DiagnosticsLogState(diagnostics, errorHandler, scope) }
}

class DiagnosticsLogState(
    private val diagnostics: DiagnosticsObservable,
    private val errorHandler: ErrorHandler,
    private val scope: CoroutineScope
) {
    var tunnelLogs by mutableStateOf<List<Pair<Date, File>>>(emptyList())
        private set
    var selectedPaths by mutableStateOf<Set<String>>(emptySet())
        private set
    var isUpdating by mutableStateOf(false)
        private set
    val isSelecting: Boolean get() = selectedPaths.isNotEmpty()

    fun clearSelection() { selectedPaths = emptySet() }

    fun toggleSelection(file: File) {
        val path = file.absolutePath
        selectedPaths = if (path in selectedPaths) selectedPaths - path else selectedPaths + path
    }

    fun deleteSelected() {
        val files = tunnelLogs.map { it.second }.filter { it.absolutePath in selectedPaths }
        refresh { files.forEach { diagnostics.removeTunnelLog(it) } }
    }

    fun deleteAll() = refresh { diagnostics.purgeTunnelLogs() }

    fun refresh(action: suspend () -> Unit = {}) {
        if (isUpdating) return
        isUpdating = true
        scope.launch {
            try {
                runCatchingNonFatal { action() }.onFailure { errorHandler.report(it) }
                runCatchingNonFatal {
                    tunnelLogs = diagnostics.availableTunnelLogs()
                    selectedPaths = selectedPaths.intersect(tunnelLogs.map { it.second.absolutePath }.toSet())
                }.onFailure { errorHandler.report(it) }
            } finally {
                isUpdating = false
            }
        }
    }
}

@Composable
fun DiagnosticsLogActions(state: DiagnosticsLogState) {
    var menuExpanded by remember { mutableStateOf(false) }
    if (state.isSelecting) {
        IconButton(enabled = !state.isUpdating, onClick = state::deleteSelected) {
            ThemeImage(ThemeImageName.contextRemove, stringResource(R.string.global_actions_delete))
        }
    } else {
        Box {
            IconButton(
                enabled = state.tunnelLogs.isNotEmpty() && !state.isUpdating,
                onClick = { menuExpanded = true }
            ) {
                Icon(Icons.Default.MoreVert, stringResource(R.string.views_diagnostics_rows_remove_tunnel_logs))
            }
            DropdownMenu(expanded = menuExpanded, onDismissRequest = { menuExpanded = false }) {
                DropdownMenuItem(
                    text = { Text(stringResource(R.string.views_diagnostics_rows_remove_tunnel_logs)) },
                    onClick = {
                        menuExpanded = false
                        state.deleteAll()
                    }
                )
            }
        }
    }
}
