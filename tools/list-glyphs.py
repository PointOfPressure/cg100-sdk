#!/usr/bin/env python3
"""tools/list-glyphs.py: the characters the base's fonts (lib/fonts) can draw, per font.
A cell with no black pixel is blank (a space), so only drawn ones are listed. Used for
llms-full.txt section 3. Cells are cut as sim/mkhost.py does."""
import os, re, sys
from PIL import Image
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
lib = os.path.join(root, 'lib')
cmake = open(os.path.join(lib, 'cg100.cmake')).read()
res = {}
for name, gw, gh, h in re.findall(r'^cg_font\((\w+)\s+(\d+)x(\d+)\s+(\d+)\)', cmake, re.M):
    gw, gh = int(gw), int(gh)
    have = set()
    d = os.path.join(lib, 'fonts', name)
    for f in sorted(os.listdir(d)):
        m = re.match(r'U\+([0-9A-Fa-f]+)\.png$', f)
        if not m:
            continue
        im = Image.open(os.path.join(d, f)).convert('RGBA'); px = im.load()
        cols = im.width // gw
        for r in range(im.height // gh):
            for c in range(cols):
                if any(px[c*gw+x, r*gh+y][3] >= 128 and max(px[c*gw+x, r*gh+y][:3]) < 85
                       for x in range(gw) for y in range(gh)):
                    have.add(int(m.group(1), 16) + r * cols + c)
    res[name] = have
def ranges(s):
    s = sorted(s); out = []; a = p = None
    for c in s:
        if a is None: a = p = c
        elif c == p + 1: p = c
        else: out.append((a, p)); a = p = c
    if a is not None: out.append((a, p))
    return out
def show(s):
    return ' '.join(chr(a) if a == b else chr(a) + '-' + chr(b) for a, b in ranges(s))
allf = set.intersection(*res.values())
print('In every font (%d): %s' % (len(allf), show(allf)))
extra = set.intersection(*[v for n, v in res.items() if n != 'font_mono']) - allf
print('Also in font_s, font_m and font_l, not in font_mono: %s' % show(extra))
