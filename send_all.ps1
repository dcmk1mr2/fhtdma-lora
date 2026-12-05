# Send one terminal command to every connected board and show each reply.
#
#   .\send_all.ps1 set netmode managed           # all boards found
#   .\send_all.ps1 -Ports COM3,COM5 status       # only these ports
#   send_all.bat set time bench                  # same, from cmd or a shortcut
#   .\send_all.ps1 -File setup.txt               # every line of a text file, in order
#
# With -File, each line is one terminal command. Blank lines and anything after
# a # are skipped. A line that is only a frequency or a range (927.5 or
# 903.0-903.6) is sent as "set block <line>", so a plain list of frequencies
# works as a blocklist file.
#
# Boards are found by their USB-serial chip: CP210x (Heltec, most LilyGO) or
# WCH CH9102/CH340 (some T-Beams). Close PuTTY and other serial monitors first:
# a port that is open elsewhere can't be used and shows "busy".

[CmdletBinding(PositionalBinding = $false)]
param(
    [Parameter()][string[]]$Ports = @(),
    [Parameter()][int]$WaitMs = 1500,
    [Parameter()][string]$File = "",
    [Parameter(ValueFromRemainingArguments = $true)][string[]]$Command
)

# Via send_all.bat (powershell -File) "-Ports COM3,COM5" arrives as one string: split it.
$Ports = @($Ports | ForEach-Object { $_ -split "," } | Where-Object { $_ })
$lines = @()
if ($File) {
    if (-not (Test-Path $File)) { Write-Host "File not found: $File" -ForegroundColor Red; exit 1 }
    foreach ($l in Get-Content $File) {
        $t = ($l -replace "#.*$", "").Trim()
        if (-not $t) { continue }
        if ($t -match "^[0-9]+(\.[0-9]+)?(\s*-\s*[0-9]+(\.[0-9]+)?)?$") { $t = "set block " + ($t -replace "\s", "") }
        $lines += $t
    }
    if ($lines.Count -eq 0) { Write-Host "No commands in $File" -ForegroundColor Yellow; exit 1 }
} else {
    $one = ($Command -join " ").Trim()
    if ($one) { $lines = @($one) }
}
if ($lines.Count -eq 0) {
    Write-Host "Usage: send_all.bat <command>     e.g.  send_all.bat set netmode managed" -ForegroundColor Yellow
    Write-Host "       send_all.bat -File <file>  one command (or block frequency) per line" -ForegroundColor Yellow
    exit 1
}
$line = if ($File) { "$($lines.Count) commands from $File" } else { $lines[0] }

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
        foreach ($cmd in $lines) {
            if ($lines.Count -gt 1) { Write-Host "  > $cmd" -ForegroundColor DarkGray }
            $sp.Write("$cmd`r")
            $reply = Read-For $sp $WaitMs
            $reply = ($reply -replace "`r", "") -split "`n" | ForEach-Object { $_ -replace "^(text)?> ?", "" } |
                Where-Object { $_.Trim() -ne "" -and $_.Trim() -ne ">" -and $_.Trim() -ne $cmd }
            if ($reply) { $reply | ForEach-Object { Write-Host "  $_" } } else { Write-Host "  (no reply)" -ForegroundColor Yellow }
        }
        $ok += $port
    } finally {
        $sp.Close()
    }
}

Write-Host ""
if ($ok.Count)     { Write-Host ("Sent:   " + ($ok -join ", ")) -ForegroundColor Green }
if ($failed.Count) { Write-Host ("Failed: " + ($failed -join ", ")) -ForegroundColor Red; exit 1 }
