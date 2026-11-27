<#
TrueLimit: measure what actually reaches the screen, with PresentMon (Intel, open source, MIT).

PresentMon isn't included: download the console build (PresentMon-x.y.z-x64.exe) from
https://github.com/GameTechDev/PresentMon/releases and pass its path with -PresentMon.

Record 30 s of a running game, then summarize:
    powershell -ExecutionPolicy Bypass -File tools\measure.ps1 -PresentMon C:\Tools\PresentMon.exe -Process MyGame.exe -Seconds 30 -Out with_truelimit.csv

Summarize existing captures (and compare two):
    powershell -ExecutionPolicy Bypass -File tools\measure.ps1 -Csv without.csv,with_truelimit.csv

What it reports per capture: frames shown per second, how many of them were generated (if PresentMon reports a
frame type), average and 1% low, and how even the frames are (share within 1 ms of the median, standard deviation).
Run as administrator if PresentMon can't see the game.
#>
param(
    [string]$PresentMon,
    [string]$Process,
    [int]$Seconds = 30,
    [string]$Out = "truelimit_capture.csv",
    [string[]]$Csv
)

function Get-Column($Row, [string[]]$Names) {
    foreach ($n in $Names) {
        if ($Row.PSObject.Properties.Name -contains $n) { return $n }
    }
    return $null
}

function Show-Summary([string]$Path) {
    $rows = Import-Csv $Path
    if ($rows.Count -lt 10) { Write-Output "${Path}: too few rows ($($rows.Count))"; return }

    # Column names differ between PresentMon versions; take the first that exists.
    $display = Get-Column $rows[0] @("MsBetweenDisplayChange", "DisplayedTime", "MsDisplayedTime")
    $type = Get-Column $rows[0] @("FrameType")
    if (-not $display) {
        Write-Output "${Path}: no display-time column (found: $($rows[0].PSObject.Properties.Name -join ', '))"
        return
    }

    $times = @()
    $generated = 0
    $shown = 0
    foreach ($r in $rows) {
        $v = 0.0
        if (-not [double]::TryParse($r.$display, [Globalization.NumberStyles]::Float, [Globalization.CultureInfo]::InvariantCulture, [ref]$v)) { continue }
        if ($v -le 0) { continue }   # not displayed (dropped)
        $times += $v
        $shown++
        if ($type -and $r.$type -and $r.$type -notmatch '^(Application|NotSet|0)$') { $generated++ }
    }
    if ($times.Count -lt 10) { Write-Output "${Path}: too few displayed frames"; return }

    $sum = ($times | Measure-Object -Sum).Sum
    $mean = $sum / $times.Count
    $sorted = $times | Sort-Object
    $median = $sorted[[int]($sorted.Count / 2)]
    $slowCount = [Math]::Max(1, [int]($sorted.Count / 100))
    $slow = $sorted[($sorted.Count - $slowCount)..($sorted.Count - 1)]
    $low1 = 1000.0 * $slowCount / (($slow | Measure-Object -Sum).Sum)
    $var = ($times | ForEach-Object { ($_ - $mean) * ($_ - $mean) } | Measure-Object -Sum).Sum / $times.Count
    $within = ($times | Where-Object { [Math]::Abs($_ - $median) -le 1.0 }).Count / $times.Count

    Write-Output ("{0}" -f $Path)
    Write-Output ("  on screen: {0:N1} fps average, 1% low {1:N1} fps" -f (1000.0 / $mean), $low1)
    if ($type) {
        Write-Output ("  generated: {0} of {1} shown frames ({2:P0})" -f $generated, $shown, ($generated / [double]$shown))
    } else {
        Write-Output "  generated: unknown (this PresentMon version doesn't report a frame type)"
    }
    Write-Output ("  evenness: {0:P0} of frames within 1 ms of the median ({1:N2} ms), std dev {2:N2} ms" -f $within, $median, [Math]::Sqrt($var))
}

if ($PresentMon) {
    if (-not (Test-Path $PresentMon)) { Write-Output "PresentMon not found at $PresentMon"; exit 1 }
    if (-not $Process) { Write-Output "Pass -Process (the game's .exe name)"; exit 1 }
    Write-Output "Recording $Seconds s of $Process with PresentMon..."
    & $PresentMon --process_name $Process --output_file $Out --timed $Seconds --terminate_after_timed --no_console_stats
    if (-not (Test-Path $Out)) { Write-Output "No capture written (is the game running? try as administrator)"; exit 1 }
    $Csv = @($Out)
}

if (-not $Csv) { Get-Help $MyInvocation.MyCommand.Path; exit 1 }
$Csv = $Csv | ForEach-Object { $_ -split ',' } | Where-Object { $_ }   # "-Csv a.csv,b.csv" arrives as one string via -File
foreach ($c in $Csv) { Show-Summary $c; Write-Output "" }
