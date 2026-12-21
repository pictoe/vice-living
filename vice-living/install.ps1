# Vice Living installer: copies the mod into a runner folder (VODKA, Larp, LarpCity...) and puts the seven apps on the phone.
#   powershell -ExecutionPolicy Bypass -File install.ps1 -Runner "C:\Games\vodka-win64"
# or drag the runner folder (the one holding mods\) onto Install.cmd. Nothing of yours is touched: your homes, cars,
# furniture, garages and outfits live in files the release doesn't have (homes.ini, garage.txt, garages.ini, wardrobe.ini...), so they stay.
param([string]$Runner, [switch]$NoApps, [switch]$NoPhoneKitFix, [switch]$NoBankLink, [ValidateSet('', 'mods', 'plugins')][string]$Into = '')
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
    Say "  Everything works there (tested with VISE 0.8.0). ViceHook 0.14.2 in mods\ (its install.bat) works too." 'Yellow'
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

# ---- the phone apps (VISE + phone-kit) ----
$kit = Join-Path $Runner 'scripts\phone_kit'
if ($NoApps) { Say 'Phone apps skipped (-NoApps).' 'Yellow' }
elseif (-not (Test-Path $kit)) {
    Say "No scripts\phone_kit in $Runner, so the phone apps weren't installed. Install VISE 0.5.2+ and phone-kit 0.3.0, then run this again." 'Yellow'
} else {
    $runnerName = Split-Path $Runner -Leaf      # phone-kit's {mods} is the folder above VISE's
    $tpl = Join-Path $here 'phone-apps\template'
    $phone = Join-Path $mods 'ViceLiving\phone'
    $files = [ordered]@{}
    foreach ($k in @(@('catalog', 'catalog.json', 'read'), @('requests', 'requests.txt', 'append'), @('results', 'results.json', 'read'), @('clothes', 'clothes.json', 'read'), @('pets', 'pets.json', 'read'))) {
        $files[$k[0]] = [ordered]@{ paths = @("{mods}/$runnerName/$Into/ViceLiving/phone/$($k[1])"); access = $k[2] }
    }
    $apps = @(@('realestate', 'Real Estate', 'green', 'homes', 'realestate.png'), @('cars', 'Cars', 'red', 'cars', 'cars.png'),
              @('furniture', 'Furniture', 'orange', 'furniture', 'furniture.png'), @('biz', 'Businesses', 'violet', 'biz', 'businesses.png'),
              @('rearrange', 'Rearrange House', 'blue', 'none', 'rearrange.png'), @('boutique', 'Boutique', 'rose', 'clothes', 'boutique.png'),
              @('pets', 'Pets', 'yellow', 'pets', 'pets.png'))
    foreach ($a in $apps) {
        $out = Join-Path $kit "apps\living-$($a[0])"
        New-Item -ItemType Directory -Force (Join-Path $out 'photos') | Out-Null
        $html = (Get-Content (Join-Path $tpl 'index.html') -Raw -Encoding UTF8).Replace('__ID__', $a[0]).Replace('__TITLE__', $a[1]).Replace('__THEME__', $a[2])
        [IO.File]::WriteAllText((Join-Path $out 'index.html'), $html)
        foreach ($f in 'app.js', 'app.css') { Copy-Checked (Join-Path $tpl $f) (Join-Path $out $f) }
        $icon = Join-Path $phone "icons\$($a[4])"
        if (Test-Path $icon) { Copy-Checked $icon (Join-Path $out 'icon.png') }
        $json = [ordered]@{ label = $a[1]; entry = 'index.html'; icon = 'icon.png'; files = $files } | ConvertTo-Json -Depth 5
        [IO.File]::WriteAllText((Join-Path $out 'app.json'), $json)
        $n = 0
        $src = Join-Path $phone $a[3]
        if (Test-Path $src) {
            foreach ($p in Get-ChildItem $src -Filter *.jpg) { Copy-Item $p.FullName (Join-Path $out "photos\$($p.Name)") -Force; $n++ }
        }
        Say ("  phone app {0,-16} {1} photos" -f $a[1], $n)
    }
}

# ---- phone-kit 0.3.0 fixes (issue #1): the phone froze after switching apps, and a slow first frame closed the app ----
# phone-kit is Apache-2.0 (dazacode/phone-kit). Only the exact 0.3.0 lines are changed, and a copy of the file is kept
# as phone_kit_runtime.luau.before-vice-living. -NoPhoneKitFix leaves it alone.
$rtFile = Join-Path $Runner 'scripts\phone_kit_runtime.luau'
if (-not $NoApps -and -not $NoPhoneKitFix -and (Test-Path $rtFile)) {
    $rt = [IO.File]::ReadAllText($rtFile)
    $fixes = @(
        # switching apps: the old app's frames were never let go (closing was cleared straight away), until the game ran out
        @('if open_app then close("another app") end', 'if open_app then close("another app"); drop_frames() end'),
        # the handset gets 8 s to reach the hand instead of 1.5 s (a busy frame could close the app with an error)
        @('if not rt.id and vise.time.clock() - opened_at < 1.5 then return end', 'if not rt.id and vise.time.clock() - opened_at < 8.0 then return end'),
        # keyboard: R is the phone's Back (its own hint says EXIT R), but only a pad's B reached an app; Esc did too, with the
        # pause menu over it. R now goes back a page, and leaves the app on its first page (2026-12-19)
        @('for i, p in PAD do', 'local okR, downR = pcall(vise.input.just_pressed, "R"); if okR and downR then to_host({ t = "pad", b = "b" }) end; for i, p in PAD do'),
        # keyboard (issue #6, v1.15): the arrows and Enter reach an app through phone-kit's plugin, which can miss them
        # (only R worked for one player); they also come through VISE's input now, as R does. phone-kit.js (below) keeps a
        # key that comes both ways from counting twice.
        @('local okR, downR = pcall(vise.input.just_pressed, "R");', 'for _, k in { { "UP", "up" }, { "DOWN", "down" }, { "LEFT", "left" }, { "RIGHT", "right" }, { "RETURN", "a" } } do local okK, downK = pcall(vise.input.just_pressed, k[1]); if okK and downK then to_host({ t = "pad", b = k[2], kb = true }) end end; local okR, downR = pcall(vise.input.just_pressed, "R");'),
        # keyboard (v1.15.1): VISE 0.9.5 also turns the arrows, Enter and R into pad presses (R into B), up to a frame later,
        # so a key came twice and moved two rows or went back two pages. The pad's copy is skipped while that key is held.
        @('			to_host({ t = "pad", b = p[2] })', '			local vlK = ({ DPAD_UP = "UP", DPAD_DOWN = "DOWN", DPAD_LEFT = "LEFT", DPAD_RIGHT = "RIGHT", A = "RETURN", B = "R" })[p[1]]; local okV, kbV = false, false; if vlK then okV, kbV = pcall(vise.input.is_down, vlK) end; if not (okV and kbV) then to_host({ t = "pad", b = p[2] }) end'))
    $done = 0; $had = 0
    foreach ($f in $fixes) {
        if ($rt.Contains($f[1])) { $had++ }
        elseif (([regex]::Matches($rt, [regex]::Escape($f[0]))).Count -eq 1) { $rt = $rt.Replace($f[0], $f[1]); $done++ }
    }
    if ($done) {
        $bak = "$rtFile.before-vice-living"
        if (-not (Test-Path $bak)) { Copy-Item $rtFile $bak }
        [IO.File]::WriteAllText($rtFile, $rt)
        Say "  phone-kit: $done fix(es) applied (app switching, slow first frame, R as Back, arrows and Enter); the old file is kept beside it" 'Green'
    } elseif ($had -eq $fixes.Count) { Say '  phone-kit: fixes already in' }
    else { Say '  phone-kit: a version these fixes are not for, left as it is' 'Yellow' }
    # The same key from phone-kit's plugin and from VISE's input within 150 ms counts once (issue #6, v1.15)
    $sdkFile = Join-Path $Runner 'scripts\phone_kit\sdk\phone-kit.js'
    if (Test-Path $sdkFile) {
        $js = [IO.File]::ReadAllText($sdkFile)
        $jsFixes = @(
            @("  function key(vk, ch) {", "  const vlKeyAt = {}, vlPadAt = {}; // Vice Living: one key, two ways in, counted once`n  function key(vk, ch) {`n    { const d = { 37: 'left', 38: 'up', 39: 'right', 40: 'down', 13: 'a' }[vk]; if (d) { const t = Date.now(); if (!typing() && t - (vlPadAt[d] || 0) < 150) return; vlKeyAt[d] = t; } }"),
            @("        const b = m.b;", "        const b = m.b;`n        { const t = Date.now(); if (t - (vlKeyAt[b] || 0) < 150) return; vlPadAt[b] = t; }"))
        $jd = 0; $jh = 0
        foreach ($f in $jsFixes) {
            if ($js.Contains($f[1])) { $jh++ }
            elseif (([regex]::Matches($js, [regex]::Escape($f[0]))).Count -eq 1) { $js = $js.Replace($f[0], $f[1]); $jd++ }
        }
        if ($jd) {
            $bak = "$sdkFile.before-vice-living"
            if (-not (Test-Path $bak)) { Copy-Item $sdkFile $bak }
            [IO.File]::WriteAllText($sdkFile, $js)
            Say "  phone-kit: keys counted once ($jd change(s)); the old file is kept beside it" 'Green'
        } elseif ($jh -ne $jsFixes.Count) { Say "  phone-kit: its app script isn't the one this change is for, left as it is" 'Yellow' }
    }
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
Say 'Done. Start the game and open the phone (D-pad up): the apps are behind its Next Page tile (with VISE 0.9.5 or newer, press Down for the next page).' 'Green'
if ($Host.Name -eq 'ConsoleHost' -and -not $env:VL_NO_PAUSE) { Read-Host 'Press Enter to close' | Out-Null }
