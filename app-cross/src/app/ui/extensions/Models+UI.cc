// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "Models+UI.h"
#include "../../../shared/business/extensions/Models+Business.h"
#include "../../observables/ProfileObservable.h"
#include "../../../shared/strings/ErrorKeys.h"
#include "../../strings/Strings.h"
#include "../../strings/Unlocalized.h"
#include <wx/string.h>
#include <wx/numformatter.h>
#include <algorithm>
#include <iomanip>
#include <sstream>

namespace Passepartout {
std::filesystem::path Paths::FromString(const wxString &value) {
    return FromUtf8(value.ToStdString(wxConvUTF8));
}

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

std::string DataUnits::Format(int64_t bytes, DataUnits::NumberFormatter formatter) {
    // Same units and thresholds as the other frontends; native presentation
    // supplies its locale-aware formatter without coupling this helper to wx.
    if (!formatter) {
        formatter = [](double value, int precision) {
            std::ostringstream text;
            text << std::fixed << std::setprecision(precision) << value;
            return text.str();
        };
    }
    constexpr int64_t kilobyte = 1024;
    constexpr int64_t megabyte = kilobyte * 1024;
    constexpr int64_t gigabyte = megabyte * 1024;
    bytes = std::max<int64_t>(0, bytes);
    if (bytes < kilobyte) return formatter(static_cast<double>(bytes), 0) + "B";
    if (bytes < megabyte / 10) return formatter(static_cast<double>(bytes / kilobyte), 0) + "kB";
    const auto unit = bytes >= gigabyte / 10 ? gigabyte : megabyte;
    return formatter(static_cast<double>(bytes) / unit, 2) + (unit == gigabyte ? "GB" : "MB");
}

std::string Profiles::TransferText(
    const Models::ProfileTransfer &transfer, DataUnits::NumberFormatter formatter
) {
    return "\xe2\x86\x93" + DataUnits::Format(transfer.received, formatter) +
           " \xe2\x86\x91" + DataUnits::Format(transfer.sent, formatter);
}
}

namespace Passepartout::Tunnels {
wxString TransferText(const TunnelObservable::State &state, const std::string &id) {
    if (!state.available || state.errors.unobservable_profiles.count(id)) return {};
    for (const auto &tunnel : state.tunnels) {
        if (tunnel.id != id) continue;
        if (tunnel.lastErrorCode) return Errors::LocalizedConnectionDescription(*tunnel.lastErrorCode);
        if (tunnel.status.value != Status::connected || !tunnel.transfer) return {};
        const auto &transfer = *tunnel.transfer;
        if (transfer.received < 0 || transfer.sent < 0) return {};
        return wxString::FromUTF8(Profiles::TransferText(transfer, [](double value, int precision) {
            return wxNumberFormatter::ToString(value, precision, wxNumberFormatter::Style_WithThousandsSep).ToStdString(wxConvUTF8);
        }));
    }
    return {};
}

ToggleState StateForProfile(const TunnelObservable::State &state, const std::string &id) {
    ToggleState result;
    for (const auto &tunnel : state.tunnels) {
        if (tunnel.id == id) {
            result.is_on = tunnel.isEnabled;
            result.status = tunnel.status.value;
            break;
        }
    }
    if (state.pending) {
        result.is_on = state.pending->id == id && state.pending->enabled;
        result.can_interact = false;
    } else {
        result.can_interact = result.is_on ? result.status != Status::disconnecting :
            state.available && !state.HasActivity() && state.errors.unobservable_profiles.empty();
    }
    return result;
}

std::optional<InteractiveLogin> SetEnabled(
    TunnelObservable &tunnel, Profile profile, bool enabled
) {
    const auto state = StateForProfile(tunnel.Snapshot(), profile.id);
    if (!state.can_interact || state.is_on == enabled) return {};
    if (enabled) return tunnel.Connect(std::move(profile));
    tunnel.Disconnect(profile.id);
    return {};
}
}

namespace Passepartout::Errors {
static wxString ParsingDescription(const Partout::PartoutError &error) {
    const auto info = error.ParseInfo();
    if (!info) return Localized(StringKey::ErrorsAppParsing);
    if (const auto code = error.OpenVPNCode()) {
        using Code = Partout::Models::OpenVPNErrorCode;
        switch (code->value) {
            case Code::unsupportedCompression:
                return Localized(StringKey::ErrorsOpenvpnUnsupportedCompression);
            case Code::passphraseRequired:
            case Code::unableToDecrypt:
                // The importer presents a passphrase prompt for these errors.
                return Localized(StringKey::ErrorsAppOther);
            default:
                return Localized(StringKey::ErrorsAppParsing);
        }
    }
    if (const auto code = error.WireGuardCode()) {
        auto message = Localized(Strings::WireGuardParsingKey(*code));
        const auto argument = info->arguments.empty()
            ? wxString("?") : wxString::FromUTF8(info->arguments.front());
        // Substitute only the catalog's explicit argument, never the source line or payload.
        message.Replace("%@", argument);
        return message;
    }
    return Localized(StringKey::ErrorsAppParsing);
}

static wxString ProtocolDescription(const Partout::PartoutError &error) {
    std::optional<StringKey> key;
    using Code = Partout::Models::PartoutErrorCode;
    switch (error.Code().value) {
        case Code::openVPN: {
            const auto code = error.OpenVPNCode();
            if (!code) break;
            if (code->value == Partout::Models::OpenVPNErrorCode::unsupportedCompression)
                key = StringKey::ErrorsOpenvpnUnsupportedCompression;
            else
                key = Strings::OpenVPNConnectionStatusKey(*code);
            break;
        }
        case Code::wireGuard: {
            const auto code = error.WireGuardCode();
            if (code && code->value == Partout::Models::WireGuardErrorCode::emptyPeers)
                key = StringKey::ErrorsWireguardEmptyPeers;
            break;
        }
        default:
            break;
    }
    return Localized(key.value_or(StringKey::ErrorsTunnelGeneric));
}

static wxString PartoutDescription(const Partout::PartoutError &error) {
    using Code = Partout::Models::PartoutErrorCode;
    switch (error.Code().value) {
        case Code::openVPN:
        case Code::wireGuard:
            return ProtocolDescription(error);
        case Code::parsing:
            return ParsingDescription(error);
        case Code::unknownImportedModule:
            return Localized(StringKey::ErrorsAppParsing);
        case Code::ioFailure:
            if (error.reason &&
                AppError::FromException(error.reason).Code().value == Models::AppErrorCode::permissionDenied)
                return Localized(StringKey::ErrorsAppPermissionDenied);
            break;
        case Code::timeout:
            return Localized(StringKey::ErrorsAppTimeout);
        case Code::noActiveModules:
            return Localized(StringKey::ErrorsAppNoActiveModules);
        case Code::invalidField:
            return Localized(StringKey::ErrorsAppInvalidFields);
        case Code::unhandled:
            return Localized(StringKey::ErrorsAppOther);
        default:
            break;
    }
    // Match Swift's code-only fallback; native messages and payloads stay private.
    auto message = Localized(StringKey::ErrorsAppPartout);
    message.Replace("%@", wxString::FromUTF8(error.Code().ToString()));
    return message;
}

static std::optional<wxString> ImportDescription(std::exception_ptr cause) {
    if (!cause) return {};
    try {
        std::rethrow_exception(cause);
    } catch (const ProfileImportException &batch) {
        if (batch.Failures().empty()) return {};
        wxString message;
        for (const auto &failure : batch.Failures()) {
            if (!message.empty()) message += "\n";
            message += LocalizedMessage(failure);
        }
        return message;
    } catch (...) {
        return {};
    }
}

wxString LocalizedConnectionDescription(const std::string &code) {
    std::optional<StringKey> key;
    if (const auto app_code = AppError::ParseCode(code)) {
        key = Strings::ConnectionStatusKey(*app_code);
    }
    if (!key) {
        if (const auto pair = Partout::PartoutError::ParseCode(code)) {
            key = Strings::ConnectionStatusKey(*pair);
        }
    }
    return Localized(key.value_or(StringKey::ErrorsTunnelGeneric));
}

wxString LocalizedMessage(const AppError &error) {
    if (const auto &code = error.ConnectionErrorCode()) {
        return Localized(StringKey::ErrorsAppTunnel) + " " + LocalizedConnectionDescription(*code) + ".";
    }
    if (const auto message = ImportDescription(error.Cause())) return *message;
    const auto module = Localized(StringKey::GlobalNounsUnknown);
    using AppCode = Models::AppErrorCode;
    switch (error.Code().value) {
        case AppCode::couldNotLaunch:
        case AppCode::unexpectedResponse:
        case AppCode::urlRequestFailed:
        case AppCode::urlRequestUnavailable:
        case AppCode::rateLimit: {
            auto message = Localized(StringKey::ErrorsAppPartout);
            message.Replace("%@", wxString::FromUTF8(error.DiagnosticCode()));
            return message;
        }
        case AppCode::ioFailure: return Localized(StringKey::ErrorsAppIoFailure);
        case AppCode::notFound: return Localized(StringKey::ErrorsAppNotFound);
        case AppCode::encoding: return Localized(StringKey::ErrorsAppEncoding);
        case AppCode::binaryFile: return Localized(StringKey::ErrorsAppImportBinary);
        case AppCode::emptyProducts: return Localized(StringKey::ErrorsAppEmptyProducts);
        case AppCode::emptyProfileName: return Localized(StringKey::ErrorsAppEmptyProfileName);
        case AppCode::existingProfileName: return Localized(StringKey::ErrorsAppDuplicateProfileName);
        case AppCode::importError: return Localized(StringKey::ErrorsAppImportGeneric);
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
            const auto protocols = wxString(Strings::Unlocalized::OpenVPN) + ", " + Strings::Unlocalized::WireGuard;
            message.Replace("%@", protocols, false);
            return message;
        }
        case AppCode::corruptProviderModule: {
            auto message = Localized(StringKey::ErrorsAppCorruptProviderModule);
            message.Replace("%@", Localized(StringKey::ErrorsAppOther));
            return message;
        }
        case AppCode::invalidField: return Localized(StringKey::ErrorsAppInvalidFields);
        case AppCode::noActiveModules: return Localized(StringKey::ErrorsAppNoActiveModules);
        case AppCode::permissionDenied: return Localized(StringKey::ErrorsAppPermissionDenied);
        case AppCode::providersRemoved: return Localized(StringKey::ErrorsAppProvidersRemoved);
        case AppCode::timeout: return Localized(StringKey::ErrorsAppTimeout);
        case AppCode::webReceiver: return Localized(StringKey::ErrorsAppWebReceiver);
        case AppCode::partout:
            if (const auto partout = error.PartoutError()) return PartoutDescription(*partout);
            return Localized(StringKey::ErrorsAppOther);
        default: return Localized(StringKey::ErrorsAppOther);
    }
}
}
