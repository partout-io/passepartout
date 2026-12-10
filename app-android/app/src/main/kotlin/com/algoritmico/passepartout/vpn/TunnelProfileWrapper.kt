// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

package com.algoritmico.passepartout.vpn

import com.algoritmico.passepartout.business.extensions.JSON
import com.algoritmico.passepartout.business.extensions.withoutUnimplementedFeatures
import com.algoritmico.passepartout.context.AppLog
import io.partout.NativeTunnelControllerJNI
import io.partout.PartoutRuntimeProtocol
import io.partout.models.TaggedProfile

// Filter only at daemon startup so persistence always receives the original profile.
class TunnelProfileWrapper(
    private val delegate: PartoutRuntimeProtocol,
    private val logTag: String
) : PartoutRuntimeProtocol by delegate {
    override fun partoutDaemonStart(
        profile: String,
        cacheDir: String,
        controller: NativeTunnelControllerJNI,
        minDataCountDelta: Long,
        cryptoBackend: Int,
        featureFlags: Long
    ): Int {
        val connectionProfile = JSON.decode<TaggedProfile>(profile).withoutUnimplementedFeatures {
            AppLog.w(logTag, "Ignoring unimplemented feature: $it")
        }
        return delegate.partoutDaemonStart(
            JSON.encode(connectionProfile),
            cacheDir,
            controller,
            minDataCountDelta,
            cryptoBackend,
            featureFlags
        )
    }
}
