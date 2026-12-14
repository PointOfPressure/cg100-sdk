#!/usr/bin/env python3
"""The simulator's fonts and images, as C.

    mkhost.py fonts LIBDIR OUT.c          lib/fonts/* (grids from lib/cg100.cmake)
    mkhost.py assets ADDIN_DIR OUT.c      the PNGs listed under ASSETS in CMakeLists.txt

Fonts are cut the way fxconv cuts them for the calculator: each grid cell is
trimmed to its non-white columns (grey pixels set the width but are not drawn),
black pixels are the glyph. Images become RGB565 with 1-bit transparency."""
import os
import re
import sys
from PIL import Image


def c_name(s):
    return re.sub(r'[^A-Za-z0-9_]', '_', s)


def fonts(libdir, out):
    cmake = open(os.path.join(libdir, 'cg100.cmake')).read()
    lines = ['#include <gint/display.h>']
    for name, gw, gh, height in re.findall(r'^cg_font\((\w+)\s+(\d+)x(\d+)\s+(\d+)\)', cmake, re.M):
        gw, gh, height = int(gw), int(gh), int(height)
        folder = os.path.join(libdir, 'fonts', name)
        files = sorted((f for f in os.listdir(folder) if re.match(r'U\+[0-9A-Fa-f]+\.png$', f)),
                       key=lambda f: int(f[2:-4], 16))
        codes, widths, offsets, bits = [], [], [], []
        nbits = 0
        acc = 0
        for f in files:
            start = int(f[2:-4], 16)
            im = Image.open(os.path.join(folder, f)).convert('RGBA')
            px = im.load()
            cols, rows = im.width // gw, im.height // gh
            for r in range(rows):
                for c in range(cols):
                    x0, y0 = c * gw, r * gh

                    def white(x):
                        return all(px[x0 + x, y0 + y] == (255, 255, 255, 255) for y in range(gh))
                    left, right = 0, gw
                    while left + 1 < right and white(left):
                        left += 1
                    while right - 1 > left and white(right - 1):
                        right -= 1
                    codes.append(start + r * cols + c)
                    widths.append(right - left)
                    offsets.append(nbits)
                    for y in range(gh):
                        for x in range(left, right):
                            p = px[x0 + x, y0 + y]
                            on = p[3] >= 128 and p[0] < 85 and p[1] < 85 and p[2] < 85
                            acc = (acc << 1) | int(on)
                            nbits += 1
                            if nbits % 8 == 0:
                                bits.append(acc)
                                acc = 0
        if nbits % 8:
            bits.append(acc << (8 - nbits % 8))
        first = {}
        for i, c in enumerate(codes):       # gint takes the first block that has a code
            first.setdefault(c, i)
        order = sorted(first.values(), key=lambda i: codes[i])
        lines.append('static uint32_t const %s_codes[] = {%s};' % (name, ','.join(str(codes[i]) for i in order)))
        lines.append('static uint8_t const %s_widths[] = {%s};' % (name, ','.join(str(widths[i]) for i in order)))
        lines.append('static uint32_t const %s_offsets[] = {%s};' % (name, ','.join(str(offsets[i]) for i in order)))
        lines.append('static uint8_t const %s_bits[] = {%s};' % (name, ','.join(map(str, bits))))
        lines.append('font_t %s = { "%s", 1, %d, %d, 0, %d, %d, %d, %s_codes, %s_widths, %s_offsets, %s_bits };'
                     % (name, name, height, gh, height + 1, max(widths), len(codes), name, name, name, name))
    open(out, 'w').write('\n'.join(lines) + '\n')


def assets(addin, out):
    cm = open(os.path.join(addin, 'CMakeLists.txt')).read()
    m = re.search(r'ASSETS\s+([^)]*)\)', cm)
    paths = m.group(1).split() if m else []
    lines = ['#include <gint/display.h>']
    for rel in paths:
        if not rel.lower().endswith('.png'):
            continue
        name = 'img_' + c_name(os.path.basename(rel)[:-4])
        meta = os.path.join(addin, os.path.dirname(rel), 'fxconv-metadata.txt')
        if os.path.exists(meta):
            mm = re.search(r'^' + re.escape(os.path.basename(rel)) + r':\s*\n((?:[ \t]+.*\n?)*)', open(meta).read(), re.M)
            nm = mm and re.search(r'name:\s*(\w+)', mm.group(1))
            if nm:
                name = nm.group(1)
        im = Image.open(os.path.join(addin, rel)).convert('RGBA')
        w, h = im.size
        data = list(im.getdata())
        px = [((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3) for r, g, b, a in data]
        alpha = [int(a >= 128) for r, g, b, a in data]
        has_alpha = 0 in alpha
        lines.append('static uint16_t %s_px[] = {%s};' % (name, ','.join(map(str, px))))
        lines.append('static uint8_t const %s_alpha[] = {%s};' % (name, ','.join(map(str, alpha))))
        lines.append('bopti_image_t %s = { %d, 0, 0, %d, %d, %d, %s_px, 0, "%s", %s_alpha };'
                     % (name, 1 if has_alpha else 0, w, h, w * 2, name, name, name))
    open(out, 'w').write('\n'.join(lines) + '\n')


if __name__ == '__main__':
    {'fonts': fonts, 'assets': assets}[sys.argv[1]](sys.argv[2], sys.argv[3])
