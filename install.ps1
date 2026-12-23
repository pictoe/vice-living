# Vice Living installer: copies the mod into a game folder (VODKA, Larp, LarpCity...): ViceLiving.asi and its folder where
# your ViceHook loads .asi files, plugins\ViceLivingLink.asi and scripts\vice_living_phone.luau for the phone apps.
#   powershell -ExecutionPolicy Bypass -File install.ps1 -Runner "C:\Games\vodka-win64"
# or drag the game folder (the one holding mods\) onto Install.cmd. Nothing of yours is touched: your homes, cars,
# furniture, garages and outfits live in files the release doesn't have (homes.ini, garage.txt, garages.ini, wardrobe.ini...), so they stay.
# Since v1.16 the phone apps are Vice Living's own (no phone-kit): this also undoes what older versions did to phone-kit.
param([string]$Runner, [switch]$NoApps, [switch]$NoBankLink, [ValidateSet('', 'mods', 'plugins')][string]$Into = '')
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot

function Say($t, $c = 'Gray') { Write-Host $t -ForegroundColor $c }
function Stop-With($t) { Say $t 'Red'; if ($Host.Name -eq 'ConsoleHost') { Read-Host 'Press Enter to close' | Out-Null }; exit 1 }

if (-not $Runner) { $Runner = Read-Host 'Runner folder (the one with mods\ in it, e.g. C:\Games\vodka-win64)' }
$Runner = $Runner.Trim('"', ' ')
if ((Split-Path $Runner -Leaf) -in @('mods', 'plugins')) { $Runner = Split-Path $Runner -Parent }   # the mods or plugins folder itself was dropped
# Where the mod goes (2026-12-18): ViceHook in mods\ loads the .asi files beside it (VODKA's native mods). With no ViceHook
# there, only VISE's own ViceHook bridge (ViceHook.dll beside vise_core.dll) can run it, and that one loads plugins\.
$hookInMods = [bool](Get-ChildItem (Join-Path $Runner 'mods') -Filter 'ViceHook*.dll' -EA SilentlyContinue)
$viseBridge = (Test-Path (Join-Path $Runner 'vise_core.dll')) -and (Test-Path (Join-Path $Runner 'ViceHook.dll'))
if (-not $Into) { $Into = if ($hookInMods -or -not $viseBridge) { 'mods' } else { 'plugins' } }
$mods = Join-Path $Runner $Into
if ($Into -eq 'mods' -and -not (Test-Path $mods)) { Stop-With "No mods folder in $Runner. Pick the folder that holds mods\ (and ViceHook)." }
if ($Into -eq 'plugins' -and $viseBridge) {
    Say "No ViceHook.dll in mods\, so Vice Living goes in plugins\ for VISE's own ViceHook bridge." 'Yellow'
    Say "  Everything works there (tested with VISE 0.8.0 and 0.9.5). ViceHook 0.14.2 in mods\ (its install.bat) works too." 'Yellow'
}
if ($Into -eq 'plugins' -and -not $viseBridge) { Stop-With "No VISE in $Runner (vise_core.dll and its ViceHook.dll), so nothing would load plugins\ for Vice Living." }
if ($Into -eq 'mods' -and -not $hookInMods) {
    if ($viseBridge) { Say "Warning: no ViceHook.dll in $mods, and VISE's bridge only loads plugins\. Run this again with -Into plugins, or add ViceHook to mods\." 'Yellow' }
    else { Say "Warning: no ViceHook.dll found in $mods. Vice Living needs ViceHook 0.3.2 or newer to load." 'Yellow' }
}
if (Get-Process vodka, larp -EA SilentlyContinue) { Stop-With 'Close the game first, then run this again.' }

# ---- the mod and its data ----
$copied = 0; $bad = @()
function Copy-Checked($src, $dst) {
    New-Item -ItemType Directory -Force (Split-Path $dst -Parent) | Out-Null
    Copy-Item -LiteralPath $src -Destination $dst -Force
    if ((Get-FileHash -LiteralPath $src).Hash -ne (Get-FileHash -LiteralPath $dst).Hash) { $script:bad += $dst } else { $script:copied++ }
}
Say "Installing Vice Living into $mods" 'Cyan'
Copy-Checked (Join-Path $here 'mods\ViceLiving.asi') (Join-Path $mods 'ViceLiving.asi')
$data = Join-Path $here 'mods\ViceLiving'
foreach ($f in Get-ChildItem $data -Recurse -File) {
    Copy-Checked $f.FullName (Join-Path (Join-Path $mods 'ViceLiving') $f.FullName.Substring($data.Length + 1))
}
Say "  $copied files copied and checked"
# A copy in the other folder would load twice (VISE's bridge loads plugins\ beside a ViceHook in mods\): it's turned off,
# and your homes, cars and outfits there come along when this folder doesn't have them yet.
$other = Join-Path $Runner $(if ($Into -eq 'mods') { 'plugins' } else { 'mods' })
if (Test-Path (Join-Path $other 'ViceLiving.asi')) {
    Move-Item -Force (Join-Path $other 'ViceLiving.asi') (Join-Path $other 'ViceLiving.asi.off')
    $kept = 0
    $oldData = Join-Path $other 'ViceLiving'
    foreach ($f in Get-ChildItem $oldData -File -EA SilentlyContinue) {
        $to = Join-Path (Join-Path $mods 'ViceLiving') $f.Name
        if (-not (Test-Path (Join-Path $data $f.Name)) -and -not (Test-Path $to)) { Copy-Item $f.FullName $to; $kept++ }
    }
    Say "  the old copy in $other is turned off (ViceLiving.asi.off); $kept file(s) of yours brought over" 'Yellow'
}

# ---- the phone apps (v1.16: Vice Living's own phone, on VISE) ----
# The pages, photos and the phone host (ViceLivingPhone.exe) came with the ViceLiving folder above. VISE runs the rest:
# plugins\ViceLivingLink.asi starts the host, scripts\vice_living_phone.luau puts the apps on the phone.
$vise = Test-Path (Join-Path $Runner 'vise_core.dll')
if ($NoApps) { Say 'Phone apps skipped (-NoApps).' 'Yellow' }
elseif (-not $vise) {
    Say "No VISE in $Runner (vise_core.dll), so the phone apps can't show: install VISE 0.6 or newer, then run this again." 'Yellow'
    Say '  Everything else (homes, furniture, cars, businesses in the world) works without it.' 'Yellow'
} else {
    Copy-Checked (Join-Path $here 'plugins\ViceLivingLink.asi') (Join-Path $Runner 'plugins\ViceLivingLink.asi')
    Copy-Checked (Join-Path $here 'scripts\vl_map_homes.png') (Join-Path $Runner 'scripts\vl_map_homes.png')
    Copy-Checked (Join-Path $here 'scripts\vice_living_phone.luau') (Join-Path $Runner 'scripts\vice_living_phone.luau')
    $n = (Get-ChildItem (Join-Path $mods 'ViceLiving\phone') -Recurse -File -Include *.jpg -EA SilentlyContinue).Count
    Say "  phone apps: Real Estate, Cars, Furniture, Businesses, Rearrange House, Boutique, Pets ($n photos)" 'Green'
}

# ---- what older versions (v1.8 to v1.15.1) left in phone-kit ----
# They copied the apps into scripts\phone_kit\apps\living-* and changed two of phone-kit's files, keeping the old ones as
# *.before-vice-living. The apps go (they'd show twice), and phone-kit's files are put back as their author made them when
# they still hold our changes. Nothing else of phone-kit's is touched: phone-kit and its own apps keep working.
$kit = Join-Path $Runner 'scripts\phone_kit'
if (Test-Path $kit) {
    $gone = 0
    foreach ($d in Get-ChildItem (Join-Path $kit 'apps') -Directory -Filter 'living-*' -EA SilentlyContinue) { Remove-Item -LiteralPath $d.FullName -Recurse -Force; $gone++ }
    foreach ($d in @((Join-Path $kit 'vice-living'), (Join-Path $kit 'old-vice-living'))) { if (Test-Path $d) { Remove-Item -LiteralPath $d -Recurse -Force; $gone++ } }
    $back = 0
    foreach ($f in @(@((Join-Path $Runner 'scripts\phone_kit_runtime.luau'), @('opened_at < 8.0', 'close("another app"); drop_frames()', 'okR, downR', 'local vlK =')),
                     @((Join-Path $kit 'sdk\phone-kit.js'), @('Vice Living: one key')))) {
        $file = $f[0]; $old = "$file.before-vice-living"
        if (-not (Test-Path $old) -or -not (Test-Path $file)) { continue }
        $text = [IO.File]::ReadAllText($file)
        if (@($f[1] | Where-Object { $text.Contains($_) }).Count) { Copy-Item -LiteralPath $old -Destination $file -Force; Remove-Item -LiteralPath $old; $back++ }
    }
    if ($gone -or $back) { Say "  older Vice Living apps taken out of phone-kit ($gone folder(s)); $back phone-kit file(s) put back as they were" 'Green' }
}

# ---- the Leonida Account link (v1.13): pay from that bank mod's account, and income BuckMe can't hold goes into it ----
# ViceLivingLink.asi is a small VISE plugin (VISE 0.5.0+) carrying Vice Living's messages over VISE's event bus. The bank's
# side is a block added to Leonida Account's script (MIT, wnonymoux-rgb/leonida-account), its old file kept as
# leonida_account.luau.before-vice-living. -NoBankLink leaves both out.
if (-not $NoBankLink -and (Test-Path (Join-Path $Runner 'vise_core.dll'))) {
    Copy-Checked (Join-Path $here 'plugins\ViceLivingLink.asi') (Join-Path $Runner 'plugins\ViceLivingLink.asi')
    $laFile = Join-Path $Runner 'scripts\leonida_account.luau'
    if (-not (Test-Path $laFile)) { Say '  bank link: installed; Leonida Account not found (it works with it once that mod is in)' }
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
            if (-not (Test-Path $bak)) { Copy-Item $laFile $bak }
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
Say 'Done. Start the game and open the phone (D-pad up or the Up arrow). The apps are on its last home page: press Down past the last row (with an older VISE, behind the Next Page tile).' 'Green'
if ($Host.Name -eq 'ConsoleHost' -and -not $env:VL_NO_PAUSE) { Read-Host 'Press Enter to close' | Out-Null }
