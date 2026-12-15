"""Flags studio photos that show little but sky and foliage (a tree in front of the camera, a picture of the sky).
python photo_check.py <folder> [--move]   --move puts the flagged ones in <folder>\\poor (the app then shows a plain card)."""
import os, sys, shutil
from PIL import Image, ImageFilter

def score(path):
    im = Image.open(path).convert('RGB').resize((96, 54))
    edges = im.convert('L').filter(ImageFilter.FIND_EDGES)
    px, ed = im.load(), edges.load()
    sky = veg = 0
    n = 96 * 54
    for y in range(54):
        for x in range(96):
            r, g, b = px[x, y]
            e = ed[x, y]
            if b >= r and b >= g - 6 and b > 120 and e < 25 and max(r, g, b) - min(r, g, b) < 90:
                sky += 1
            elif g > r + 8 and g >= b and e > 18:
                veg += 1
            elif max(r, g, b) < 55 and e > 25:  # dark leaves in shade
                veg += 1
    return sky / n, veg / n

def main():
    folder = sys.argv[1]
    move = '--move' in sys.argv
    poor = []
    for f in sorted(os.listdir(folder)):
        if not f.lower().endswith('.jpg'):
            continue
        s, v = score(os.path.join(folder, f))
        if s + v > 0.62 or v > 0.45:
            poor.append((f, s, v))
    for f, s, v in poor:
        print(f'{f}\tsky {s:.2f}\tleaves {v:.2f}')
    print(f'{len(poor)} flagged', file=sys.stderr)
    if move and poor:
        os.makedirs(os.path.join(folder, 'poor'), exist_ok=True)
        for f, _, _ in poor:
            shutil.move(os.path.join(folder, f), os.path.join(folder, 'poor', f))

main()
