"""Vice Living's phone (v1.16) -> a game folder, for development: the pages (phone-apps\\app, phone-apps\\sdk) and the
phone host go into <ViceLiving>\\phone\\, the runtime into scripts\\, the plugin into plugins\\. The release's Install.cmd
does the same from the zip. Older installs' phone-kit apps (scripts\\phone_kit\\apps\\living-*) are taken out.
python install.py <game folder> [mods|plugins]   (plugins: VISE's own ViceHook bridge runs Vice Living from there)
The game must be closed (the plugin and the host are in use while it runs)."""
import os, shutil, sys
HERE = os.path.dirname(os.path.abspath(__file__))
VL = os.path.dirname(HERE)
if len(sys.argv) < 2: sys.exit(__doc__)
GAME = sys.argv[1]


def _into():  # where ViceLiving.asi and its folder are: as install.ps1 picks it
    if len(sys.argv) > 2: return sys.argv[2]
    mods = os.path.join(GAME, 'mods')
    hook = os.path.isdir(mods) and any(f.lower().startswith('vicehook') and f.lower().endswith('.dll') for f in os.listdir(mods))
    bridge = os.path.exists(os.path.join(GAME, 'vise_core.dll')) and os.path.exists(os.path.join(GAME, 'ViceHook.dll'))
    return 'plugins' if bridge and not hook else 'mods'


INTO = _into()
PHONE = os.path.join(GAME, INTO, 'ViceLiving', 'phone')
os.makedirs(PHONE, exist_ok=True)
for part in ('app', 'sdk'):
    dst = os.path.join(PHONE, part)
    if os.path.isdir(dst): shutil.rmtree(dst)
    shutil.copytree(os.path.join(HERE, part), dst, ignore=shutil.ignore_patterns('__pycache__'))
shutil.copyfile(os.path.join(VL, 'vl-phone', 'host', 'target', 'release', 'ViceLivingPhone.exe'), os.path.join(PHONE, 'ViceLivingPhone.exe'))
shutil.copyfile(os.path.join(VL, 'vl-phone', 'vice_living_phone.luau'), os.path.join(GAME, 'scripts', 'vice_living_phone.luau'))
for where in (os.path.join(GAME, 'scripts'), PHONE):  # the picture of the map's own section
    shutil.copyfile(os.path.join(VL, 'vl-phone', 'vl_map_homes.png'), os.path.join(where, 'vl_map_homes.png'))
shutil.copyfile(os.path.join(VL, 'build', 'ViceLivingLink.asi'), os.path.join(GAME, 'plugins', 'ViceLivingLink.asi'))
shutil.copyfile(os.path.join(VL, 'vl-phone', 'vice_living_phone.luau'), os.path.join(PHONE, 'vice_living_phone.luau'))
shutil.copyfile(os.path.join(VL, 'build', 'ViceLivingLink.asi'), os.path.join(PHONE, 'ViceLivingLink.asi'))
kit = os.path.join(GAME, 'scripts', 'phone_kit')
gone = 0
for root in (os.path.join(kit, 'apps'),):
    for d in (os.listdir(root) if os.path.isdir(root) else []):
        if d.startswith('living-'):
            shutil.rmtree(os.path.join(root, d)); gone += 1
for d in ('vice-living', 'old-vice-living'):
    if os.path.isdir(os.path.join(kit, d)): shutil.rmtree(os.path.join(kit, d)); gone += 1
back = 0
for f, marks in ((os.path.join(GAME, 'scripts', 'phone_kit_runtime.luau'), ('opened_at < 8.0', 'okR, downR', 'local vlK =')),
                 (os.path.join(kit, 'sdk', 'phone-kit.js'), ('Vice Living: one key',))):
    old = f + '.before-vice-living'
    if os.path.exists(old) and os.path.exists(f) and any(m in open(f, encoding='utf8', errors='replace').read() for m in marks):
        shutil.copyfile(old, f); os.remove(old); back += 1
print(f'phone installed into {PHONE}; {gone} old folder(s) taken out of phone-kit, {back} phone-kit file(s) put back')
