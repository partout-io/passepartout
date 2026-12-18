param(
    [string] $Direction,
    [string] $Protocol,
    [string] $Bitrate
)

$ErrorActionPreference = "Stop"

if ($Direction -notin @("up", "down") -or $Protocol -notin @("udp", "tcp") -or !$Bitrate) {
    Write-Error "Usage: $($MyInvocation.MyCommand.Name) up|down udp|tcp <bitrate>"
    exit 1
}

# The protocol selects the VPN server, not the iperf3 transport.
$serverAddress = switch ($Protocol) {
    "udp" { "10.12.0.1" }       # OpenVPN
    # "udp" { "192.168.50.1" }  # WireGuard
    # "udp" { "10.42.0.1" }     # No VPN (Wi-Fi)
    # "udp" { "192.168.100.1" } # No VPN (Ethernet)
    "tcp" { "10.13.0.1" }
}

$iperfArguments = @("-c", $serverAddress, "-t", "30", "-u", "-i", "1")
if ($Direction -eq "down") {
    $iperfArguments += "-R"
}
$iperfArguments += "-b"
$iperfArguments += $Bitrate

& iperf3 @iperfArguments
exit $LASTEXITCODE
