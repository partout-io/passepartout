// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

package com.algoritmico.passepartout

import android.content.Context
import android.content.Intent
import android.net.VpnService
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.algoritmico.passepartout.business.extensions.JSON
import com.algoritmico.passepartout.business.strategy.FileProfileRepository
import com.algoritmico.passepartout.context.AndroidConstants
import com.algoritmico.passepartout.vpn.TunnelProfileRuntime
import com.algoritmico.passepartout.vpn.VpnServiceStore
import io.partout.NativeTunnelControllerJNI
import io.partout.PartoutRuntime
import io.partout.PartoutRuntimeProtocol
import io.partout.PartoutVpnServiceRuntime
import io.partout.abi.PartoutException
import io.partout.models.OpenVPNCredentialsOTPMethod
import io.partout.models.TaggedModuleOpenVPN
import io.partout.models.TaggedProfile
import io.partout.models.TunnelControllerOptions
import io.partout.models.TunnelSnapshot
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.runBlocking
import kotlinx.coroutines.withTimeout
import org.junit.Assert.*
import org.junit.Test
import org.junit.runner.RunWith
import java.io.File
import java.lang.reflect.Proxy
import java.util.UUID

@RunWith(AndroidJUnit4::class)
class TunnelPersistenceInstrumentedTest {
    private class TestService(context: Context) : VpnService() {
        init { attachBaseContext(context) }
    }

    @Test
    fun invalidProfileThrowsNativeStartupError() {
        val context = InstrumentationRegistry.getInstrumentation().targetContext
        val controller = Proxy.newProxyInstance(
            NativeTunnelControllerJNI::class.java.classLoader,
            arrayOf(NativeTunnelControllerJNI::class.java)
        ) { _, call, _ -> error("Unexpected callback: ${call.name}") } as NativeTunnelControllerJNI
        val runtime = PartoutRuntime()
        try {
            val handle = runtime.daemonStart("invalid", context.cacheDir.absolutePath, controller, 0L, 0)
            runtime.daemonStop(handle)
            fail("Invalid profile started a daemon")
        } catch (error: PartoutException) {
            assertEquals(-2, error.result) // PartoutCompletionCodeArgs
        }
    }

    @Test
    fun connectAndRestorePreserveModulesAndOTPInBothStores() = runBlocking {
        // Reachability callbacks require JNI even though daemon startup is faked.
        System.loadLibrary("partout")
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        val context = instrumentation.targetContext
        val id = UUID.randomUUID().toString()
        val filename = "suppression-$id.json"
        val directory = File(context.cacheDir, "suppression-$id").apply { mkdirs() }
        val storage = AndroidConstants.Storage(tunnelProfileFilename = filename)
        val original = JSON.decode<TaggedProfile>("""
            {"id":"$id","name":"Preserve settings","activeModulesIds":["ip","dns","proxy","on-demand","vpn"],
             "modules":[
              {"type":"IP","value":{"id":"ip","mtu":1400}},
              {"type":"DNS","value":{"id":"dns","protocolType":{"type":"cleartext"},"servers":["1.1.1.1"]}},
              {"type":"HTTPProxy","value":{"id":"proxy","bypassDomains":["example.com"]}},
              {"type":"OnDemand","value":{"id":"on-demand","policy":"including","withSSIDs":{"Home":true},"withOtherNetworks":[]}},
              {"type":"OpenVPN","value":{"id":"vpn","credentials":{"username":"user","password":"base-password","otpMethod":"append","otp":"123456"}}}
             ]}
        """.trimIndent())
        // Compare serialized structure, including DNS protocol objects without value equality.
        val originalJSON = JSON.encodeElement(original)
        val repository = FileProfileRepository("SuppressionTest", directory)
        repository.saveProfile(original)
        try {
            for (restoring in listOf(false, true)) {
                val store = VpnServiceStore("SuppressionTest", context, storage)
                val started = CompletableDeferred<String>()
                val stopped = CompletableDeferred<Unit>()
                val handle = 0x123456789ABCDEFL
                val stoppedHandles = mutableListOf<Long>()
                val native = Proxy.newProxyInstance(
                    PartoutRuntimeProtocol::class.java.classLoader,
                    arrayOf(PartoutRuntimeProtocol::class.java)
                ) { _, call, args ->
                    when (call.name) {
                        "version" -> "test"
                        "daemonStart" -> {
                            started.complete(args!![0] as String)
                            handle
                        }
                        "daemonStop" -> {
                            stoppedHandles.add(args!![0] as Long)
                            null
                        }
                        "logInit", "logAppend", "daemonHold" -> null
                        "logFlush", "logUpdate" -> true
                        "logLive" -> "[]".toByteArray()
                        else -> error("Unexpected native call: ${call.name}")
                    }
                } as PartoutRuntimeProtocol
                val engine = object : PartoutVpnServiceRuntime.Engine {
                    override suspend fun prepareStart(version: String, intent: Intent?, profileJSON: String) =
                        PartoutVpnServiceRuntime.StartOptions(false, 0, null, TunnelControllerOptions(emptyList(), false))
                    override suspend fun readLastProfile() = store.readLastProfile()
                    override suspend fun writeLastProfile(json: String) = store.writeLastProfile(json)
                    override suspend fun deleteLastProfile(id: String) { store.deleteLastProfile(id) }
                    override fun onSnapshot(snapshot: TunnelSnapshot) {}
                    override fun onServiceStopped(wasRevoked: Boolean) { stopped.complete(Unit) }
                }
                lateinit var runtime: PartoutVpnServiceRuntime
                instrumentation.runOnMainSync {
                    runtime = PartoutVpnServiceRuntime("SuppressionTest", "SuppressionTest", TestService(context),
                        TunnelProfileRuntime(native, "SuppressionTest"), engine)
                    val intent = if (restoring) null else Intent().putExtra(
                        PartoutVpnServiceRuntime.EXTRA_PROFILE_JSON, JSON.encode(original))
                    runtime.onStartCommand(intent, 0, 1)
                }
                try {
                    val connection = JSON.decode<TaggedProfile>(withTimeout(10000) { started.await() })
                    assertEquals(setOf("vpn"), connection.activeModulesIds)
                    val credentials = (connection.modules.single() as TaggedModuleOpenVPN).value.credentials!!
                    assertEquals(OpenVPNCredentialsOTPMethod.none, credentials.otpMethod)
                    assertNull(credentials.otp)
                } finally {
                    instrumentation.runOnMainSync { runtime.onRevoke() }
                    withTimeout(10000) { stopped.await() }
                    instrumentation.runOnMainSync { runtime.onDestroy() }
                }
                assertEquals(listOf(handle), stoppedHandles)
                assertEquals(originalJSON, JSON.encodeElement(JSON.decode<TaggedProfile>(
                    VpnServiceStore("SuppressionTest", context, storage).readLastProfile())))
                assertEquals(originalJSON, JSON.encodeElement(
                    FileProfileRepository("SuppressionTest", directory).fetchProfiles().single()))
            }
        } finally {
            directory.deleteRecursively()
            File(context.filesDir, filename).delete()
        }
    }
}
