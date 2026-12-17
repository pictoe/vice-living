"""Vice Living phone apps -> VISE's scripts\\phone_kit\\apps (the game's own phone, via phone-kit).
Copies the template into five apps and the photos the studio took (ViceLiving\\phone\\<kind>) beside them.
python install.py [VODKA folder]"""
import json, os, shutil, sys
HERE = os.path.dirname(os.path.abspath(__file__))
GAME = sys.argv[1] if len(sys.argv) > 1 else r'C:\GTA6\vodka-win64'
KDATA = os.path.join(GAME, 'mods', 'ViceLiving', 'phone')
APPS = [  # id, label, theme, photos folder, icon
    ('realestate', 'Real Estate', 'green', 'homes', 'realestate.png'),
    ('cars', 'Cars', 'red', 'cars', 'cars.png'),
    ('furniture', 'Furniture', 'orange', 'furniture', 'furniture.png'),
    ('biz', 'Businesses', 'violet', 'biz', 'businesses.png'),
    ('rearrange', 'Rearrange House', 'blue', 'none', 'rearrange.png'),
    ('boutique', 'Boutique', 'rose', 'none', 'boutique.png'),
]
# phone-kit's {mods} is the folder above VISE's, so the runner's own folder name goes in the path (it was fixed as
# vodka-win64 before v1.8.1, which broke the apps for anyone whose runner folder is called something else)
RUNNER = os.path.basename(os.path.normpath(GAME))
files = {k: {'paths': ['{mods}/' + RUNNER + '/mods/ViceLiving/phone/' + f], 'access': a}
         for k, f, a in [('catalog', 'catalog.json', 'read'), ('requests', 'requests.txt', 'append'),
                         ('results', 'results.json', 'read'), ('clothes', 'clothes.json', 'read')]}
tpl = os.path.join(HERE, 'template')
for aid, label, theme, kind, icon in APPS:
    out = os.path.join(GAME, 'scripts', 'phone_kit', 'apps', 'living-' + aid)
    os.makedirs(os.path.join(out, 'photos'), exist_ok=True)
    html = open(os.path.join(tpl, 'index.html'), encoding='utf8').read()
    html = html.replace('__ID__', aid).replace('__TITLE__', label).replace('__THEME__', theme)
    open(os.path.join(out, 'index.html'), 'w', encoding='utf8').write(html)
    for f in ('app.js', 'app.css'):
        shutil.copyfile(os.path.join(tpl, f), os.path.join(out, f))
    src_icon = os.path.join(KDATA, 'icons', icon)
    if os.path.exists(src_icon):
        shutil.copyfile(src_icon, os.path.join(out, 'icon.png'))
    json.dump({'label': label, 'entry': 'index.html', 'icon': 'icon.png', 'files': files}, open(os.path.join(out, 'app.json'), 'w'), indent=2)
    n = 0
    src = os.path.join(KDATA, kind)
    if os.path.isdir(src):
        for f in os.listdir(src):
            if f.lower().endswith('.jpg'):
                d = os.path.join(out, 'photos', f)
                if not os.path.exists(d) or os.path.getmtime(d) < os.path.getmtime(os.path.join(src, f)):
                    shutil.copyfile(os.path.join(src, f), d)
                n += 1
    # A photo taken away from the studio's folder (a poor one set aside) goes from the app too.
    gone = 0
    for f in os.listdir(os.path.join(out, 'photos')):
        if f.lower().endswith('.jpg') and not os.path.exists(os.path.join(src, f)):
            os.remove(os.path.join(out, 'photos', f))
            gone += 1
    print(f'living-{aid}: {n} photos' + (f', {gone} taken away' if gone else ''))
