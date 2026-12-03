// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

package com.algoritmico.passepartout

import androidx.compose.runtime.AbstractApplier
import androidx.compose.runtime.Composable
import androidx.compose.runtime.Composition
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.Recomposer
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalContext
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.algoritmico.passepartout.business.extensions.JSON
import com.algoritmico.passepartout.models.AppErrorCode
import com.algoritmico.passepartout.observables.AppError
import com.algoritmico.passepartout.ui.extensions.localizedMessage
import io.partout.abi.PartoutException
import io.partout.models.ModuleType
import io.partout.models.ParseErrorInfo
import io.partout.models.PartoutErrorCode
import io.partout.models.WireGuardErrorCode
import kotlinx.coroutines.Dispatchers
import kotlinx.serialization.json.JsonPrimitive
import org.junit.Assert.assertEquals
import org.junit.Test
import org.junit.runner.RunWith

@RunWith(AndroidJUnit4::class)
class ErrorPresentationInstrumentedTest {
    private val secret = "PRIVATE_SECRET"
    private val instrumentation = InstrumentationRegistry.getInstrumentation()
    private val context = instrumentation.targetContext

    @Test
    fun applicationAlertsRetainCauseDetails() {
        val detail = "Operation failed"
        for ((code, expected) in listOf(
            AppErrorCode.couldNotLaunch to detail,
            AppErrorCode.importError to "${context.getString(R.string.errors_app_parsing)} $detail",
            AppErrorCode.other to "${context.getString(R.string.errors_app_other)} $detail"
        )) {
            assertEquals(expected, render { AppError(code, IllegalStateException(detail)).localizedMessage() })
        }
    }

    @Test
    fun partoutFallbackShowsOnlyTheCode() {
        val error = PartoutException(code = PartoutErrorCode.ioFailure, payload = JsonPrimitive(secret))
        assertEquals(
            context.getString(R.string.errors_app_partout, PartoutErrorCode.ioFailure.value),
            render { AppError(AppErrorCode.partout, error).localizedMessage() }
        )
    }

    @Test
    fun parserDisplaysOnlyArgumentsRequestedByTheLocalizedMessage() {
        for ((code, resource) in listOf(
            WireGuardErrorCode.interfaceHasInvalidPrivateKey to R.string.errors_wireguard_interface_private_key_invalid,
            WireGuardErrorCode.peerHasInvalidEndpoint to R.string.errors_wireguard_peer_endpoint_invalid
        )) {
            val info = ParseErrorInfo(
                arguments = listOf(secret),
                recognizedType = ModuleType.WireGuard,
                subCode = code.value,
                line = "PRIVATE_SOURCE_LINE"
            )
            val error = PartoutException(code = PartoutErrorCode.parsing, payload = JSON.encodeElement(info))
            assertEquals(
                context.getString(resource, secret),
                render { AppError(AppErrorCode.partout, error).localizedMessage() }
            )
        }
    }

    private fun render(message: @Composable () -> String): String {
        var result = ""
        instrumentation.runOnMainSync {
            val recomposer = Recomposer(Dispatchers.Main)
            val composition = Composition(object : AbstractApplier<Unit>(Unit) {
                override fun insertTopDown(index: Int, instance: Unit) = Unit
                override fun insertBottomUp(index: Int, instance: Unit) = Unit
                override fun remove(index: Int, count: Int) = Unit
                override fun move(from: Int, to: Int, count: Int) = Unit
                override fun onClear() = Unit
            }, recomposer)
            try {
                composition.setContent {
                    CompositionLocalProvider(
                        LocalContext provides context,
                        LocalConfiguration provides context.resources.configuration
                    ) {
                        result = message()
                    }
                }
            } finally {
                composition.dispose()
                recomposer.cancel()
            }
        }
        return result
    }
}
