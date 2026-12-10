// SPDX-FileCopyrightText: 2026 Davide De Rosa
// SPDX-License-Identifier: GPL-3.0

package com.algoritmico.passepartout.business.strategy

import io.partout.PartoutRuntime

class PartoutWireGuardKeyGenerator(private val runtime: PartoutRuntime) : WireGuardKeyGenerator {
    override fun newPrivateKey(): String? = runtime.wireGuardGenKey()

    override fun publicKey(privateKey: String): String? = runtime.wireGuardPubKey(privateKey)
}
