// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

package com.algoritmico.passepartout.ui.diagnostics

import java.io.File
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.LazyListState
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontFamily
import com.algoritmico.passepartout.R
import com.algoritmico.passepartout.business.extensions.runCatchingNonFatal
import com.algoritmico.passepartout.ui.LocalAndroidConstants
import com.algoritmico.passepartout.ui.LocalDiagnosticsObservable
import com.algoritmico.passepartout.ui.LocalErrorHandler
import com.algoritmico.passepartout.ui.theme.LocalTheme
import com.algoritmico.passepartout.ui.theme.ThemeEmptyMessage
import com.algoritmico.passepartout.ui.theme.ThemeProgressView

@Composable
fun LogView(
    modifier: Modifier = Modifier,
    tags: Collection<String>,
    file: File? = null
) {
    val androidConstants = LocalAndroidConstants.current
    val diagnosticsObservable = LocalDiagnosticsObservable.current
    val errorHandler = LocalErrorHandler.current
    val listState = rememberLazyListState()
    var lines by remember(tags, file) {
        mutableStateOf<List<String>?>(null)
    }

    LaunchedEffect(tags, file) {
        lines = null
        runCatchingNonFatal {
            if (file != null) {
                withContext(Dispatchers.IO) { file.readLines() }
            } else {
                diagnosticsObservable.logs(tags, androidConstants.diagnostics.logViewHours)
            }
        }.onSuccess {
            lines = it
        }.onFailure {
            lines = emptyList()
            errorHandler.report(it)
        }
    }

    LaunchedEffect(lines) {
        lines?.lastIndex?.takeIf {
            it >= 0
        }?.let {
            listState.scrollToItem(it)
        }
    }

    when (val currentLines = lines) {
        null -> ThemeProgressView(modifier = modifier)
        emptyList<String>() -> ThemeEmptyMessage(
            text = stringResource(R.string.global_nouns_no_content),
            modifier = modifier
        )
        else -> LogListView(
            modifier = modifier,
            lines = currentLines,
            state = listState
        )
    }
}

@Composable
private fun LogListView(
    modifier: Modifier,
    lines: List<String>,
    state: LazyListState
) {
    val theme = LocalTheme.current

    LazyColumn(
        modifier = modifier.fillMaxSize(),
        state = state,
        contentPadding = PaddingValues(vertical = theme.spacing.small)
    ) {
        itemsIndexed(lines) { _, line ->
            Text(
                text = line,
                modifier = Modifier
                    .fillMaxWidth()
                    .padding(horizontal = theme.spacing.large, vertical = theme.spacing.xSmall),
                style = MaterialTheme.typography.bodySmall,
                fontFamily = FontFamily.Monospace
            )
        }
    }
}
