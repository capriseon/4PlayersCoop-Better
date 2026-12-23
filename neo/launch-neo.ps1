# Starts VODKA 0.9.0 with the split screen mod, on settings of its own, and packs the logs into one file afterwards.
param(
    [switch]$Intro,
    [switch]$Check,
    [string]$GameDir
)
$ErrorActionPreference = 'Stop'

$coop = $PSScriptRoot
$root = Split-Path -Parent $coop
$runtime = Join-Path $coop 'runtime'
$shvi = Join-Path $runtime 'shvi'
$vodka = Join-Path $root 'vodka.exe'
$logs = Join-Path $coop 'logs'

if (-not (Test-Path -LiteralPath $vodka -PathType Leaf)) {
    throw "vodka.exe is not here. Put Play-NEO.cmd and the 'coop' folder into your VODKA 0.9.0 folder, next to vodka.exe."
}
# The mod is made for 0.9.0. An older one starts too, but looks worse, and its logs say nothing about the new one.
$text = [Text.Encoding]::GetEncoding(28591).GetString([IO.File]::ReadAllBytes($vodka))
$made = [regex]::Match($text, 'VODKA-BUILD-ID:[0-9a-f]+-(\d{8})').Groups[1].Value
$text = $null
if ($made -and [int]$made -lt 20261222) {
    Write-Host ''
    Write-Host "WRONG FOLDER: this one has an older VODKA, made on $($made.Substring(0, 4))-$($made.Substring(4, 2))-$($made.Substring(6, 2))." -ForegroundColor Yellow
    Write-Host "  $root" -ForegroundColor Yellow
    Write-Host 'Unzip the mod into your VODKA 0.9.0 folder instead and start Play-NEO.cmd there.' -ForegroundColor Yellow
    if ((Read-Host 'Type yes to play with the old one anyway, or just press Enter to stop') -ne 'yes') { throw 'Stopped. Nothing was changed.' }
}
foreach ($part in 'runtime\neo\coop_neo.asi', 'runtime\shvi\shvi_core.dll', 'runtime\shvi\plugins\story_probe.asi', 'runtime\shvi\natives\1794606036.json') {
    if (-not (Test-Path -LiteralPath (Join-Path $coop $part) -PathType Leaf)) { throw "Missing coop\$part. Extract the whole zip again. If it goes missing by itself, look in your antivirus." }
}
if (Get-Process -Name vodka, vodka-coop, vodka-launcher -ErrorAction SilentlyContinue) { throw 'Close VODKA and its launcher first.' }

# Yours stays when a new version is unpacked over the old one.
$ini = Join-Path $shvi 'coop.ini'
if (-not (Test-Path -LiteralPath $ini -PathType Leaf)) { Copy-Item -LiteralPath (Join-Path $coop 'coop.default.ini') -Destination $ini }

# ---- What the launcher knows
$appData = if ($env:APPDATA) { Join-Path $env:APPDATA 'app.skuza.vodka' } else { $root }
$config = $null
foreach ($candidate in (Join-Path $root 'launcher-config.json'), (Join-Path $appData 'launcher-config.json')) {
    if (Test-Path -LiteralPath $candidate -PathType Leaf) {
        $configPath = $candidate
        $config = Get-Content -Raw -Encoding UTF8 -LiteralPath $candidate | ConvertFrom-Json
        break
    }
}
function Known($section, $name) {
    if ($config -and $config.PSObject.Properties[$section] -and $config.$section -and $config.$section.PSObject.Properties[$name]) { $config.$section.$name }
}
function Folder($name, $key) {
    $known = Known 'paths' $key
    if ($known) { [string]$known }
    elseif (Test-Path -LiteralPath (Join-Path $root $name) -PathType Container) { Join-Path $root $name }
    else { Join-Path $appData $name }
}
if (-not $GameDir) { $GameDir = [string](Known 'paths' 'gameDir') }
if (-not $GameDir) { throw 'Your game folder is not set. Open the VODKA launcher once and choose it there.' }
$title = Join-Path $GameDir 'game_scarlett_master.exe'
if (-not (Test-Path -LiteralPath $title -PathType Leaf)) { throw "The game is not at $title. Check the folder in the VODKA launcher." }
$dataDir = Folder 'data' 'dataDir'
$cacheDir = Folder 'cache' 'cacheDir'
$console = [string](Known 'launch' 'console')
if ($console -notin 'series-s', 'series-x') { $console = 'series-s' }

Get-ChildItem Env: | Where-Object Name -Match '^(LARP_|VICTORY_SCRIPTHOOK)' | ForEach-Object { Remove-Item "Env:$($_.Name)" }
$env:LARP_GAME_DIR = $GameDir
$env:LARP_DATA_DIR = $dataDir
$env:LARP_CACHE_DIR = $cacheDir
$shaders = [string](Known 'paths' 'shaderReplace')
if (-not $shaders) { $shaders = Join-Path $root 'shader-replace' }
if (Test-Path -LiteralPath $shaders -PathType Container) { $env:LARP_SHADER_REPLACE = $shaders }
foreach ($pair in @{ LARP_DLSS_PATH = 'dlss'; LARP_FSR_PATH = 'fsr'; LARP_XESS_PATH = 'xess'; LARP_STREAMLINE_DIR = 'streamline' }.GetEnumerator()) {
    $dir = Join-Path $root $pair.Value
    if (Test-Path -LiteralPath $dir -PathType Container) { Set-Item "Env:$($pair.Key)" $dir }
}
$resolution = [string](Known 'launch' 'resolution')
if ($resolution -and $resolution -ne 'default') { $env:LARP_RESOLUTION = $resolution }
$rt = [string](Known 'launch' 'rt')
if ($rt) { $env:LARP_RT = $rt }

# ---- What split screen needs
$env:LARP_MODS_DIR = Join-Path $runtime 'neo'
$env:LARP_MODS_DIR_ONLY = '1'
$env:LARP_MNK = '0'              # The keyboard and the mouse are P2's.
$env:LARP_FRAME_GENERATION = 'off' # Generated frames would mix the two of you.
$env:LARP_FIRST_PERSON = 'off'
$env:LARP_LOG = 'info'
$env:NO_COLOR = '1'
$env:VICTORY_SCRIPTHOOK = '1'
$env:VICTORY_SCRIPTHOOK_DIR = $runtime

if ($Check) {
    & $vodka config
    Write-Host "Settings:  $(if ($configPath) { $configPath } else { 'none found' })"
    Write-Host "Game:      $title ($console)"
    exit 0
}

# ---- Settings of its own
# VODKA keeps one settings file. While you play NEO, NEO's is in its place, and yours comes back afterwards.
$settings = Join-Path $dataDir '7952987A\settings.ini'
$yours = "$settings.yours"
$ours = "$settings.neo"
$swapped = $false
function Restore-Yours {
    if (Test-Path -LiteralPath $yours -PathType Leaf) {
        if (Test-Path -LiteralPath $settings -PathType Leaf) { Move-Item -Force -LiteralPath $settings -Destination $ours }
        Move-Item -Force -LiteralPath $yours -Destination $settings
    }
}
Restore-Yours # The last time was cut short, for instance by a power cut.
if (Test-Path -LiteralPath $settings -PathType Leaf) {
    $first = -not (Test-Path -LiteralPath $ours -PathType Leaf)
    $text = [IO.File]::ReadAllText($(if ($first) { $settings } else { $ours }))
    # These have to be so for split screen. The others are only a start, and F10 changes them.
    $must = [ordered]@{ frame_generation = 'off'; frame_warp = 'off'; motion_blur = 'off'; neural_rendering = 'off'; first_person = 'off'; upscaler = 'dlss' }
    $start = [ordered]@{ upscaler_mode = 'quality'; ray_reconstruction = 'on'; reflex = 'off'; frame_rate = '60' }
    $changes = [ordered]@{}
    foreach ($k in $must.Keys) { $changes[$k] = $must[$k] }
    if ($first) { foreach ($k in $start.Keys) { $changes[$k] = $start[$k] } }
    foreach ($k in $changes.Keys) {
        $line = "(?m)^[ \t]*$k[ \t]*=[^\r\n]*"
        if ([regex]::IsMatch($text, $line)) { $text = [regex]::Replace($text, $line, "$k = $($changes[$k])") }
        else { $text = [regex]::Replace($text, '(?m)^\[picture\][ \t]*(\r?\n)', "[picture]`$1$k = $($changes[$k])`$1", 1) }
    }
    Copy-Item -Force -LiteralPath $settings -Destination $yours
    $swapped = $true
    [IO.File]::WriteAllText($settings, $text)
} else {
    Write-Host 'No VODKA settings yet, so it starts with its own.'
}

# ---- Play
New-Item -ItemType Directory -Force $logs, $cacheDir | Out-Null
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$log = Join-Path $logs "neo-$stamp"
$shviLog = Join-Path $shvi 'shvi.log'
$neoLog = Join-Path $shvi 'neo.log'
# After a freeze this window is often closed as well, and nothing was put together. Last time's notes are still here.
$old = Get-ChildItem -File -ErrorAction SilentlyContinue -Path $logs -Filter 'neo-*.err.log' | Sort-Object Name | Select-Object -Last 1
if ($old -and (Test-Path -LiteralPath $shviLog -PathType Leaf)) {
    $was = $old.Name.Substring(4, $old.Name.Length - 12)
    $left = Join-Path $logs "NEO-logs-$was.zip"
    if (-not (Test-Path -LiteralPath $left)) {
        $files = @($old.FullName, (Join-Path $logs "neo-$was.out.log"), (Join-Path $logs "neo-$was.card.csv"), $shviLog, $neoLog, (Join-Path $shvi 'coop.ini'), $ours) |
            Where-Object { Test-Path -LiteralPath $_ -PathType Leaf }
        try {
            Compress-Archive -LiteralPath $files -DestinationPath $left -Force
            Write-Host "Last time was cut short. Its logs are in: $left"
        } catch { Write-Host "Last time's logs could not be put together: $($_.Exception.Message)" }
    }
}
Remove-Item -Force -ErrorAction SilentlyContinue -LiteralPath $shviLog, $neoLog, (Join-Path $shvi 'probe_status.txt')
$arguments = @('run', ('"' + $title + '"'), '--execute', '--console', $console)
foreach ($pair in @{ '--stream-budget' = 'streamBudget'; '--card-budget' = 'cardBudget' }.GetEnumerator()) {
    $mb = Known 'launch' $pair.Value
    if ("$mb" -match '^\d+$' -and [int]"$mb" -gt 0) { $arguments += @($pair.Key, "$mb") }
}
$arguments += '--'
if (-not $Intro) { $arguments += '-skipToIIS' }

Write-Host 'Split screen NEO, for VODKA 0.9.0'
Write-Host 'P1 plays on the controller, P2 on mouse and keyboard. F8 opens the menu.'
Write-Host 'Keep this window open. It puts your own settings back when the game closes.'
$started = Get-Date
$code = -1
# How busy the graphics card is, every five seconds. It tells whether the card or the processor sets the pace.
$cardLog = "$log.card.csv"
$card = $null
$smi = if ($env:SystemRoot) { Join-Path $env:SystemRoot 'System32\nvidia-smi.exe' }
if ($smi -and (Test-Path -LiteralPath $smi -PathType Leaf)) {
    try {
        $card = Start-Process -FilePath $smi -PassThru -WindowStyle Hidden -RedirectStandardOutput $cardLog `
            -ArgumentList '--query-gpu=timestamp,utilization.gpu,clocks.gr,memory.used,power.draw,temperature.gpu', '--format=csv', '-l', '5'
    } catch { $card = $null }
}
try {
    $p = Start-Process -FilePath $vodka -WorkingDirectory $root -ArgumentList $arguments -PassThru -NoNewWindow `
        -RedirectStandardOutput "$log.out.log" -RedirectStandardError "$log.err.log"
    $null = $p.Handle # Without this the exit code is lost.
    $p.WaitForExit()
    $code = $p.ExitCode
} finally {
    if ($card -and -not $card.HasExited) { try { $card.Kill(); $card.WaitForExit(3000) | Out-Null } catch { } }
    if ($swapped) { Restore-Yours }
}

# ---- One file with everything
$minutes = [math]::Round(((Get-Date) - $started).TotalMinutes, 1)
$pack = "$log-pack"
New-Item -ItemType Directory -Force $pack | Out-Null
$files = @("$log.out.log", "$log.err.log", $shviLog, $neoLog, (Join-Path $shvi 'coop.ini'), $ours, $cardLog)
$files += Get-ChildItem -File -ErrorAction SilentlyContinue -Path (Join-Path $dataDir '7952987A') -Filter '*.log' | Where-Object LastWriteTime -ge $started | ForEach-Object FullName
foreach ($f in $files) { if (Test-Path -LiteralPath $f -PathType Leaf) { Copy-Item -LiteralPath $f -Destination $pack } }
$gpu = try { (Get-CimInstance Win32_VideoController | ForEach-Object { "$($_.Name) $($_.DriverVersion)" }) -join '; ' } catch { 'unknown' }
@("NEO 4.10, exit code $code, $minutes minutes", "Console $console, resolution $env:LARP_RESOLUTION", "Card $gpu", "Windows $([Environment]::OSVersion.Version)",
    "VODKA made $made, in $(Split-Path -Leaf $root)", "vodka.exe $((Get-FileHash -LiteralPath $vodka -Algorithm SHA256).Hash)") | Set-Content -Encoding UTF8 -LiteralPath (Join-Path $pack 'about.txt')
$zip = Join-Path $logs "NEO-logs-$stamp.zip"
Compress-Archive -Path (Join-Path $pack '*') -DestinationPath $zip -Force
Remove-Item -Recurse -Force -LiteralPath $pack
Write-Host ''
Write-Host "The game closed after $minutes minutes (code $code)."
Write-Host "Send this one file: $zip"
if ($env:OS -eq 'Windows_NT' -and -not $env:NEO_TEST) { Start-Process explorer.exe "/select,`"$zip`"" }
