# SPDX-FileCopyrightText: 2027 Davide De Rosa
# SPDX-License-Identifier: GPL-3.0

param([Parameter(Mandatory)][string]$Executable)

$ErrorActionPreference = 'Stop'
# Inspect the built image without displaying a dialog or registering the package.
$image = [IO.File]::ReadAllBytes($Executable)
$optionalHeader = [BitConverter]::ToInt32($image, 0x3c) + 24
$subsystem = [BitConverter]::ToUInt16($image, $optionalHeader + 68)
$characteristics = [BitConverter]::ToUInt16($image, $optionalHeader + 70)
if ($subsystem -ne 2) { throw 'Expected a Windows GUI executable.' }
if (-not ($characteristics -band 0x1000)) { throw 'Missing AppContainer flag.' }
if (-not [Text.Encoding]::UTF8.GetString($image).Contains('PerMonitorV2')) {
    throw 'Missing PerMonitorV2 DPI awareness.'
}
