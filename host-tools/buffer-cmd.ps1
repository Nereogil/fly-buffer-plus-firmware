<#
  buffer-cmd.ps1 -Cmd "steps 916"      send one command, show before/after info
  buffer-cmd.ps1 -Cmd "info"           query only
  Optional -Serial pins it to one board's USB serial; blank uses the first found.
#>
param(
  [Parameter(Mandatory=$true)][string]$Cmd,
  [string]$Serial = ""   # blank = first FLY buffer found
)
$ErrorActionPreference = "Stop"

$dev = Get-CimInstance Win32_PnPEntity | Where-Object {
    $_.Name -match '\(COM(\d+)\)' -and $_.DeviceID -match 'VID_0483&PID_5740' -and
    ($Serial -eq '' -or $_.DeviceID -match $Serial) } | Select-Object -First 1
if (-not $dev) { Write-Output "ABORT: no FLY buffer attached."; exit 1 }
$port = "COM" + ([regex]::Match($dev.Name,'\(COM(\d+)\)')).Groups[1].Value
Write-Output "buffer on $port"

$p = New-Object System.IO.Ports.SerialPort $port,115200,'None',8,'One'
$p.NewLine = "`n"; $p.ReadTimeout = 300; $p.DtrEnable = $true; $p.RtsEnable = $true

function Send($sp, $c, $ms) {
    Write-Output ">> $c"
    $sp.Write("$c`n")
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    while ($sw.Elapsed.TotalMilliseconds -lt $ms) {
        try { $l = $sp.ReadLine(); if ($l.Trim()) { Write-Output "   $($l.Trim())" } }
        catch [TimeoutException] { }
    }
}

try {
    $p.Open(); Start-Sleep -Milliseconds 400; $p.DiscardInBuffer()
    $isWrite = $Cmd.Trim() -match '\s'
    if ($isWrite) { Write-Output "--- BEFORE ---"; Send $p "info" 1200; Write-Output "" }
    Send $p $Cmd 1500
    if ($isWrite) { Write-Output ""; Write-Output "--- AFTER ---"; Send $p "info" 1200 }
} catch {
    Write-Output "ERROR: $($_.Exception.Message)"
    if ($_.Exception.Message -match 'denied') {
        Write-Output "HINT: the Mellow web tool (Chrome) holds the port. Click Disconnect there."
    }
} finally { if ($p.IsOpen) { $p.Close() } }
