// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

package com.algoritmico.passepartout.business.models

import io.partout.extensions.interactiveModule
import io.partout.models.OpenVPNCredentials
import io.partout.models.OpenVPNCredentialsOTPMethod
import io.partout.models.TaggedModuleOpenVPN
import io.partout.models.TaggedProfile

/** Input for one prompt; the prepared profile is persisted when submitted. */
class InteractiveLogin(val original: TaggedProfile) {
    private val module = original.interactiveModule as? TaggedModuleOpenVPN
    private val saved = module?.value?.credentials
    // FIXME: ###, Support unimplemented features later
    // Restore with the OTP credential preparation below and remove tunnel OTP suppression:
    // val needsOTP = saved?.otpMethod?.let { it != OpenVPNCredentialsOTPMethod.none } ?: false
    val needsOTP = false
    var username: String = saved?.username.orEmpty()
    var password: String = ""

    fun connectionProfile(): TaggedProfile {
        // Restore later (with io.partout.extensions.withInteractiveLogin):
        // return original.withInteractiveLogin(
        //     username = username,
        //     password = password,
        //     otp = if (needsOTP) password else null
        // )
        val target = module ?: return original
        val credentials = saved?.copy(username = username, password = password)
            ?: OpenVPNCredentials(username, password, OpenVPNCredentialsOTPMethod.none)
        // Only update entered credentials; the tunnel wrapper suppresses OTP.
        return original.copy(modules = original.modules.map {
            if (it === target) target.copy(value = target.value.copy(credentials = credentials)) else it
        })
    }
}
