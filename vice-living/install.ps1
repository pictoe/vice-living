# Vice Living installer: copies the mod into a game folder (VODKA, Larp, LarpCity...): ViceLiving.asi and its folder where
# your ViceHook loads .asi files, plugins\ViceLivingLink.asi and scripts\vice_living_phone.luau for the phone apps.
#   powershell -ExecutionPolicy Bypass -File install.ps1 -Runner "C:\Games\vodka-win64"
# or drag the game folder (the one with vodka.exe or larp.exe in it) onto Install.cmd. Nothing of yours is touched: your homes, cars,
# furniture, garages and outfits live in files the release doesn't have (homes.ini, garage.txt, garages.ini, wardrobe.ini...), so they stay.
# Since v1.16 the phone apps are Vice Living's own (no phone-kit): this also undoes what older versions did to phone-kit.
#   -Uninstall takes the mod out and keeps everything of yours (Uninstall.cmd). -NoUpdateCheck doesn't ask GitHub for a newer version.
param([string]$Runner, [switch]$NoApps, [switch]$NoBankLink, [ValidateSet('', 'mods', 'plugins')][string]$Into = '',
      [switch]$Uninstall, [switch]$NoUpdateCheck, [string]$Backups = '', [switch]$Restore)
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
$version = 'dev'   # the release's own number is written here when it's packed
$asks = -not $env:VL_NO_PAUSE   # someone is there to answer
$repo = 'https://github.com/pictoe/vice-living'

function Say($t, $c = 'Gray') { Write-Host $t -ForegroundColor $c }
function Wait-Close { if ($Host.Name -eq 'ConsoleHost' -and -not $env:VL_NO_PAUSE) { Read-Host 'Press Enter to close' | Out-Null } }
function Stop-With($t) { Say $t 'Red'; Wait-Close; exit 1 }

# Install.cmd opened inside the zip: Windows takes out that one file, and there is nothing beside it to install.
if (-not (Test-Path -LiteralPath (Join-Path $here 'mods\ViceLiving.asi')) -or -not (Test-Path -LiteralPath (Join-Path $here 'mods\ViceLiving\homes.txt'))) {
    Stop-With ("Vice Living's own files aren't beside this installer. Right-click the ViceLiving zip, choose Extract All, and run Install.cmd from the extracted folder.`n" +
               "If you did that already, your antivirus may have taken ViceLiving.asi away: look in its history and allow it.")
}
Get-ChildItem -LiteralPath $here -Recurse -File -EA SilentlyContinue | Where-Object { $_.Extension -notin '.jpg', '.png' } | Unblock-File -EA SilentlyContinue   # "this file came from another computer"

function Get-Sha($path) {  # not Get-FileHash: started from a PowerShell 7 window, Windows PowerShell can't always find it
    $sha = [Security.Cryptography.SHA256]::Create(); $in = [IO.File]::OpenRead($path)
    try { [BitConverter]::ToString($sha.ComputeHash($in)).Replace('-', '').ToLower() } finally { $in.Dispose(); $sha.Dispose() }
}

# ---- a newer version? Asked of GitHub's public release page; nothing about you is sent, and without internet it just goes on ----
if ($asks -and -not $Uninstall -and -not $NoUpdateCheck -and $version -ne 'dev') {
    try {
        [Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
        $new = Invoke-RestMethod 'https://api.github.com/repos/pictoe/vice-living/releases/latest' -TimeoutSec 6 -UserAgent 'ViceLiving-installer'
        $newer = [version]($new.tag_name.TrimStart('v')) -gt [version]($version.TrimStart('v'))
    } catch { $newer = $false }
    if ($newer) {
        Say "Vice Living $($new.tag_name) is out. This is $version." 'Cyan'
        if ((Read-Host "Type Y to download and install $($new.tag_name) instead, or press Enter to go on with $version") -match '^\s*y') {
            $zip = $new.assets | Where-Object name -eq 'ViceLiving.zip' | Select-Object -First 1
            $sums = $new.assets | Where-Object name -eq 'SHA256SUMS.txt' | Select-Object -First 1
            if (-not $zip -or -not $sums) { Stop-With "That release has no checksum list to check the download with. Get it from $repo/releases yourself." }
            $dir = Join-Path $env:TEMP ('ViceLiving-' + $new.tag_name + '-' + (Get-Date -Format 'yyyyMMddHHmmss'))
            New-Item -ItemType Directory $dir | Out-Null
            Say 'Downloading (about 200 MB)...'
            try {
                $ProgressPreference = 'SilentlyContinue'   # its progress bar makes Windows PowerShell download ten times slower
                Invoke-WebRequest $zip.browser_download_url -OutFile (Join-Path $dir 'ViceLiving.zip') -UseBasicParsing
                Invoke-WebRequest $sums.browser_download_url -OutFile (Join-Path $dir 'SHA256SUMS.txt') -UseBasicParsing
            } catch { $why = $_.Exception.Message; Remove-Item -LiteralPath $dir -Recurse -Force -EA SilentlyContinue; Stop-With "The download didn't work ($why). Get it from $repo/releases, or run this again and press Enter to go on with $version." }
            $want = Get-Content (Join-Path $dir 'SHA256SUMS.txt') | Where-Object { $_ -match '^([0-9a-fA-F]{64})\s+\*?ViceLiving\.zip\s*$' } | ForEach-Object { $Matches[1].ToLower() } | Select-Object -First 1
            if (-not $want -or (Get-Sha (Join-Path $dir 'ViceLiving.zip')) -ne $want) { Remove-Item -LiteralPath $dir -Recurse -Force -EA SilentlyContinue; Stop-With "The download doesn't match its checksum, so it isn't used. Try again later, or get it from $repo/releases." }
            Add-Type -AssemblyName System.IO.Compression.FileSystem
            [IO.Compression.ZipFile]::ExtractToDirectory((Join-Path $dir 'ViceLiving.zip'), (Join-Path $dir 'ViceLiving'))
            Say "Downloaded and checked. Installing $($new.tag_name)." 'Green'
            $pass = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-STA', '-File', (Join-Path $dir 'ViceLiving\install.ps1'), '-NoUpdateCheck')
            if ($Runner) { $pass += '-Runner', $Runner.TrimEnd('\') }
            & powershell.exe @pass
            $code = $LASTEXITCODE
            Remove-Item -LiteralPath $dir -Recurse -Force -EA SilentlyContinue   # 400 MB nobody needs any more
            exit $code
        }
    }
}

# ---- the game folder: the one with the game program in it (or VISE, or a mods folder with ViceHook) ----
$programs = 'vodka.exe', 'larp.exe', 'tequila.exe', 'clancy.exe', 'yotikz.exe', 'victory-suspect.exe', 'darner.exe', 'victory-amd.exe'
function Test-Runner($d) {
    if (-not $d -or -not (Test-Path -LiteralPath $d -PathType Container) -or $d.TrimEnd('\') -eq $here.TrimEnd('\')) { return $false }
    foreach ($f in $programs + 'vise_core.dll') { if (Test-Path -LiteralPath (Join-Path $d $f)) { return $true } }
    return [bool](Get-ChildItem -LiteralPath (Join-Path $d 'mods') -Filter 'ViceHook*.dll' -EA SilentlyContinue)
}
if (-not $Runner) {  # the zip was extracted into the game folder, or next to it
    $Runner = @((Split-Path $here -Parent), (Split-Path (Split-Path $here -Parent) -Parent)) | Where-Object { $_ -and (Test-Runner $_) } | Select-Object -First 1
    if ($Runner) { Say "Found your game folder: $Runner" 'Cyan' }
}
# Otherwise it's looked for: where the VODKA launcher starts the game, installed programs, and the places people unpack things.
function Find-Runners {
    $found = New-Object System.Collections.Generic.List[string]
    function Look($d) {
        if (-not $d) { return }
        $d = $d.TrimEnd('\')
        if ($found -contains $d -or $d.StartsWith($here.TrimEnd('\'), [StringComparison]::OrdinalIgnoreCase)) { return }
        foreach ($f in $programs) { if (Test-Path -LiteralPath (Join-Path $d $f) -PathType Leaf) { $found.Add($d); return } }
    }
    try { $cfg = Get-Content -LiteralPath (Join-Path $env:APPDATA 'app.skuza.vodka\launcher-config.json') -Raw -EA Stop | ConvertFrom-Json; if ($cfg.paths.larpExe) { Look (Split-Path $cfg.paths.larpExe) } } catch { }
    foreach ($k in 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\*', 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\*') {
        Get-ItemProperty $k -EA SilentlyContinue | Where-Object { $_.DisplayName -match 'vodka|larp|tequila|clancy|yotikz|suspect|darner|bogdy' -and $_.InstallLocation } | ForEach-Object { Look $_.InstallLocation.Trim('"') }
    }
    $like = 'vodka|larp|tequila|clancy|yotikz|suspect|darner|bogdy|gta|vice|game|leonida|runner|^bin$|mods?$'   # only folders with such names are opened further
    $roots = @($env:LOCALAPPDATA, "$env:LOCALAPPDATA\Programs", [Environment]::GetFolderPath('Desktop'), "$env:USERPROFILE\Downloads", [Environment]::GetFolderPath('MyDocuments'), $env:USERPROFILE)
    $roots += [IO.DriveInfo]::GetDrives() | Where-Object { $_.DriveType -eq 'Fixed' -and $_.IsReady } | ForEach-Object { $_.RootDirectory.FullName }
    foreach ($r in $roots) {
        if (-not $r -or -not (Test-Path -LiteralPath $r)) { continue }
        Look $r
        foreach ($a in Get-ChildItem -LiteralPath $r -Directory -EA SilentlyContinue) {
            if ($a.Name -notmatch $like) { continue }
            Look $a.FullName
            foreach ($b in Get-ChildItem -LiteralPath $a.FullName -Directory -EA SilentlyContinue) {
                Look $b.FullName
                if ($b.Name -match $like) { foreach ($c in Get-ChildItem -LiteralPath $b.FullName -Directory -EA SilentlyContinue) { Look $c.FullName } }
            }
        }
    }
    # with Vice Living in it already first, then the one played last
    , @($found | Sort-Object @{ Expression = { (Test-Path -LiteralPath (Join-Path $_ 'mods\ViceLiving.asi')) -or (Test-Path -LiteralPath (Join-Path $_ 'plugins\ViceLiving.asi')) }; Descending = $true },
        @{ Expression = { $t = [datetime]::MinValue; foreach ($f in 'vise.log', 'mods\ViceHook.log', 'logs') { $i = Get-Item -LiteralPath (Join-Path $_ $f) -EA SilentlyContinue; if ($i -and $i.LastWriteTime -gt $t) { $t = $i.LastWriteTime } }; $t }; Descending = $true })
}
if (-not $Runner -and $asks) {
    Say 'Looking for your game folder...'
    $list = Find-Runners
    if ($list.Count) {
        for ($k = 0; $k -lt [Math]::Min(9, $list.Count); $k++) { Say "  $($k + 1). $($list[$k])" 'Cyan' }
        $say = if ($list.Count -eq 1) { 'Press Enter to use it, or type N to pick another folder' } else { 'Type the number of the one you play with (Enter: 1), or N to pick another folder' }
        $a = (Read-Host $say).Trim()
        if ($a -eq '') { $Runner = $list[0] } elseif ($a -match '^[1-9]$' -and [int]$a -le $list.Count) { $Runner = $list[[int]$a - 1] }
    }
}
if (-not $Runner -and $asks) {
    try {
        Add-Type -AssemblyName System.Windows.Forms
        $pick = New-Object System.Windows.Forms.FolderBrowserDialog
        $pick.Description = 'Vice Living: pick your game folder, the one with the game program in it (vodka.exe, larp.exe, tequila.exe...)'
        $pick.ShowNewFolderButton = $false
        Say 'Pick your game folder in the window that opened (it may be behind this one).' 'Cyan'
        $owner = New-Object System.Windows.Forms.Form -Property @{ TopMost = $true }
        if ($pick.ShowDialog($owner) -eq 'OK') { $Runner = $pick.SelectedPath }
    } catch { }
}
if (-not $Runner) { $Runner = Read-Host 'Your game folder (the one with vodka.exe, larp.exe or tequila.exe in it, e.g. C:\Games\vodka-win64)' }
$Runner = $Runner.Trim('"', ' ').TrimEnd('\')
if ($Runner -match '^[A-Za-z]:$') { $Runner += '\' }   # a whole drive was dropped
if (Test-Path -LiteralPath $Runner -PathType Leaf) { $Runner = Split-Path $Runner -Parent }                # vodka.exe itself was dropped
if ((Split-Path $Runner -Leaf) -in @('mods', 'plugins', 'scripts')) { $Runner = Split-Path $Runner -Parent }   # one of its folders was dropped
if (-not (Test-Path -LiteralPath $Runner)) { Stop-With "There is no folder $Runner." }
# Coroq and VIctory-Bogdy for NVIDIA cards load VISE from a folder of VISE's own (their Mods tab, VISE's README): nothing in the program's folder would run us
$hookRunner = if (Test-Path -LiteralPath (Join-Path $Runner 'Coroq.exe')) { 'Coroq' } elseif ((Test-Path -LiteralPath (Join-Path $Runner 'Bogdy.exe')) -or (Test-Path -LiteralPath (Join-Path $Runner 'bogdy-engine.exe'))) { 'VIctory-Bogdy' } else { '' }
if ($hookRunner -and -not (Test-Path -LiteralPath (Join-Path $Runner 'vise_core.dll'))) { Stop-With "$hookRunner loads VISE from a folder of its own: the one with vise_kelvaroq_hook.dll and vise_core.dll in it (VISE's Kelvaroq package), which you add in $hookRunner's Mods tab. Drop that folder onto Install.cmd." }
if (-not (Test-Runner $Runner)) {  # one folder too high: the only folder in it that looks like the game
    $in = @(Get-ChildItem -LiteralPath $Runner -Directory -EA SilentlyContinue | Where-Object { Test-Runner $_.FullName })
    if ($in.Count -eq 1) { $Runner = $in[0].FullName; Say "The game is one folder down: $Runner" 'Cyan' }
    elseif ($in.Count -gt 1) { Stop-With ("More than one game folder in $Runner. Drop the right one onto Install.cmd:`n  " + (($in | ForEach-Object { $_.FullName }) -join "`n  ")) }
}
# larp-more-better and larp keep the game program and VISE in bin\, with mods\ beside bin\ (issue #21): bin\ is the game folder
# there, and $top the folder that has mods\.
function Test-Hook($d) { [bool](Get-ChildItem -LiteralPath (Join-Path $d 'mods') -Filter 'ViceHook*.dll' -EA SilentlyContinue) }
function Test-Program($d) { [bool]($programs + 'vise_core.dll' | Where-Object { Test-Path -LiteralPath (Join-Path $d $_) }) }
if (-not (Test-Program $Runner) -and (Test-Program (Join-Path $Runner 'bin'))) { $Runner = Join-Path $Runner.TrimEnd('\') 'bin' }
$top = $Runner
if ((Split-Path $Runner -Leaf) -eq 'bin' -and -not (Test-Path -LiteralPath (Join-Path $Runner 'mods')) -and (Test-Path -LiteralPath (Join-Path (Split-Path $Runner -Parent) 'mods'))) { $top = Split-Path $Runner -Parent }
# Where the mod goes (2026-12-18): ViceHook in mods\ loads the .asi files beside it (VODKA's native mods). With no ViceHook
# there, only VISE's own ViceHook bridge (ViceHook.dll beside vise_core.dll) can run it, and that one loads plugins\.
$hookInMods = Test-Hook $top
$viseBridge = (Test-Path -LiteralPath (Join-Path $Runner 'vise_core.dll')) -and (Test-Path -LiteralPath (Join-Path $Runner 'ViceHook.dll'))
if (-not $Into) { $Into = if (($hookInMods -and $top -eq $Runner) -or -not $viseBridge) { 'mods' } else { 'plugins' } }
$mods = Join-Path $(if ($Into -eq 'mods') { $top } else { $Runner }) $Into
if ($Into -eq 'mods' -and -not (Test-Path -LiteralPath $mods)) {
    if (Test-Runner $Runner) { New-Item -ItemType Directory -Force $mods | Out-Null }
    else { Stop-With "$Runner doesn't look like the game folder: no game program (vodka.exe, larp.exe, tequila.exe...), no VISE and no mods folder in it. Drop the folder that has them onto Install.cmd." }
}
if ($Into -eq 'plugins' -and $viseBridge) {
    Say $(if ($hookInMods) { "VISE is in bin\, so Vice Living goes beside it, in bin\plugins\." } else { "No ViceHook.dll in mods\, so Vice Living goes in plugins\ for VISE's own ViceHook bridge." }) 'Yellow'
    Say "  Everything works there." 'Yellow'
}
if ($Into -eq 'plugins' -and -not $viseBridge) { Stop-With "No VISE in $Runner (vise_core.dll and its ViceHook.dll), so nothing would load plugins\ for Vice Living." }
# What would keep it from running, said again at the end: these used to be a line that scrolled by above a green "Done".
$todo = @()
if ($Into -eq 'mods' -and -not $hookInMods) {
    if ($viseBridge) { $todo += "Nothing loads mods\ here: there is no ViceHook.dll in it, and VISE's own bridge only loads plugins\. Run this again without -Into mods." }
    else { $todo += "There is no mod loader here yet, so the game won't load Vice Living. Install VISE 0.8 or newer (it brings its own ViceHook), or put ViceHook.dll in mods\, then run this installer again." }
}
# ---- which runner and VISE this is, and whether we have played with them ----
# Tested by us with the whole in-game test: add a version here when it has passed.
$testedVodka = @{ '185f9c0a669d08fd' = '0.7.7'; 'f48d913f99a127c7' = '0.8.1' }   # vodka.exe carries no version, so its fingerprint
$testedLmb = '0.8.1'   # larp-more-better: homes, phone apps and menus tried in the game, not the whole test
# The runners that came after VODKA (its last version is from 24 Dec 2026): played with by us, fingerprint = version.
$runnerNames = @{ 'tequila.exe' = 'Tequila'; 'clancy.exe' = 'Clancy'; 'yotikz.exe' = 'Yotikz'; 'victory-suspect.exe' = 'Suspect'; 'darner.exe' = 'Darner'; 'victory-amd.exe' = 'VIctory-Bogdy' }
$testedOther = @{ '14bb0a596745887d' = '0.7.1' }
$testedList = 'Tequila 0.7.1'
$testedVise = '0.6.0', '0.8.0', '0.9.5', '0.9.8', '0.9.9', '0.9.10', '1.0.1'
$notes = @(); $runnerIs = ''; $viseIs = ''
$exe = $programs | ForEach-Object { Join-Path $Runner $_ } | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
if ($exe) {
    $build = [string](Get-Content -LiteralPath (Join-Path $Runner 'BUILD.txt') -TotalCount 1 -EA SilentlyContinue)   # "LarpMoreBetter 0.8.1 for Windows x64"
    $lmb = if ($build -match '^LarpMoreBetter ([0-9.]+)') { $Matches[1] } else { '' }
    $launch = [string](Get-Item -LiteralPath (Join-Path $Runner 'vodka-launcher.exe') -EA SilentlyContinue).VersionInfo.ProductVersion
    $core = $testedVodka[(Get-Sha $exe).Substring(0, 16)]
    $other = $runnerNames[(Split-Path $exe -Leaf)]   # one of the newer runners: its name, and its version when we know this build
    $otherVer = if ($other) { $testedOther[(Get-Sha $exe).Substring(0, 16)] } else { '' }
    $runnerIs = if ($lmb) { "larp-more-better $lmb" } elseif ($other) { ("$other " + $(if ($otherVer) { $otherVer } else { '(version unknown)' })) } else { (Split-Path $exe -Leaf).Replace('.exe', '') + ' ' + $(if ($core) { $core } elseif ($launch) { "$launch (its launcher's number)" } else { '(version unknown)' }) }
    if ($core -and $launch -and $launch -ne $core) { $notes += "This folder mixes two VODKA versions: vodka.exe is $core, its launcher $launch. That's a common cause of crashes. Unpack one version into a new, empty folder, or let the launcher update itself." }
    elseif (-not $core -and -not $otherVer -and $lmb -notin @($testedLmb)) { $notes += "We haven't played with this runner yet ($runnerIs). It will most likely work. If it doesn't, post the report: that's how it gets on the list. Tested: VODKA $(($testedVodka.Values | Sort-Object) -join ', '), larp-more-better $(@($testedLmb) -join ', ')$(-join ($testedList | ForEach-Object { ", $_" }))." }
}
# larp-more-better 0.9 (26 Dec 2026) is built differently: larp.exe stands in the main folder with larp_runtime.dll beside it, and only a VISE
# beside them is loaded, not one in bin\ (their issue 1051). VISE 1.0.1 can't put apps on the phone there (VISE's issue 535).
$lmb09 = Test-Path -LiteralPath (Join-Path $Runner 'larp_runtime.dll')
if ($lmb09) {
    $lmbIs = try { [string](Get-Content -LiteralPath (Join-Path $Runner 'release-manifest.json') -Raw -EA Stop | ConvertFrom-Json).version } catch { '' }
    $runnerIs = "larp-more-better $(if ($lmbIs) { $lmbIs } else { '0.9 or newer' })"
    $notes = @($notes | Where-Object { $_ -notlike "We haven't played with this runner yet*" })
    if (-not $viseBridge -and (Test-Path -LiteralPath (Join-Path $Runner 'bin\vise_core.dll'))) {
        $todo = @($todo | Where-Object { $_ -notlike 'There is no mod loader here yet*' })
        $todo += "VISE is in bin\, but $runnerIs only loads it from the folder larp.exe is in. Get VISE from its own page, drop this folder onto its Install-VISE.cmd, then run this installer again."
    }
    $notes += "On larp-more-better 0.9 players report that VISE 1.0.1 can't show any mod's phone apps yet, so you won't see Vice Living's either. Version 0.8.1 works. When a VISE newer than 1.0.1 is out, try that."
}
$cfgFile = @((Join-Path $Runner 'launcher-config.json'), $(if ($env:APPDATA) { Join-Path $env:APPDATA 'app.skuza.vodka\launcher-config.json' })) | Where-Object { $_ -and (Test-Path -LiteralPath $_) } | Select-Object -First 1
if ($cfgFile -and (Test-Path -LiteralPath (Join-Path $Runner 'vodka-launcher.exe'))) {
    try { $starts = Split-Path ([string](Get-Content -LiteralPath $cfgFile -Raw | ConvertFrom-Json).paths.larpExe) } catch { $starts = '' }
    if ($starts -and $starts.TrimEnd('\') -ne $Runner.TrimEnd('\') -and (Test-Path -LiteralPath $starts)) { $notes += "The VODKA launcher starts the game from another folder: $starts. Vice Living only runs in the folder it's installed in, so run Install.cmd for that one, or set the launcher's folder to this one (Settings > Launcher > Folders)." }
}
try { $viseIs = [string](Get-Content -LiteralPath (Join-Path $Runner 'vise-bundle.json') -Raw -EA Stop | ConvertFrom-Json).version } catch { $viseIs = '' }
if ($viseIs -like '0.9.0*') { $notes += "VISE 0.9.0 is one to skip: other mods have trouble with it. Get 0.9.1 or newer." }
elseif ($viseIs -and $viseIs -notin $testedVise) { $notes += "We haven't played with VISE $viseIs yet. It will most likely work. Tested: $($testedVise -join ', ')." }
if ($hookInMods -and $viseBridge -and $viseIs -match '^0\.9\.[0-8]') { $notes += "There's a ViceHook.dll in mods\ beside VISE $viseIs, which brings its own. Two of them can crash the game at the start: if that happens, take the one in mods\ out and run this installer again." }

# VISE's own menu leaves F4 to Kerosene only when Kerosene.asi is beside it in plugins\ (seen 25 Dec 2026, VISE 0.9.10): else F4
# opens both, one on top of the other, and every key goes to both. Nothing of ours, but adding VISE for Vice Living is how it starts.
if ((Test-Path -LiteralPath (Join-Path $Runner 'plugins\vise-menu.asi')) -and (Test-Path -LiteralPath (Join-Path $top 'mods\Kerosene.asi')) -and -not (Test-Path -LiteralPath (Join-Path $Runner 'plugins\Kerosene.asi'))) {
    $notes += "F4 opens two menus at once here, Kerosene's and VISE's, one on top of the other. To give VISE's another key: press Insert for VISE's menu alone, then Settings > Toggle Key > F9."
}

# The game, its launcher or our phone still running from this folder keeps the files in use
$busy = @(Get-Process -EA SilentlyContinue | Where-Object { $_.Path -and $_.Path.StartsWith($Runner.TrimEnd('\') + '\', [StringComparison]::OrdinalIgnoreCase) -and $_.ProcessName -notmatch 'launcher' })
$phoneLeft = @($busy | Where-Object { $_.ProcessName -eq 'ViceLivingPhone' })
if ($busy.Count -and $busy.Count -eq $phoneLeft.Count) { $phoneLeft | Stop-Process -Force -EA SilentlyContinue; Start-Sleep -Milliseconds 500; $busy = @() }   # our own phone, left over
if ($busy.Count) { Stop-With ("Close the game first, then run this again (still running: " + (($busy.ProcessName | Sort-Object -Unique) -join ', ') + ').') }

# ---- what's yours: homes, cars, businesses, furniture, outfits, pets, savings, your own prices and clothes packs ----
# Everything in the ViceLiving folder that the release doesn't bring. It's copied to Documents\Vice Living\backup before every
# install and uninstall (the mod does the same once a day when you play), and a new game folder can get it back from there.
$data = Join-Path $here 'mods\ViceLiving'
if (-not $Backups) { $Backups = Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'Vice Living\backup' }
function Get-Own($folder) {
    $own = @()
    foreach ($f in Get-ChildItem -LiteralPath $folder -File -EA SilentlyContinue) {
        if ($f.Extension -notin '.ini', '.txt' -or $f.Name -in 'install-report.txt', 'setscan.txt', 'command.txt', 'no-backup.txt') { continue }
        if ($f.Name -eq 'models-own.txt' -or -not (Test-Path -LiteralPath (Join-Path $data $f.Name))) { $own += $f.Name }
    }
    foreach ($d in Get-ChildItem -LiteralPath (Join-Path $folder 'clothes') -Directory -EA SilentlyContinue) {
        if (Test-Path -LiteralPath (Join-Path $data "clothes\$($d.Name)")) { continue }
        $own += Get-ChildItem -LiteralPath $d.FullName -Recurse -File | ForEach-Object { $_.FullName.Substring($folder.TrimEnd('\').Length + 1) }
    }
    , $own
}
function Get-BackupName {  # the game folder's name and four digits made from its whole path: two folders called vodka stay apart
    [uint64]$h = 2166136261
    foreach ($c in $Runner.TrimEnd('\').ToLowerInvariant().ToCharArray()) { $h = (($h -bxor [uint64][int]$c) * 16777619) -band 0xFFFFFFFFL }
    (Split-Path $Runner -Leaf).Trim(':', '\') + '-' + ($h -band 0xFFFF).ToString('x4')
}
function Backup-Own($folder) {
    $own = Get-Own $folder
    if (-not (@($own) | Where-Object { $_ -ne 'models-own.txt' })) { return '' }
    $to = Join-Path (Join-Path $Backups (Get-BackupName)) (Get-Date -Format 'yyyy-MM-dd HHmmss')
    try {
        foreach ($f in $own) {
            $t = Join-Path $to $f
            New-Item -ItemType Directory -Force (Split-Path $t) | Out-Null
            Copy-Item -LiteralPath (Join-Path $folder $f) -Destination $t
            if ((Get-Sha (Join-Path $folder $f)) -ne (Get-Sha $t)) { throw "$f" }
        }
    } catch { Say "  your homes, cars and outfits could not be copied to $to ($($_.Exception.Message))" 'Yellow'; return '' }
    $to
}

if ($Uninstall) {
    $where = @((Join-Path $top 'mods'), (Join-Path $Runner 'plugins') | Where-Object { (Test-Path -LiteralPath (Join-Path $_ 'ViceLiving')) -or (Test-Path -LiteralPath (Join-Path $_ 'ViceLiving.asi')) })
    if (-not $where.Count) { Stop-With "Vice Living isn't in $Runner." }
    if ($asks -and (Read-Host "Take Vice Living out of $Runner ? Your homes, cars and outfits are kept. Type Y") -notmatch '^\s*y') { Say 'Nothing changed.'; Wait-Close; exit 0 }
    foreach ($m in $where) {
        $folder = Join-Path $m 'ViceLiving'
        $own = Get-Own $folder
        $saved = Backup-Own $folder
        if ((@($own) | Where-Object { $_ -ne 'models-own.txt' }) -and -not $saved) { Stop-With "Your homes, cars and outfits couldn't be copied to $Backups, so nothing was taken out." }
        foreach ($f in 'ViceLiving.asi', 'ViceLiving.asi.off') { $x = Join-Path $m $f; if (Test-Path -LiteralPath $x) { Remove-Item -LiteralPath $x -Force } }
        $keep = @{}; foreach ($f in $own) { $keep[$f] = 1 }
        if (Test-Path -LiteralPath $folder) {
            foreach ($f in Get-ChildItem -LiteralPath $folder -Recurse -File) { if (-not $keep[$f.FullName.Substring($folder.Length + 1)]) { Remove-Item -LiteralPath $f.FullName -Force } }
            Get-ChildItem -LiteralPath $folder -Recurse -Directory | Sort-Object { $_.FullName.Length } -Descending | Where-Object { -not (Get-ChildItem -LiteralPath $_.FullName -Force) } | ForEach-Object { Remove-Item -LiteralPath $_.FullName -Force }
            if (-not (Get-ChildItem -LiteralPath $folder -Force)) { Remove-Item -LiteralPath $folder -Force }
        }
        if ($saved) { Say "  yours stays in $folder" 'Green'; Say "  and a copy is in $saved" 'Green' }
    }
    foreach ($f in 'plugins\ViceLivingLink.asi', 'scripts\vice_living_phone.luau', 'scripts\vl_map_homes.png') { $x = Join-Path $Runner $f; if (Test-Path -LiteralPath $x) { Remove-Item -LiteralPath $x -Force } }
    # the pages it drew last and the icons it made for the phone (v1.22)
    $drawn = Join-Path $Runner 'scripts\vice_living'
    if (Test-Path -LiteralPath $drawn) { Remove-Item -LiteralPath $drawn -Recurse -Force }
    $laFile = Join-Path $Runner 'scripts\leonida_account.luau'
    if (Test-Path -LiteralPath $laFile) {  # our lines go; anything Leonida Account changed since stays
        $la = [IO.File]::ReadAllText($laFile)
        $clean = [regex]::Replace($la, '(?s)-- \[vice-living-link[^\r\n]*.*?-- \[/vice-living-link\][^\r\n]*\r?\n', '')
        if ($clean -ne $la) {
            $clean = [regex]::Replace($clean, '(?m)^    linkTick\(\)\r?\n', '')
            $clean = [regex]::Replace($clean, '(?m)^                elseif kind == "[PI]" then "Vice Living [-+]" \.\. a\r?\n', '')
            [IO.File]::WriteAllText($laFile, $clean)
            Say '  the bank link is out of Leonida Account'
        }
    }
    Say 'Vice Living is taken out. Install it again whenever you like: everything you own will be there.' 'Green'
    if ($where | Where-Object { Test-Path -LiteralPath (Join-Path $_ 'CharacterCreator.asi') }) {
        Say '  The Character Creator stays. Before you delete that one too: open its menu (End), choose Before You Take The Mod Out,' 'Yellow'
        Say '  and save the game. A face it put on is only there while it is, and the save would open without one.' 'Yellow'
    }
    Wait-Close; exit 0
}
$saved = ''
foreach ($m in (Join-Path $top 'mods'), (Join-Path $Runner 'plugins')) { $b = Backup-Own (Join-Path $m 'ViceLiving'); if ($b) { $saved = $b } }
if ($saved) { Say "  a copy of your homes, cars and outfits is in $saved" }

# ---- the mod and its data ----
$copied = 0; $bad = @(); $placed = New-Object System.Collections.Generic.List[string]
function Copy-Checked($src, $dst) {
    New-Item -ItemType Directory -Force (Split-Path $dst -Parent) | Out-Null
    Copy-Item -LiteralPath $src -Destination $dst -Force
    if ((Get-Sha $src) -ne (Get-Sha $dst)) { $script:bad += $dst } else { $script:copied++ }
    $script:placed.Add($dst)
}
Say "Installing Vice Living into $mods" 'Cyan'
Copy-Checked (Join-Path $here 'mods\ViceLiving.asi') (Join-Path $mods 'ViceLiving.asi')
$dataTo = Join-Path $mods 'ViceLiving'
$all = @(Get-ChildItem -LiteralPath $data -Recurse -File)
$photos = @($all | Where-Object { $_.Extension -in '.jpg', '.png' })
foreach ($f in $all) {
    if ($f.Name -eq 'models-own.txt' -and (Test-Path -LiteralPath (Join-Path $dataTo 'models-own.txt'))) { continue }   # yours to fill in
    if ($f.Extension -notin '.jpg', '.png') { Copy-Checked $f.FullName (Join-Path $dataTo $f.FullName.Substring($data.Length + 1)) }
}
# The phone's thousands of photos go over in one go and their sizes are compared (a checksum each took three minutes)
Say "  $($photos.Count) photos for the phone, a moment..."
try { & robocopy.exe $data $dataTo *.jpg *.png /S /MT:16 /R:2 /W:1 /NFL /NDL /NJH /NJS /NP | Out-Null } catch { }
$there = @{}
foreach ($f in Get-ChildItem -LiteralPath $dataTo -Recurse -File) { $there[$f.FullName.Substring($dataTo.Length + 1)] = $f.Length }
foreach ($f in $photos) {
    $rel = $f.FullName.Substring($data.Length + 1)
    if ($there[$rel] -eq $f.Length) { $copied++; $placed.Add((Join-Path $dataTo $rel)) } else { Copy-Checked $f.FullName (Join-Path $dataTo $rel) }
}
$global:LASTEXITCODE = 0   # robocopy's own numbers aren't errors
Say "  $copied files copied and checked"
# A copy in the other folder would load twice (VISE's bridge loads plugins\ beside a ViceHook in mods\): it's turned off,
# and your homes, cars and outfits there come along when this folder doesn't have them yet.
$other = if ($Into -eq 'mods') { Join-Path $Runner 'plugins' } else { Join-Path $top 'mods' }
if (Test-Path -LiteralPath (Join-Path $other 'ViceLiving.asi')) {
    Move-Item -Force -LiteralPath (Join-Path $other 'ViceLiving.asi') -Destination (Join-Path $other 'ViceLiving.asi.off')
    $kept = 0
    $oldData = Join-Path $other 'ViceLiving'
    foreach ($f in Get-ChildItem -LiteralPath $oldData -Recurse -File -EA SilentlyContinue) {  # (your own clothes packs are in folders of their own)
        $rel = $f.FullName.Substring($oldData.Length).TrimStart('\')
        if ($rel -like 'phone\*') { continue }  # the phone's own pages came with the new copy
        $to = Join-Path (Join-Path $mods 'ViceLiving') $rel
        if ((Test-Path -LiteralPath (Join-Path $data $rel)) -or (Test-Path -LiteralPath $to)) { continue }
        New-Item -ItemType Directory -Force (Split-Path $to) | Out-Null
        Copy-Item -LiteralPath $f.FullName -Destination $to; $kept++
    }
    Say "  the old copy in $other is turned off (ViceLiving.asi.off); $kept file(s) of yours brought over" 'Yellow'
}

if (-not (@(Get-Own $dataTo) | Where-Object { $_ -ne 'models-own.txt' })) {  # nothing of yours here: another game folder's copy?
    $last = Get-ChildItem -LiteralPath $Backups -Directory -EA SilentlyContinue | ForEach-Object { Get-ChildItem -LiteralPath $_.FullName -Directory -EA SilentlyContinue } |
        Where-Object { Test-Path -LiteralPath (Join-Path $_.FullName 'homes.ini') } | Sort-Object { (Get-Item -LiteralPath (Join-Path $_.FullName 'homes.ini')).LastWriteTime } | Select-Object -Last 1
    if ($last -and ($asks -or $Restore)) {
        $day = (Get-Item -LiteralPath (Join-Path $last.FullName 'homes.ini')).LastWriteTime.ToString('d MMMM')
        $from = $last.Parent.Name -replace '-[0-9a-f]{4}$', ''
        Say "This game folder has no homes or cars yet, but there's a copy of yours from $day (from the folder $from)." 'Cyan'
        Say 'They fit the story save you had then: bring them along if you play on with that save.'
        if ($Restore -or (Read-Host 'Type Y to bring them along, or press Enter to start fresh') -match '^\s*y') {
            foreach ($f in Get-ChildItem -LiteralPath $last.FullName -Recurse -File) { Copy-Checked $f.FullName (Join-Path $dataTo $f.FullName.Substring($last.FullName.Length + 1)) }
            Say '  your homes, cars and outfits are here now' 'Green'
        }
    }
}

# ---- the phone apps (v1.16: Vice Living's own phone, on VISE) ----
# The pages, photos and the phone host (ViceLivingPhone.exe) came with the ViceLiving folder above. VISE runs the rest:
# plugins\ViceLivingLink.asi starts the host, scripts\vice_living_phone.luau puts the apps on the phone.
$vise = Test-Path -LiteralPath (Join-Path $Runner 'vise_core.dll')
if ($NoApps) { Say 'Phone apps skipped (-NoApps).' 'Yellow' }
elseif (-not $vise) {
    $todo += "No VISE in $(if ($top -ne $Runner) { 'bin\' } else { 'this folder' }) (vise_core.dll), so the phone apps can't show, and that's where you buy everything. Install VISE 0.6 or newer, then run this installer again."
} else {
    Copy-Checked (Join-Path $here 'plugins\ViceLivingLink.asi') (Join-Path $Runner 'plugins\ViceLivingLink.asi')
    Copy-Checked (Join-Path $here 'scripts\vl_map_homes.png') (Join-Path $Runner 'scripts\vl_map_homes.png')
    Copy-Checked (Join-Path $here 'scripts\vice_living_phone.luau') (Join-Path $Runner 'scripts\vice_living_phone.luau')
    $n = (Get-ChildItem -LiteralPath (Join-Path $mods 'ViceLiving\phone') -Recurse -File -Include *.jpg -EA SilentlyContinue).Count
    Say "  phone apps: Real Estate, Cars, Furniture, Businesses, Rearrange House, Boutique, Pets ($n photos)" 'Green'
    # What the apps need: VISE 0.6, its script plugin, and Microsoft's WebView2 (part of Windows 11; some Windows 10 PCs lack it)
    try { $viseVersion = [string](Get-Content -LiteralPath (Join-Path $Runner 'vise-bundle.json') -Raw -EA Stop | ConvertFrom-Json).version } catch { $viseVersion = '' }
    $v = $null
    if ([version]::TryParse(($viseVersion -replace '[^0-9.].*$', ''), [ref]$v) -and $v -lt [version]'0.6') { $todo += "This VISE is $viseVersion; the phone apps need 0.6 or newer. Update VISE, then run this installer again." }
    if (-not (Test-Path -LiteralPath (Join-Path $Runner 'plugins\vise-luau.asi'))) { $todo += "VISE's script plugin (plugins\vise-luau.asi) is missing, so the apps can't show on the phone. Put VISE's own plugins folder back (reinstall VISE)." }
    if (-not (Test-Path -LiteralPath (Join-Path $Runner 'scripts\lib\ui_kit_draw.luau'))) { $todo += "VISE's script library (scripts\lib) is missing, so the apps can't show on the phone. Copy the whole scripts folder from VISE's download into your game folder, then run this installer again." }
    $guid = '{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}'
    $webview = @("HKLM:\SOFTWARE\WOW6432Node\Microsoft\EdgeUpdate\Clients\$guid", "HKLM:\SOFTWARE\Microsoft\EdgeUpdate\Clients\$guid", "HKCU:\Software\Microsoft\EdgeUpdate\Clients\$guid") |
        ForEach-Object { (Get-ItemProperty $_ -EA SilentlyContinue).pv } | Where-Object { $_ -and $_ -ne '0.0.0.0' } | Select-Object -First 1
    # VISE runs at most max_scripts scripts (32 unless vise.ini says otherwise, 64 at the most) and none of them when the
    # folder holds more: the apps then never show. Room for them is made in vise.ini, the old file kept beside it.
    $luau = @(Get-ChildItem -LiteralPath (Join-Path $Runner 'scripts') -File -Filter '*.luau' -EA SilentlyContinue).Count
    $iniFile = Join-Path $Runner 'vise.ini'
    $ini = if (Test-Path -LiteralPath $iniFile) { [IO.File]::ReadAllText($iniFile) } else { '' }
    $row = [regex]::Match($ini, '(?m)^[ \t]*max_scripts[ \t]*=[ \t]*(\d+)')
    $most = if ($row.Success) { [int]$row.Groups[1].Value } else { 32 }
    if ($luau -gt 64) { $todo += "There are $luau scripts in the scripts folder and VISE runs 64 at most (with more it runs none of them). Take some out, then run this installer again." }
    elseif ($luau -gt $most) {
        if ($ini) { Copy-Item -LiteralPath $iniFile -Destination "$iniFile.before-vice-living" -Force }
        $ini = if ($row.Success) { $ini.Remove($row.Groups[1].Index, $row.Groups[1].Length).Insert($row.Groups[1].Index, '64') }
               elseif ($ini -match '(?m)^[ \t]*\[luau\]') { [regex]::Replace($ini, '(?m)^[ \t]*\[luau\][^\r\n]*', { param($m) $m.Value + "`r`nmax_scripts = 64" }) }
               else { $(if ($ini) { $ini.TrimEnd() + "`r`n`r`n" } else { '' }) + "[luau]`r`nmax_scripts = 64`r`n" }
        [IO.File]::WriteAllText($iniFile, $ini)
        Say "  VISE's limit on scripts raised from $most to 64 in vise.ini: you have $luau, and it runs none when there are too many" 'Green'
    }
    if (-not $webview) { $todo += "Microsoft's WebView2 Runtime isn't on this PC, and the phone apps are drawn with it. Get the Evergreen Bootstrapper from https://developer.microsoft.com/microsoft-edge/webview2/ and run it." }
}

# ---- what older versions (v1.8 to v1.15.1) left in phone-kit ----
# They copied the apps into scripts\phone_kit\apps\living-* and changed two of phone-kit's files, keeping the old ones as
# *.before-vice-living. The apps go (they'd show twice), and phone-kit's files are put back as their author made them when
# they still hold our changes. Nothing else of phone-kit's is touched: phone-kit and its own apps keep working.
$kit = Join-Path $Runner 'scripts\phone_kit'
if (Test-Path -LiteralPath $kit) {
    $gone = 0
    foreach ($d in Get-ChildItem -LiteralPath (Join-Path $kit 'apps') -Directory -Filter 'living-*' -EA SilentlyContinue) { Remove-Item -LiteralPath $d.FullName -Recurse -Force; $gone++ }
    foreach ($d in @((Join-Path $kit 'vice-living'), (Join-Path $kit 'old-vice-living'))) { if (Test-Path -LiteralPath $d) { Remove-Item -LiteralPath $d -Recurse -Force; $gone++ } }
    $back = 0
    foreach ($f in @(@((Join-Path $Runner 'scripts\phone_kit_runtime.luau'), @('opened_at < 8.0', 'close("another app"); drop_frames()', 'okR, downR', 'local vlK =')),
                     @((Join-Path $kit 'sdk\phone-kit.js'), @('Vice Living: one key')))) {
        $file = $f[0]; $old = "$file.before-vice-living"
        if (-not (Test-Path -LiteralPath $old) -or -not (Test-Path -LiteralPath $file)) { continue }
        $text = [IO.File]::ReadAllText($file)
        if (@($f[1] | Where-Object { $text.Contains($_) }).Count) { Copy-Item -LiteralPath $old -Destination $file -Force; Remove-Item -LiteralPath $old; $back++ }
    }
    if ($gone -or $back) { Say "  older Vice Living apps taken out of phone-kit ($gone folder(s)); $back phone-kit file(s) put back as they were" 'Green' }
}

# ---- the Leonida Account link (v1.13): pay from that bank mod's account, and income BuckMe can't hold goes into it ----
# ViceLivingLink.asi is a small VISE plugin (VISE 0.5.0+) carrying Vice Living's messages over VISE's event bus. The bank's
# side is a block added to Leonida Account's script (MIT, wnonymoux-rgb/leonida-account), its old file kept as
# leonida_account.luau.before-vice-living. -NoBankLink leaves both out.
if (-not $NoBankLink -and (Test-Path -LiteralPath (Join-Path $Runner 'vise_core.dll'))) {
    Copy-Checked (Join-Path $here 'plugins\ViceLivingLink.asi') (Join-Path $Runner 'plugins\ViceLivingLink.asi')
    $laFile = Join-Path $Runner 'scripts\leonida_account.luau'
    if (-not (Test-Path -LiteralPath $laFile)) { Say '  bank link: installed; Leonida Account not found (it works with it once that mod is in)' }
    else {
        $la = [IO.File]::ReadAllText($laFile)
        $eol = if ($la.Contains("`r`n")) { "`r`n" } else { "`n" }
        $block = ([IO.File]::ReadAllText((Join-Path $here 'link\leonida_account_link.luau')) -replace "`r?`n", $eol).TrimEnd() + $eol
        $old = [regex]::Match($la, '(?s)-- \[vice-living-link[^\r\n]*.*?-- \[/vice-living-link\][^\r\n]*\r?\n')
        $tickAt = [regex]::Matches($la, [regex]::Escape('vise.on_tick(function(_dt: number)'))
        $menuAt = [regex]::Matches($la, '(?m)^    menuTick\(\)\r?$')
        $histAt = [regex]::Matches($la, '(?m)^                else a\r?$')
        # A block already there is replaced only when it is one Vice Living shipped, word for word: one Leonida Account's author
        # took into their own script and changed since stays as they made it. Likewise a script that answers the requests
        # without our block (their own version of it) is left alone. $shipped: SHA-256 of every earlier block, line ends
        # and trailing spaces ignored; add the old one's here when link\leonida_account_link.luau changes.
        $shipped = @()
        function Get-BlockHash($t) {
            $n = (($t -replace "`r", '') -split "`n" | ForEach-Object { $_.TrimEnd() }) -join "`n"
            $sha = [Security.Cryptography.SHA256]::Create()
            -join ($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($n.Trim())) | ForEach-Object { $_.ToString('x2') })
        }
        if ($old.Success) {
            $oldHash = Get-BlockHash $old.Value
            if ($oldHash -eq (Get-BlockHash $block)) { Say '  bank link: already in Leonida Account' }
            elseif ($shipped -contains $oldHash) { $la = $la.Remove($old.Index, $old.Length).Insert($old.Index, $block); [IO.File]::WriteAllText($laFile, $la); Say '  bank link: Leonida Account updated' 'Green' }
            else { Say "  bank link: Leonida Account has its own version of the link block, left as it is" }
        } elseif ($la.Contains('leonida_account.request')) {
            Say '  bank link: Leonida Account answers Vice Living by itself, left as it is'
        } elseif ($tickAt.Count -eq 1 -and $menuAt.Count -eq 1 -and $histAt.Count -eq 1) {
            $bak = "$laFile.before-vice-living"
            if (-not (Test-Path -LiteralPath $bak)) { Copy-Item -LiteralPath $laFile -Destination $bak }
            # from the end back (menuTick, the tick, the history), so the earlier places don't move
            $la = $la.Insert($menuAt[0].Index + $menuAt[0].Value.TrimEnd("`r").Length, $eol + '    linkTick()')
            $la = $la.Insert($tickAt[0].Index, $block)
            $la = $la.Insert($histAt[0].Index, '                elseif kind == "P" then "Vice Living -" .. a' + $eol + '                elseif kind == "I" then "Vice Living +" .. a' + $eol)
            [IO.File]::WriteAllText($laFile, $la)
            Say '  bank link: added to Leonida Account; the old file is kept beside it' 'Green'
        } else { Say '  bank link: a Leonida Account version this is not for, left as it is (Vice Living works without it)' 'Yellow' }
    }
}

if ($bad.Count) { Stop-With ("These files didn't copy right (disk full, or the game still open?):`n  " + ($bad -join "`n  ")) }

# ---- the last look: is everything still there? (an antivirus takes a file away a moment after it's copied) ----
if (-not $env:VL_NO_PAUSE) { Start-Sleep -Seconds 2 }
$lost = @($placed | Sort-Object -Unique | Where-Object { -not (Test-Path -LiteralPath $_) })
if ($lost.Count) { $todo += "Your antivirus took away: " + (($lost | ForEach-Object { Split-Path $_ -Leaf }) -join ', ') + ". Allow it in the antivirus's history (Windows Security > Protection history), then run this installer again." }
$launcher = Join-Path $Runner 'launcher-config.json'
$note = if ($Into -eq 'mods' -and $hookInMods -and (Test-Path -LiteralPath $launcher)) { 'In the VODKA launcher, "Native mods" must be on: it loads the mods folder.' } else { '' }

# install-report.txt: what a bug report needs, with no names of folders above the game's own
$modsOut = if ($Into -eq 'mods') { 'mods\' } else { 'plugins\' }
$report = @("Vice Living install report, $(Get-Date -Format 'yyyy-MM-dd HH:mm')",
    "game folder: $(if ((Split-Path $Runner -Leaf) -eq 'bin') { (Split-Path (Split-Path $Runner -Parent) -Leaf) + '\bin' } else { Split-Path $Runner -Leaf }); installed into: $modsOut",
    "ViceLiving.asi: $((Get-Sha (Join-Path $here 'mods\ViceLiving.asi')).Substring(0, 16))",
    "ViceHook in mods: $hookInMods; VISE's own ViceHook: $viseBridge; VISE: $(if ($vise) { if ($viseVersion) { $viseVersion } else { 'yes' } } else { 'no' }); WebView2: $(if ($webview) { $webview } elseif ($vise) { 'missing' } else { 'not checked' })",
    "Vice Living: $version; runner: $runnerIs; notes: $(if ($notes.Count) { $notes.Count } else { 'none' })",
    "Windows: $([Environment]::OSVersion.Version)",
    "mods: $((Get-ChildItem -LiteralPath (Join-Path $top 'mods') -File -EA SilentlyContinue | Where-Object Extension -in '.asi', '.dll' | ForEach-Object Name) -join ', ')",
    "plugins: $((Get-ChildItem -LiteralPath (Join-Path $Runner 'plugins') -File -EA SilentlyContinue | Where-Object Extension -in '.asi', '.dll' | ForEach-Object Name) -join ', ')",
    "scripts: $((Get-ChildItem -LiteralPath (Join-Path $Runner 'scripts') -File -EA SilentlyContinue | Where-Object Extension -in '.luau', '.lua' | ForEach-Object Name) -join ', ')",
    "to do: $(if ($todo.Count) { $todo -join ' | ' } else { 'nothing' })")
$reportFile = Join-Path $mods 'ViceLiving\install-report.txt'
[IO.File]::WriteAllLines($reportFile, [string[]]$report)

if ($todo.Count) {
    Say ''
    Say "The files are in, but Vice Living WON'T WORK YET:" 'Red'
    $k = 0
    foreach ($t in $todo) { $k++; Say "  $k. $t" 'Yellow' }
    Say "Still stuck? Post $reportFile in an issue: https://github.com/pictoe/vice-living/issues"
    Wait-Close
    exit 2
}
Say 'Done. Start the game and open the phone (D-pad up or the Up arrow). The apps are on its last home page: press Down past the last row (with an older VISE, behind the Next Page tile).' 'Green'
if ($note) { Say $note 'Green' }
foreach ($t in $notes) { Say "Good to know: $t" 'Yellow' }
Say "Something wrong in game? Post $reportFile in an issue: https://github.com/pictoe/vice-living/issues"
Wait-Close
