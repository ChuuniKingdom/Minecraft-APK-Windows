# ARGENT (2026-12-04) - fake Bedrock LAN discovery server.
#
# The guest's LAN/multiplayer discovery path sends RakNet unconnected pings
# (packet id 0x09) as UDP broadcasts on ports 19132/19133; servers answer
# with an unconnected pong (0x1c) carrying an "MCPE;..." payload, and the
# guest lists the answer under the Friends tab.
#
# This script plays the server side so the port's discovery path can be
# measured end to end without a second device:
#   - every inbound datagram is logged (endpoint, length, hex dump) so we can
#     see whether the guest broadcasts at all,
#   - anything starting with 0x09 gets a 0x1c pong (echoed time, a GUID, the
#     RakNet magic, and an MCPE payload) back to the sender's endpoint.
#
# Usage:  powershell -File emulator-dev/tools/lan-beacon-server.ps1
#         [-Seconds 90] [-Log <path>]
# The log is one line per datagram plus a summary line at the end.

param(
    [int]$Seconds = 90,
    [string]$Log = ""
)
$ErrorActionPreference = 'Continue'

if (-not $Log) {
    $Log = Join-Path $PSScriptRoot "..\lan-beacon-server.log"
}
if (Test-Path $Log) { Remove-Item $Log -Force -Confirm:$false }

function Write-Log([string]$line) {
    Add-Content -LiteralPath $Log -Value $line -Encoding UTF8
}

# RakNet magic, shared by ping and pong.
$magic = [byte[]](0x00,0xff,0xff,0x00,0xfe,0xfe,0xfe,0xfe,
                  0xfd,0xfd,0xfd,0xfd,0x12,0x34,0x56,0x78)
$serverGuid = [BitConverter]::ToUInt64(([byte[]](0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08)), 0)

# The payload the Bedrock client parses: "MCPE;<motd>;<protocol>;<version>;
# <players>;<max>;<serverId>;<subMotd>;<gamemode>".
$mcpe = "MCPE;Argent LAN test;712;1.26.62;0;4;1700000000000000000;RakNet;Survival"

Write-Log ("lan-beacon-server start " + (Get-Date -Format o))

$clients = @()
foreach ($port in 19132, 19133) {
    $udp = New-Object System.Net.Sockets.UdpClient
    $udp.ExclusiveAddressUse = $false
    $udp.Client.SetSocketOption([System.Net.Sockets.SocketOptionLevel]::Socket,
                                [System.Net.Sockets.SocketOptionName]::ReuseAddress, $true)
    try {
        $udp.Client.Bind((New-Object System.Net.IPEndPoint ([System.Net.IPAddress]::Any), $port))
        $clients += ,@($port, $udp)
        Write-Log ("listening on udp/" + $port)
    } catch {
        Write-Log ("BIND FAILED udp/" + $port + ": " + $_.Exception.Message)
    }
}

$deadline = [DateTime]::UtcNow.AddSeconds($Seconds)
$pings = 0
$pongs = 0
$others = 0

while ([DateTime]::UtcNow -lt $deadline -and $clients.Count -gt 0) {
    foreach ($entry in $clients) {
        $port = $entry[0]; $udp = $entry[1]
        if (-not $udp.Available) { continue }
        $remote = $null
        try {
            $data = $udp.Receive([ref]$remote)
        } catch {
            continue
        }
        $hex = ($data | Select-Object -First 40 | ForEach-Object { $_.ToString("x2") }) -join ""
        Write-Log ("in udp/" + $port + " from " + $remote.ToString() + " len=" + $data.Length + " hex=" + $hex)
        if ($data.Length -ge 33 -and $data[0] -eq 0x09) {
            # Echo the ping's time, add our GUID, the magic and the payload.
            $out = New-Object System.Collections.Generic.List[byte]
            $out.Add(0x1c)
            for ($i = 1; $i -le 8; $i++) { $out.Add($data[$i]) }        # echo time
            $g = [BitConverter]::GetBytes([UInt64]$serverGuid)
            [array]::Reverse($g)                                        # big endian
            foreach ($b in $g) { $out.Add($b) }
            foreach ($b in $magic) { $out.Add($b) }
            $s = [System.Text.Encoding]::ASCII.GetBytes($mcpe)
            $l = [BitConverter]::GetBytes([UInt16]$s.Length)
            [array]::Reverse($l)                                        # big endian
            $out.Add($l[0]); $out.Add($l[1])
            foreach ($b in $s) { $out.Add($b) }
            $bytes = $out.ToArray()
            try {
                $udp.Send($bytes, $bytes.Length, $remote) | Out-Null
                $pongs++
                Write-Log ("out 0x1c pong -> " + $remote.ToString() + " len=" + $bytes.Length)
            } catch {
                Write-Log ("SEND FAILED -> " + $remote.ToString() + ": " + $_.Exception.Message)
            }
            $pings++
        } else {
            $others++
        }
    }
    Start-Sleep -Milliseconds 50
}

Write-Log ("summary pings=" + $pings + " pongs=" + $pongs + " other=" + $others)
Write-Log "lan-beacon-server stop"
foreach ($entry in $clients) { $entry[1].Close() }
exit 0
