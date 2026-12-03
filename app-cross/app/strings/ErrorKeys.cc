// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "ErrorKeys.h"
#include <partout/PartoutError.h>

namespace Passepartout::Strings {
std::optional<StringKey> ConnectionStatusKey(const Models::AppErrorCode &code) {
    using Code = Models::AppErrorCode;
    switch (code.value) {
        case Code::ineligibleProfile: return StringKey::ErrorsAppIneligible;
        case Code::providersRemoved: return StringKey::ErrorsAppProvidersRemoved;
        default: return {};
    }
}

std::optional<StringKey> ConnectionStatusKey(const Partout::Models::PartoutErrorPair &pair) {
    using Code = Partout::Models::PartoutErrorCode;
    switch (pair.code.value) {
        case Code::openVPN: {
            const auto code = Partout::PartoutError::FromPair(pair).OpenVPNCode();
            if (!code) return {};
            return OpenVPNConnectionStatusKey(*code);
        }
        case Code::authentication: return StringKey::ErrorsTunnelAuth;
        case Code::crypto: return StringKey::ErrorsTunnelEncryption;
        case Code::dnsFailure: return StringKey::ErrorsTunnelDns;
        case Code::timeout: return StringKey::GlobalNounsTimeout;
        default: return {};
    }
}

std::optional<StringKey> OpenVPNConnectionStatusKey(const Partout::Models::OpenVPNErrorCode &code) {
    using Code = Partout::Models::OpenVPNErrorCode;
    using Key = StringKey;
    switch (code.value) {
        case Code::compressionMismatch: return Key::ErrorsTunnelCompression;
        case Code::noRouting: return Key::ErrorsTunnelRouting;
        case Code::recoverableAuthentication: return Key::EntitiesTunnelStatusActivating;
        case Code::serverShutdown: return Key::ErrorsTunnelShutdown;
        case Code::tlsFailure: return Key::ErrorsTunnelTls;
        default: return {};
    }
}

StringKey WireGuardParsingKey(const Partout::Models::WireGuardErrorCode &code) {
    using Code = Partout::Models::WireGuardErrorCode;
    using Key = StringKey;
    switch (code.value) {
        case Code::emptyPeers: return Key::ErrorsWireguardEmptyPeers;
        case Code::interfaceHasInvalidAddress: return Key::ErrorsWireguardInterfaceAddressInvalid;
        case Code::interfaceHasInvalidDNS: return Key::ErrorsWireguardInterfaceDnsInvalid;
        case Code::interfaceHasInvalidListenPort: return Key::ErrorsWireguardInterfaceListenPortInvalid;
        case Code::interfaceHasInvalidMTU: return Key::ErrorsWireguardInterfaceMtuInvalid;
        case Code::interfaceHasInvalidPrivateKey: return Key::ErrorsWireguardInterfacePrivateKeyInvalid;
        case Code::interfaceHasNoPrivateKey: return Key::ErrorsWireguardInterfacePrivateKeyRequired;
        case Code::interfaceHasUnrecognizedKey: return Key::ErrorsWireguardInterfaceUnrecognizedKey;
        case Code::multipleEntriesForKey: return Key::ErrorsWireguardMultipleEntriesForKey;
        case Code::multipleInterfaces: return Key::ErrorsWireguardMultipleInterfaces;
        case Code::multiplePeersWithSamePublicKey: return Key::ErrorsWireguardPeerPublicKeyDuplicated;
        case Code::noInterface: return Key::ErrorsWireguardNoInterface;
        case Code::peerHasInvalidAllowedIP: return Key::ErrorsWireguardPeerAllowedIpsInvalid;
        case Code::peerHasInvalidEndpoint: return Key::ErrorsWireguardPeerEndpointInvalid;
        case Code::peerHasInvalidPersistentKeepAlive: return Key::ErrorsWireguardPeerPersistentKeepaliveInvalid;
        case Code::peerHasInvalidPreSharedKey: return Key::ErrorsWireguardPeerPreSharedKeyInvalid;
        case Code::peerHasInvalidPublicKey: return Key::ErrorsWireguardPeerPublicKeyInvalid;
        case Code::peerHasNoPublicKey: return Key::ErrorsWireguardPeerPublicKeyRequired;
        case Code::peerHasUnrecognizedKey: return Key::ErrorsWireguardPeerUnrecognizedKey;
        default: return Key::ErrorsAppParsing;
    }
}
}
