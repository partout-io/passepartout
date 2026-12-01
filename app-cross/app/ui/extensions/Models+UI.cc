// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "Models+UI.h"
#include "../../business/extensions/Models+Business.h"
#include "../../strings/Strings.h"
#include "../../strings/Unlocalized.h"
#include <wx/string.h>
#include <algorithm>
#include <iomanip>
#include <sstream>

namespace {
std::optional<Passepartout::StringKey> OpenVPNConnectionKey(const std::optional<Partout::Models::OpenVPNErrorCode> &code) {
    if (!code) return {};
    using Code = Partout::Models::OpenVPNErrorCode;
    using Key = Passepartout::StringKey;
    switch (code->value) {
        case Code::compressionMismatch: return Key::ErrorsTunnelCompression;
        case Code::noRouting: return Key::ErrorsTunnelRouting;
        case Code::recoverableAuthentication: return Key::EntitiesTunnelStatusActivating;
        case Code::serverShutdown: return Key::ErrorsTunnelShutdown;
        case Code::tlsFailure: return Key::ErrorsTunnelTls;
        default: return {};
    }
}
}

namespace Passepartout {
std::filesystem::path Paths::FromString(const wxString &value) {
    return FromUtf8(value.ToStdString(wxConvUTF8));
}
}

namespace Passepartout {
wxString Modules::Title(const Partout::Models::TaggedModule &module) {
    using namespace Partout::Models;
    using namespace Strings::Unlocalized;
    if (std::holds_alternative<TaggedModuleDns>(module)) return DNS;
    if (std::holds_alternative<TaggedModuleIp>(module)) return IP;
    if (std::holds_alternative<TaggedModuleHTTPProxy>(module)) return HTTPProxy;
    if (std::holds_alternative<TaggedModuleOpenVpn>(module)) return OpenVPN;
    if (std::holds_alternative<TaggedModuleWireGuard>(module)) return WireGuard;
    return Localized(StringKey::GlobalNounsOnDemand);
}
}

namespace Passepartout {
std::string DataUnits::Format(int64_t bytes, DataUnits::NumberFormatter formatter) {
    // Same units and thresholds as the other frontends; native presentation
    // supplies its locale-aware formatter without coupling this helper to wx.
    if (!formatter) formatter = [](double value, int precision) {
        std::ostringstream text;
        text << std::fixed << std::setprecision(precision) << value;
        return text.str();
    };
    constexpr int64_t kilobyte = 1024;
    constexpr int64_t megabyte = kilobyte * 1024;
    constexpr int64_t gigabyte = megabyte * 1024;
    bytes = std::max<int64_t>(0, bytes);
    if (bytes < kilobyte) return formatter(static_cast<double>(bytes), 0) + "B";
    if (bytes < megabyte / 10) return formatter(static_cast<double>(bytes / kilobyte), 0) + "kB";
    const auto unit = bytes >= gigabyte / 10 ? gigabyte : megabyte;
    return formatter(static_cast<double>(bytes) / unit, 2) + (unit == gigabyte ? "GB" : "MB");
}
}

namespace Passepartout {
std::string Profiles::TransferText(const Models::ProfileTransfer &transfer, DataUnits::NumberFormatter formatter) {
    return "\xe2\x86\x93" + DataUnits::Format(transfer.received, formatter) +
           " \xe2\x86\x91" + DataUnits::Format(transfer.sent, formatter);
}
}

namespace Passepartout::Tunnels {
ToggleState StateForProfile(const TunnelObservable::State &state, const std::string &id) {
    ToggleState result;
    for (const auto &tunnel : state.tunnels) {
        if (tunnel.id == id) {
            result.is_on = tunnel.isEnabled;
            result.status = tunnel.status.value;
        }
    }
    result.can_interact = !state.busy && !state.pending_profile && state.available &&
        state.errors.unobservable_profiles.find(id) == state.errors.unobservable_profiles.end() &&
        result.status != Status::disconnecting;
    return result;
}

std::optional<InteractiveLogin> SetEnabled(TunnelObservable &tunnel, Profile profile, bool enabled) {
    const auto state = StateForProfile(tunnel.Snapshot(), profile.id);
    if (!state.can_interact || state.is_on == enabled) return {};
    if (enabled) return tunnel.Connect(std::move(profile));
    tunnel.Disconnect(profile.id);
    return {};
}
}

namespace Passepartout::Errors {
wxString ConnectionDescription(const std::string &code) {
    if (code == "App.ineligibleProfile") return Localized(StringKey::ErrorsAppIneligible);
    if (code == "App.providersRemoved") return Localized(StringKey::ErrorsAppProvidersRemoved);
    const auto pair = Partout::PartoutError::ParseCode(code);
    if (!pair) return Localized(StringKey::ErrorsTunnelGeneric);
    using Code = Partout::Models::PartoutErrorCode;
    switch (pair->code.value) {
        case Code::openVPN:
            return Localized(OpenVPNConnectionKey(Partout::PartoutError::FromPair(*pair).OpenVPNCode())
                .value_or(StringKey::ErrorsTunnelGeneric)
            );
        case Code::authentication: return Localized(StringKey::ErrorsTunnelAuth);
        case Code::crypto: return Localized(StringKey::ErrorsTunnelEncryption);
        case Code::dnsFailure: return Localized(StringKey::ErrorsTunnelDns);
        case Code::timeout: return Localized(StringKey::GlobalNounsTimeout);
        default: return Localized(StringKey::ErrorsTunnelGeneric);
    }
}

wxString Description(const AppError &error) {
    if (!error.failures.empty()) {
        wxString result;
        for (const auto &failure : error.failures) {
            if (!result.empty()) result += "\n";
            result += Description(failure);
        }
        return result;
    }
    const auto module = error.module_type ? wxString::FromUTF8(error.module_type->ToString())
        : Localized(StringKey::GlobalNounsUnknown);
    using AppCode = Models::AppErrorCode;
    switch (error.code.value) {
        case AppCode::binaryFile: return Localized(StringKey::ErrorsAppImportBinary);
        case AppCode::emptyProducts: return Localized(StringKey::ErrorsAppEmptyProducts);
        case AppCode::emptyProfileName: return Localized(StringKey::ErrorsAppEmptyProfileName);
        case AppCode::importError: return Localized(StringKey::ErrorsAppParsing);
        case AppCode::incompatibleModules: return Localized(StringKey::ErrorsAppIncompatibleModules);
        case AppCode::incompleteModule: {
            auto message = Localized(StringKey::ErrorsAppIncompleteModule);
            message.Replace("%@", module);
            return message;
        }
        case AppCode::malformedModule: {
            auto message = Localized(StringKey::ErrorsAppMalformedModule);
            message.Replace("%@", module, false);
            message.Replace("%@", Localized(StringKey::ErrorsAppOther), false);
            return message;
        }
        case AppCode::moduleRequiresConnection: {
            auto message = Localized(StringKey::ErrorsAppModuleRequiresConnection);
            message.Replace("%@", module, false);
            message.Replace("%@", wxString(Strings::Unlocalized::OpenVPN) + ", " + Strings::Unlocalized::WireGuard, false);
            return message;
        }
        case AppCode::corruptProviderModule: {
            auto message = Localized(StringKey::ErrorsAppCorruptProviderModule);
            message.Replace("%@", Localized(StringKey::ErrorsAppOther));
            return message;
        }
        case AppCode::invalidField: return Localized(StringKey::ErrorsModulesGeneric);
        case AppCode::noActiveModules: return Localized(StringKey::ErrorsAppNoActiveModules);
        case AppCode::permissionDenied: return Localized(StringKey::ErrorsAppPermissionDenied);
        case AppCode::providersRemoved: return Localized(StringKey::ErrorsAppProvidersRemoved);
        case AppCode::timeout: return Localized(StringKey::ErrorsAppTimeout);
        case AppCode::webReceiver: return Localized(StringKey::ErrorsAppWebReceiver);
        case AppCode::partout: break;
        default: return Localized(StringKey::ErrorsAppOther);
    }
    if (!error.partout) return Localized(StringKey::ErrorsAppOther);
    const auto &native = *error.partout;
    using Code = Partout::Models::PartoutErrorCode;
    switch (native.Code().value) {
        case Code::parsing: {
            const auto info = native.ParseInfo();
            if (!info) return Localized(StringKey::ErrorsAppParsing);
            if (const auto specific = native.OpenVPNCode()) {
                using VPN = Partout::Models::OpenVPNErrorCode;
                if (specific->value == VPN::unsupportedCompression)
                    return Localized(StringKey::ErrorsOpenvpnUnsupportedCompression);
                if (native.RequiresPassphrase()) return Localized(StringKey::ErrorsAppOther);
            }
            if (const auto specific = native.WireGuardCode()) {
                using WG = Partout::Models::WireGuardErrorCode;
                StringKey key = StringKey::ErrorsAppParsing;
                switch (specific->value) {
                    case WG::emptyPeers:
                        key = StringKey::ErrorsWireguardEmptyPeers;
                        break;
                    case WG::interfaceHasInvalidAddress:
                        key = StringKey::ErrorsWireguardInterfaceAddressInvalid;
                        break;
                    case WG::interfaceHasInvalidDNS:
                        key = StringKey::ErrorsWireguardInterfaceDnsInvalid;
                        break;
                    case WG::interfaceHasInvalidListenPort:
                        key = StringKey::ErrorsWireguardInterfaceListenPortInvalid;
                        break;
                    case WG::interfaceHasInvalidMTU:
                        key = StringKey::ErrorsWireguardInterfaceMtuInvalid;
                        break;
                    case WG::interfaceHasInvalidPrivateKey:
                        key = StringKey::ErrorsWireguardInterfacePrivateKeyInvalid;
                        break;
                    case WG::interfaceHasNoPrivateKey:
                        key = StringKey::ErrorsWireguardInterfacePrivateKeyRequired;
                        break;
                    case WG::interfaceHasUnrecognizedKey:
                        key = StringKey::ErrorsWireguardInterfaceUnrecognizedKey;
                        break;
                    case WG::multipleEntriesForKey:
                        key = StringKey::ErrorsWireguardMultipleEntriesForKey;
                        break;
                    case WG::multipleInterfaces:
                        key = StringKey::ErrorsWireguardMultipleInterfaces;
                        break;
                    case WG::multiplePeersWithSamePublicKey:
                        key = StringKey::ErrorsWireguardPeerPublicKeyDuplicated;
                        break;
                    case WG::noInterface:
                        key = StringKey::ErrorsWireguardNoInterface;
                        break;
                    case WG::peerHasInvalidAllowedIP:
                        key = StringKey::ErrorsWireguardPeerAllowedIpsInvalid;
                        break;
                    case WG::peerHasInvalidEndpoint:
                        key = StringKey::ErrorsWireguardPeerEndpointInvalid;
                        break;
                    case WG::peerHasInvalidPersistentKeepAlive:
                        key = StringKey::ErrorsWireguardPeerPersistentKeepaliveInvalid;
                        break;
                    case WG::peerHasInvalidPreSharedKey:
                        key = StringKey::ErrorsWireguardPeerPreSharedKeyInvalid;
                        break;
                    case WG::peerHasInvalidPublicKey:
                        key = StringKey::ErrorsWireguardPeerPublicKeyInvalid;
                        break;
                    case WG::peerHasNoPublicKey:
                        key = StringKey::ErrorsWireguardPeerPublicKeyRequired;
                        break;
                    case WG::peerHasUnrecognizedKey:
                        key = StringKey::ErrorsWireguardPeerUnrecognizedKey;
                        break;
                    default: break;
                }
                auto message = Localized(key);
                // Only the catalog's explicit argument is presented; never the raw line or payload.
                message.Replace("%@", info->arguments.empty() ? wxString("?") : wxString::FromUTF8(info->arguments.front()));
                return message;
            }
            return Localized(StringKey::ErrorsAppParsing);
        }
        case Code::openVPN: {
            const auto specific = native.OpenVPNCode();
            if (specific && specific->value == Partout::Models::OpenVPNErrorCode::unsupportedCompression)
                return Localized(StringKey::ErrorsOpenvpnUnsupportedCompression);
            return Localized(OpenVPNConnectionKey(specific).value_or(StringKey::ErrorsTunnelGeneric));
        }
        case Code::wireGuard: {
            const auto specific = native.WireGuardCode();
            return Localized(specific && specific->value == Partout::Models::WireGuardErrorCode::emptyPeers
                ? StringKey::ErrorsWireguardEmptyPeers : StringKey::ErrorsTunnelGeneric);
        }
        default: break;
    }
    auto message = Localized(StringKey::ErrorsAppPartout);
    message.Replace("%@", wxString::FromUTF8(native.Code().ToString()));
    return message;
}
}
