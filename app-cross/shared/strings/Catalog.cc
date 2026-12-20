// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "Catalog.h"
#include <algorithm>
#include <map>
#include <string_view>

namespace {
struct Entry {
    const char *locale;
    const char *key;
    const char *value;
};
const Entry entries[] = {
#include "strings.inc"
};
using Catalog = std::map<std::string_view, const char *>;
const std::map<std::string, Catalog> &Catalogs() {
    static const auto catalogs = [] {
        std::map<std::string, Catalog> result;
        for (const auto &entry : entries) {
            result[entry.locale].emplace(entry.key, entry.value);
        }
        return result;
    }();
    return catalogs;
}
}

const char *Passepartout::Strings::LocalizedUTF8(StringKey key, std::string locale) {
    std::replace(locale.begin(), locale.end(), '-', '_');
    // Apple uses a script identifier for Simplified Chinese.
    if (locale == "zh_CN" || locale == "zh_SG" || locale.rfind("zh_Hans_", 0) == 0) locale = "zh_Hans";
    const auto &catalogs = Catalogs();
    for (const auto &candidate : {locale, locale.substr(0, locale.find('_')), std::string("en")}) {
        const auto catalog = catalogs.find(candidate);
        if (catalog == catalogs.end()) continue;
        const auto entry = catalog->second.find(StringKeyName(key));
        if (entry != catalog->second.end()) return entry->second;
    }
    return StringKeyName(key);
}
