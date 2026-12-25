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

// FIXME: ###, Keep until all profile features are implemented.
// Filter only at daemon startup so persistence always receives the original profile.
class TunnelProfileRuntime(
    private val delegate: PartoutRuntimeProtocol,
    private val logTag: String
) : PartoutRuntimeProtocol by delegate {
    override fun daemonStart(
        profile: String,
        cacheDir: String,
        controller: NativeTunnelControllerJNI,
        minDataCountDelta: Long,
        cryptoBackend: Int,
        featureFlags: Long
    ): Long {
        val connectionProfile = JSON.decode<TaggedProfile>(profile).withoutUnimplementedFeatures {
            AppLog.w(logTag, "Ignoring unimplemented feature: $it")
        }
        return delegate.daemonStart(
            JSON.encode(connectionProfile),
            cacheDir,
            controller,
            minDataCountDelta,
            cryptoBackend,
            featureFlags
        )
    }
}
