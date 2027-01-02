[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidateSet('arm64', 'x64')][string]$Architecture,
    [Parameter(Mandatory)][ValidateSet('Debug', 'Release')][string]$Configuration,
    [switch]$Demo,
    [switch]$PrepareOnly
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
if ($env:OS -ne 'Windows_NT') { throw 'Use run-app.sh on Unix.' }
$source = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$preset = "windows-$($Architecture.ToLowerInvariant())"
$build = Join-Path $source "out/build/$preset"
$install = Join-Path $source "out/install/$preset"
$executable = Join-Path $install 'passepartout.exe'

function InvokeCMake {
    param([string[]]$Arguments)
    & cmake @Arguments
    if ($LASTEXITCODE -ne 0) { throw "CMake failed with exit code $LASTEXITCODE." }
}

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$visualStudio = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $visualStudio) { throw 'Visual Studio C++ build tools were not found.' }
Import-Module (Join-Path $visualStudio 'Common7/Tools/Microsoft.VisualStudio.DevShell.dll')
$nativeArchitecture = [Environment]::GetEnvironmentVariable('PROCESSOR_ARCHITECTURE', 'Machine')
$hostArchitecture = if ($nativeArchitecture -eq 'ARM64') { 'arm64' } else { 'x64' }
Enter-VsDevShell -VsInstallPath $visualStudio -SkipAutomaticLocation -DevCmdArguments "-arch=$Architecture -host_arch=$hostArchitecture"

Push-Location $source
try {
    InvokeCMake -Arguments @('--preset', $preset)
    InvokeCMake -Arguments @('--build', $build, '--config', $Configuration)
    if (Get-Process -Name passepartout -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $executable }) {
        throw 'Quit the frontend before installing.'
    }
    InvokeCMake -Arguments @('--install', $build, '--config', $Configuration, '--prefix', $install)
    if (-not $PrepareOnly) {
        $options = @{ FilePath = $executable; WorkingDirectory = $install }
        if ($Demo) { $options.ArgumentList = '--demo' }
        Start-Process @options
    }
} finally {
    Pop-Location
}
