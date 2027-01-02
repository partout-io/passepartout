// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include "StringKey.h"
#include <string>

namespace Passepartout::Strings {
const char *LocalizedUTF8(StringKey key, std::string locale);
}
