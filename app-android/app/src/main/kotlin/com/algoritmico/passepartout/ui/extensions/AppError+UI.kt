// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

package com.algoritmico.passepartout.ui.extensions

import androidx.compose.runtime.Composable
import androidx.compose.ui.res.stringResource
import com.algoritmico.passepartout.R
import com.algoritmico.passepartout.business.extensions.errorPair
import com.algoritmico.passepartout.business.extensions.parseErrorInfo
import com.algoritmico.passepartout.models.AppErrorCode
import com.algoritmico.passepartout.observables.AppError
import com.algoritmico.passepartout.observables.ProfileImporterException
import com.algoritmico.passepartout.observables.ProfileObservableException
import com.algoritmico.passepartout.observables.fromLastErrorCode
import io.partout.abi.PartoutException
import io.partout.models.OpenVPNErrorCode
import io.partout.abi.errorPair
import io.partout.models.ModuleType
import io.partout.models.PartoutErrorCode
import io.partout.models.PartoutErrorPair
import io.partout.models.WireGuardErrorCode

// Map AppError.Code for ErrorHandler
@Composable
fun AppError.localizedMessage(): String {
    if (cause is ProfileObservableException.AlwaysOnDeletion) {
        return stringResource(R.string.android_vpn_delete_blocked)
    }
    val detail = cause?.localizedMessage
    return when (code) {
        AppErrorCode.binaryFile -> stringResource(R.string.errors_app_import_binary)
        AppErrorCode.couldNotLaunch -> detail ?: stringResource(R.string.errors_app_other)
        AppErrorCode.emptyProducts -> stringResource(R.string.errors_app_empty_products)
        AppErrorCode.emptyProfileName -> stringResource(R.string.errors_app_empty_profile_name)
        AppErrorCode.encoding -> detail ?: stringResource(R.string.errors_app_other)
        AppErrorCode.existingProfileName -> stringResource(R.string.errors_app_duplicate_profile_name)
        AppErrorCode.importError -> when (cause) {
            is ProfileImporterException.Partial -> stringResource(
                R.string.errors_app_import_partial,
                cause.imported,
                cause.total
            )
            else -> stringResource(R.string.errors_app_parsing)
                .appending(detail, separator = " ")
        }
        AppErrorCode.incompatibleModules -> stringResource(R.string.errors_app_incompatible_modules)
        AppErrorCode.incompleteModule -> stringResource(
            R.string.errors_app_incomplete_module,
            stringResource(R.string.global_nouns_unknown)
        )
        AppErrorCode.invalidField -> stringResource(R.string.errors_app_invalid_fields)
        AppErrorCode.malformedModule -> stringResource(
            R.string.errors_app_malformed_module,
            stringResource(R.string.global_nouns_unknown),
            detail ?: "?"
        )
        AppErrorCode.moduleRequiresConnection -> stringResource(
            R.string.errors_app_module_requires_connection,
            stringResource(R.string.global_nouns_unknown),
            "OpenVPN, WireGuard"
        )
        AppErrorCode.noActiveModules -> stringResource(R.string.errors_app_no_active_modules)
        AppErrorCode.other -> stringResource(R.string.errors_app_other)
            .appending(detail, separator = " ")
        AppErrorCode.partout ->
            cause?.partoutDescription() ?: detail ?: stringResource(R.string.errors_app_partout)
        AppErrorCode.permissionDenied -> stringResource(R.string.errors_app_permission_denied)
        AppErrorCode.providersRemoved -> stringResource(R.string.errors_app_providers_removed)
        AppErrorCode.timeout -> stringResource(R.string.errors_app_timeout)
        AppErrorCode.webReceiver -> stringResource(R.string.errors_app_web_receiver)
        AppErrorCode.ineligibleProfile,
        AppErrorCode.interactiveLogin,
        AppErrorCode.ioFailure,
        AppErrorCode.notFound,
        AppErrorCode.rateLimit,
        AppErrorCode.systemExtension,
        AppErrorCode.unexpectedResponse,
        AppErrorCode.urlRequestFailed,
        AppErrorCode.urlRequestUnavailable,
        AppErrorCode.verificationReceiptIsLoading,
        AppErrorCode.verificationRequiredFeatures,
        AppErrorCode.webUploader -> detail ?: stringResource(R.string.errors_app_other)
        AppErrorCode.corruptProviderModule,
        AppErrorCode.multipleTunnels -> error("Unimplemented")
    }
}

data class LocalizedConnectionStatusError(
    private val lastErrorCode: String
) {
    val localizedDescriptionResource: Int
        get() = AppErrorCode.fromLastErrorCode(lastErrorCode)?.localizedStatusResource
            ?: lastErrorCode.errorPair()?.localizedStatusResource
            ?: R.string.errors_tunnel_generic

    // Map error code in the ProfileRow lastErrorCode status text
    @Composable
    fun localizedDescription(): String {
        return stringResource(localizedDescriptionResource)
    }
}

private val AppErrorCode.localizedStatusResource: Int?
    get() = when (this) {
        AppErrorCode.ineligibleProfile -> R.string.errors_app_ineligible
        else -> null
    }

private val PartoutErrorCode.localizedStatusResource: Int?
    get() = when (this) {
        PartoutErrorCode.authentication -> R.string.errors_tunnel_auth
        PartoutErrorCode.crypto -> R.string.errors_tunnel_encryption
        PartoutErrorCode.dnsFailure -> R.string.errors_tunnel_dns
        PartoutErrorCode.timeout -> R.string.global_nouns_timeout
        else -> null
    }

private val PartoutErrorPair.localizedStatusResource: Int?
    get() = when (code) {
        PartoutErrorCode.openVPN -> OpenVPNErrorCode.decode(subCode)?.localizedStatusResource
        PartoutErrorCode.wireGuard -> null
        else -> code.localizedStatusResource
    }

private val OpenVPNErrorCode.localizedStatusResource: Int?
    get() = when (this) {
        OpenVPNErrorCode.compressionMismatch -> R.string.errors_tunnel_compression
        OpenVPNErrorCode.noRouting -> R.string.errors_tunnel_routing
        OpenVPNErrorCode.recoverableAuthentication -> R.string.entities_tunnel_status_activating
        OpenVPNErrorCode.serverShutdown -> R.string.errors_tunnel_shutdown
        OpenVPNErrorCode.tlsFailure -> R.string.errors_tunnel_tls
        else -> null
    }

private fun String.appending(optional: String?, separator: String): String {
    return listOfNotNull(this, optional)
        .filter { it.isNotBlank() }
        .joinToString(separator = separator)
}

@Composable
fun Throwable.partoutDescription(): String? {
    if (this !is PartoutException) return null
    return when (code) {
        PartoutErrorCode.openVPN, PartoutErrorCode.wireGuard -> protocolDescription()
        PartoutErrorCode.parsing -> parsingDescription()
        PartoutErrorCode.unknownImportedModule -> stringResource(R.string.errors_app_parsing)
        else -> null
    } ?: stringResource(R.string.errors_app_partout, code.value)
}

@Composable
fun PartoutException.parsingDescription(): String {
    val info = parseErrorInfo ?: return stringResource(R.string.errors_app_parsing)
    val argument = info.arguments.firstOrNull() ?: "?"
    val specificString = when (info.recognizedType) {
        ModuleType.OpenVPN -> {
            when (OpenVPNErrorCode.decode(info.subCode)) {
                OpenVPNErrorCode.unsupportedCompression -> stringResource(
                    R.string.errors_openvpn_unsupported_compression
                )
                // The importer presents a passphrase prompt for these errors.
                OpenVPNErrorCode.passphraseRequired,
                OpenVPNErrorCode.unableToDecrypt -> stringResource(R.string.errors_app_other)
                else -> null
            }
        }
        ModuleType.WireGuard -> {
            when (WireGuardErrorCode.decode(info.subCode)) {
                WireGuardErrorCode.emptyPeers -> stringResource(
                    R.string.errors_wireguard_empty_peers
                )
                WireGuardErrorCode.interfaceHasInvalidAddress -> stringResource(
                    R.string.errors_wireguard_interface_address_invalid,
                    argument
                )
                WireGuardErrorCode.interfaceHasInvalidDNS -> stringResource(
                    R.string.errors_wireguard_interface_dns_invalid,
                    argument
                )
                WireGuardErrorCode.interfaceHasInvalidListenPort -> stringResource(
                    R.string.errors_wireguard_interface_listen_port_invalid,
                    argument
                )
                WireGuardErrorCode.interfaceHasInvalidMTU -> stringResource(
                    R.string.errors_wireguard_interface_mtu_invalid,
                    argument
                )
                WireGuardErrorCode.interfaceHasInvalidPrivateKey -> stringResource(
                    R.string.errors_wireguard_interface_private_key_invalid
                )
                WireGuardErrorCode.interfaceHasNoPrivateKey -> stringResource(
                    R.string.errors_wireguard_interface_private_key_required
                )
                WireGuardErrorCode.interfaceHasUnrecognizedKey -> stringResource(
                    R.string.errors_wireguard_interface_unrecognized_key,
                    argument
                )
                WireGuardErrorCode.multipleEntriesForKey -> stringResource(
                    R.string.errors_wireguard_multiple_entries_for_key,
                    argument
                )
                WireGuardErrorCode.multipleInterfaces -> stringResource(
                    R.string.errors_wireguard_multiple_interfaces
                )
                WireGuardErrorCode.multiplePeersWithSamePublicKey -> stringResource(
                    R.string.errors_wireguard_peer_public_key_duplicated
                )
                WireGuardErrorCode.noInterface -> stringResource(
                    R.string.errors_wireguard_no_interface
                )
                WireGuardErrorCode.peerHasInvalidAllowedIP -> stringResource(
                    R.string.errors_wireguard_peer_allowed_ips_invalid,
                    argument
                )
                WireGuardErrorCode.peerHasInvalidEndpoint -> stringResource(
                    R.string.errors_wireguard_peer_endpoint_invalid,
                    argument
                )
                WireGuardErrorCode.peerHasInvalidPersistentKeepAlive -> stringResource(
                    R.string.errors_wireguard_peer_persistent_keepalive_invalid,
                    argument
                )
                WireGuardErrorCode.peerHasInvalidPreSharedKey -> stringResource(
                    R.string.errors_wireguard_peer_pre_shared_key_invalid
                )
                WireGuardErrorCode.peerHasInvalidPublicKey -> stringResource(
                    R.string.errors_wireguard_peer_public_key_invalid
                )
                WireGuardErrorCode.peerHasNoPublicKey -> stringResource(
                    R.string.errors_wireguard_peer_public_key_required
                )
                WireGuardErrorCode.peerHasUnrecognizedKey -> stringResource(
                    R.string.errors_wireguard_peer_unrecognized_key,
                    argument
                )
                else -> null
            }
        }
        else -> null
    }
    return specificString ?: stringResource(R.string.errors_app_parsing)
}

@Composable
fun PartoutException.protocolDescription(): String {
    val pair = errorPair
    val resource = when (pair.code) {
        PartoutErrorCode.openVPN -> when (val code = OpenVPNErrorCode.decode(pair.subCode)) {
            OpenVPNErrorCode.unsupportedCompression -> R.string.errors_openvpn_unsupported_compression
            else -> code?.localizedStatusResource
        }
        PartoutErrorCode.wireGuard -> when (WireGuardErrorCode.decode(pair.subCode)) {
            WireGuardErrorCode.emptyPeers -> R.string.errors_wireguard_empty_peers
            else -> null
        }
        else -> null
    }
    return stringResource(resource ?: R.string.errors_tunnel_generic)
}
