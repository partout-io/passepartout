// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

package com.algoritmico.passepartout.business.extensions

import io.partout.extensions.moduleId
import io.partout.extensions.moduleType
import io.partout.abi.PartoutException
import io.partout.models.ModuleType
import io.partout.models.OpenVPNCredentialsOTPMethod
import io.partout.models.TaggedModule
import io.partout.models.TaggedModuleOpenVPN
import io.partout.models.OpenVPNErrorCode
import io.partout.models.ParseErrorInfo
import io.partout.models.PartoutErrorCode
import io.partout.models.PartoutErrorPair
import io.partout.models.TaggedProfile
import io.partout.models.WireGuardErrorCode
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.contentOrNull
import kotlinx.serialization.json.jsonPrimitive

val TaggedProfile.fingerprint: String?
    get() = (userInfo as? JsonObject)
        ?.get("fingerprint")
        ?.jsonPrimitive
        ?.content

fun PartoutErrorPair.Companion.openVPN(code: OpenVPNErrorCode): PartoutErrorPair =
    PartoutErrorPair(PartoutErrorCode.openVPN, code.value)

fun PartoutErrorPair.Companion.wireGuard(code: WireGuardErrorCode): PartoutErrorPair =
    PartoutErrorPair(PartoutErrorCode.wireGuard, code.value)

val PartoutException.errorPair: PartoutErrorPair
    get() {
        val subCode = (payload as? JsonObject)?.get("subCode") as? JsonPrimitive
        return PartoutErrorPair(code, subCode?.contentOrNull)
    }

val PartoutException.parseErrorInfo: ParseErrorInfo?
    get() = if (code == PartoutErrorCode.parsing) {
        payload?.let { runCatching { JSON.decodeElement<ParseErrorInfo>(it) }.getOrNull() }
    } else null

val PartoutException.isOpenVPNPassphraseRequired: Boolean
    get() {
        val info = parseErrorInfo ?: return false
        return info.recognizedType == ModuleType.OpenVPN &&
            info.subCode in setOf(
                OpenVPNErrorCode.passphraseRequired.value,
                OpenVPNErrorCode.unableToDecrypt.value
            )
    }

val TaggedModule.isUnimplemented: Boolean
    get() = when (moduleType) {
        ModuleType.IP, ModuleType.OnDemand, ModuleType.DNS, ModuleType.HTTPProxy -> true
        else -> false
    }

fun TaggedProfile.withoutUnimplementedFeatures(onDenied: (String) -> Unit): TaggedProfile {
    // FIXME: ###, Support unimplemented features later
    val deniedIds = modules.filter { it.isUnimplemented }.mapNotNull { it.moduleId }.toSet()
    val allowedModules = modules.filter { module ->
        val type = module.moduleType
        if (module.isUnimplemented) {
            onDenied(requireNotNull(type).value)
            false
        } else true
    }.map { module ->
        val credentials = (module as? TaggedModuleOpenVPN)?.value?.credentials
        if (credentials != null && credentials.otpMethod != OpenVPNCredentialsOTPMethod.none) {
            onDenied("OpenVPN OTP")
            module.copy(value = module.value.copy(credentials = credentials.copy(
                otpMethod = OpenVPNCredentialsOTPMethod.none,
                otp = null
            )))
        } else module
    }
    return copy(modules = allowedModules, activeModulesIds = activeModulesIds - deniedIds)
}
