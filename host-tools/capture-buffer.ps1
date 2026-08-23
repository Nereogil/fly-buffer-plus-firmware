<#
  capture-buffer.ps1  -Label good|bad
  READ-ONLY. Queries every FLY buffer currently attached and writes one
  capture file per unit, named by its USB serial. Writes nothing to the device.
#>
param([string]$Label = "unlabeled")

$ErrorActionPreference = "Stop"

# Known units, pinned by USB serial so a label can never be attached to the wrong board.
$KnownLabels = @{ }   # optional: @{ "<usb-serial>" = "label" }
$outDir = Join-Path $PSScriptRoot "captures"
if (-not (Test-Path $outDir)) { New-Item -ItemType Directory -Path $outDir | Out-Null }

# map COM port -> USB serial for FLY buffers (VID_0483 / PID_5740)
$units = @()
Get-CimInstance Win32_PnPEntity | Where-Object { $_.Name -match '\(COM(\d+)\)' -and $_.DeviceID -match 'VID_0483&PID_5740' } | ForEach-Object {
    $port = "COM" + ([regex]::Match($_.Name,'\(COM(\d+)\)')).Groups[1].Value
    $serial = $_.DeviceID.Substring($_.DeviceID.LastIndexOf([char]92) + 1)
    $units += [pscustomobject]@{ Port=$port; Serial=$serial }
}

if ($units.Count -eq 0) { Write-Output "No FLY buffer found (VID_0483&PID_5740)."; exit 1 }

# read-only query set, including the two the web tool never sends
$queries = @('version','info','rt','accel','speed','I')

foreach ($u in $units) {
    if ($KnownLabels.ContainsKey($u.Serial)) { $lbl = $KnownLabels[$u.Serial] } else { $lbl = $Label }
    Write-Output "=== $($u.Port)  serial=$($u.Serial)  label=$lbl ==="
    $lines = @("# FLY buffer capture")
    $lines += "# label  : $lbl"
    $lines += "# port   : $($u.Port)"
    $lines += "# serial : $($u.Serial)"
    $lines += "# taken  : $(Get-Date -Format o)"
    $lines += ""

    $p = New-Object System.IO.Ports.SerialPort $u.Port,115200,'None',8,'One'
    $p.NewLine = "`n"; $p.ReadTimeout = 300; $p.DtrEnable = $true; $p.RtsEnable = $true
    try {
        $p.Open(); Start-Sleep -Milliseconds 400; $p.DiscardInBuffer()
        foreach ($q in $queries) {
            $lines += ">> $q"
            $p.Write("$q`n")
            $sw = [System.Diagnostics.Stopwatch]::StartNew()
            while ($sw.Elapsed.TotalMilliseconds -lt 1200) {
                try { $l = $p.ReadLine(); if ($l.Trim()) { $lines += $l.Trim() } }
                catch [TimeoutException] { }
            }
        }
    } catch {
        $lines += "ERROR: $($_.Exception.Message)"
    } finally {
        if ($p.IsOpen) { $p.Close() }
    }

    $file = Join-Path $outDir "$lbl-$($u.Serial).txt"
    $lines | Set-Content -Path $file -Encoding utf8
    $lines | Where-Object { $_ -notmatch '^#' -and $_ -ne '' } | ForEach-Object { Write-Output "  $_" }
    Write-Output "  -> saved $file"
    Write-Output ""
}
