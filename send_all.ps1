# Send one terminal command to every connected board and show each reply.
#
#   .\send_all.ps1 set netmode managed           # all boards found
#   .\send_all.ps1 -Ports COM3,COM5 status       # only these ports
#   send_all.bat set time bench                  # same, from cmd or a shortcut
#
# Boards are found by their USB-serial chip: CP210x (Heltec, most LilyGO) or
# WCH CH9102/CH340 (some T-Beams). Close PuTTY and other serial monitors first:
# a port that is open elsewhere can't be used and shows "busy".

[CmdletBinding(PositionalBinding = $false)]
param(
    [Parameter()][string[]]$Ports = @(),
    [Parameter()][int]$WaitMs = 1500,
    [Parameter(ValueFromRemainingArguments = $true)][string[]]$Command
)

# Via send_all.bat (powershell -File) "-Ports COM3,COM5" arrives as one string: split it.
$Ports = @($Ports | ForEach-Object { $_ -split "," } | Where-Object { $_ })
$line = ($Command -join " ").Trim()
if (-not $line) {
    Write-Host "Usage: send_all.bat <command>     e.g.  send_all.bat set netmode managed" -ForegroundColor Yellow
    exit 1
}

if ($Ports.Count -eq 0) {
    $Ports = @(Get-CimInstance Win32_PnPEntity |
        Where-Object { $_.PNPDeviceID -match "VID_10C4&PID_EA60|VID_1A86&PID_55D4|VID_1A86&PID_7523" -and $_.Name -match "\((COM\d+)\)" } |
        ForEach-Object { if ($_.Name -match "\((COM\d+)\)") { $Matches[1] } } | Sort-Object -Unique)
    if ($Ports.Count -eq 0) {
        Write-Host "No CP210x/CH9102 boards found. Serial ports present:" -ForegroundColor Yellow
        [System.IO.Ports.SerialPort]::GetPortNames() | ForEach-Object { Write-Host "  $_" }
        Write-Host "Run again with -Ports COMx,COMy to pick them yourself."
        exit 1
    }
}
Write-Host ("Sending '$line' to: " + ($Ports -join ", ")) -ForegroundColor Cyan

function Read-For($sp, [int]$ms) {
    $sb = New-Object System.Text.StringBuilder
    $end = (Get-Date).AddMilliseconds($ms)
    while ((Get-Date) -lt $end) {
        if ($sp.BytesToRead -gt 0) { [void]$sb.Append($sp.ReadExisting()) } else { Start-Sleep -Milliseconds 20 }
    }
    return $sb.ToString()
}

$ok = @(); $failed = @()
foreach ($port in $Ports) {
    Write-Host "`n=== $port ===" -ForegroundColor Cyan
    $sp = New-Object System.IO.Ports.SerialPort $port, 115200, "None", 8, "One"
    $sp.DtrEnable = $false   # don't pulse the board's auto-reset lines
    $sp.RtsEnable = $false
    $sp.NewLine = "`r"
    try {
        $sp.Open()
    } catch {
        Write-Host "  can't open $port (busy? close PuTTY / the serial monitor)" -ForegroundColor Red
        $failed += $port
        continue
    }
    try {
        $sp.DiscardInBuffer()
        # An empty line shows the prompt. A board left in text mode would send the
        # command to the net as a message, so leave text mode first.
        $sp.Write("`r")
        $probe = Read-For $sp 400
        if ($probe -match "text> ") { $sp.Write("exit`r"); [void](Read-For $sp 300) }
        $sp.Write("$line`r")
        $reply = Read-For $sp $WaitMs
        $reply = ($reply -replace "`r", "") -split "`n" | ForEach-Object { $_ -replace "^(text)?> ?", "" } |
            Where-Object { $_.Trim() -ne "" -and $_.Trim() -ne ">" -and $_.Trim() -ne $line }
        if ($reply) { $reply | ForEach-Object { Write-Host "  $_" } } else { Write-Host "  (no reply)" -ForegroundColor Yellow }
        $ok += $port
    } finally {
        $sp.Close()
    }
}

Write-Host ""
if ($ok.Count)     { Write-Host ("Sent:   " + ($ok -join ", ")) -ForegroundColor Green }
if ($failed.Count) { Write-Host ("Failed: " + ($failed -join ", ")) -ForegroundColor Red; exit 1 }
