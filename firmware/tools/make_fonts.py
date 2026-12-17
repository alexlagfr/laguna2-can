#!/usr/bin/env python3
"""Polices Barlow (OFL) -> src/assets/fonts.h (glyphes 4 bits, français complet)
et pictogrammes de témoins -> src/assets/icons.h (alpha 4 bits)."""
import math, os
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FD = os.path.join(ROOT, 'tools', 'fonts')

TEXT = [chr(c) for c in range(32, 127)] + list('°«»ÀÂÄÇÈÉÊËÎÏÔÖÙÛÜàâäçèéêëîïôöùûüÿ·×–—’…€ŒœÑñÁÍÓÚáíóú•')
DIGITS = list(' 0123456789:-.,/')
FONTS = [  # nom, fichier, taille, jeu
    ('F16', 'Barlow-Medium.ttf', 18, TEXT),
    ('F22', 'Barlow-SemiBold.ttf', 24, TEXT),
    ('F30', 'Barlow-SemiBold.ttf', 32, TEXT),
    ('F44', 'Barlow-Bold.ttf', 46, TEXT),
    ('N64', 'BarlowCondensed-SemiBold.ttf', 72, DIGITS),
    ('N130', 'BarlowCondensed-SemiBold.ttf', 142, DIGITS),
    ('N200', 'BarlowCondensed-SemiBold.ttf', 226, DIGITS),
]

def pack4(im):
    w, h = im.size
    p = im.load()
    out = bytearray()
    for y in range(h):
        for x in range(0, w, 2):
            a = p[x, y] >> 4
            b = (p[x+1, y] >> 4) if x + 1 < w else 0
            out.append((a << 4) | b)
    return out

def emit_bytes(f, name, data):
    f.write(f'static const uint8_t {name}[] = {{\n')
    for i in range(0, len(data), 24):
        f.write(''.join('%d,' % b for b in data[i:i+24]) + '\n')
    f.write('};\n')

def fonts():
    path = os.path.join(ROOT, 'src', 'assets', 'fonts.h')
    with open(path, 'w') as f:
        f.write('// Généré par tools/make_fonts.py (Barlow, licence OFL)\n#pragma once\n#include "../core/gfx.h"\n\n')
        for name, file, size, chars in FONTS:
            font = ImageFont.truetype(os.path.join(FD, file), size)
            asc, desc = font.getmetrics()
            bits, glyphs = bytearray(), []
            for ch in sorted(set(chars), key=ord):
                adv = round(font.getlength(ch))
                bb = font.getbbox(ch)
                w, h = max(0, bb[2] - bb[0]), max(0, bb[3] - bb[1])
                if ch == ' ' or w == 0 or h == 0:
                    glyphs.append((ord(ch), adv, 0, 0, 0, 0, 0)); continue
                im = Image.new('L', (w, h), 0)
                ImageDraw.Draw(im).text((-bb[0], -bb[1]), ch, font=font, fill=255)
                glyphs.append((ord(ch), adv, bb[0], bb[1], w, h, len(bits)))
                bits += pack4(im)
            cap = font.getbbox('0')
            emit_bytes(f, f'{name}_BITS', bits)
            f.write(f'static const Glyph {name}_GLYPHS[] = {{\n')
            for g in glyphs:
                f.write('{%d,%d,%d,%d,%d,%d,%d},\n' % g)
            f.write('};\n')
            f.write(f'static const Font {name} = {{ {name}_BITS, {name}_GLYPHS, {len(glyphs)}, {cap[1]}, {cap[3]-cap[1]} }};\n\n')
    print('->', path)

# ---------------------------------------------------------------- pictogrammes
S = 8          # suréchantillonnage
W, H = 52, 40  # taille finale

def canvas():
    im = Image.new('L', (W*S, H*S), 0)
    return im, ImageDraw.Draw(im)

def P(*pts): return [(x*S, y*S) for x, y in pts]
def line(d, a, b, w=3): d.line(P(a, b), fill=255, width=int(w*S))
def ell(d, box, **kw): d.ellipse([v*S for v in box], **kw)
def arc(d, box, a0, a1, w=3): d.arc([v*S for v in box], a0, a1, fill=255, width=int(w*S))

def lamp(d, beams):
    """Optique en D à droite, faisceaux à gauche (pente par faisceau)."""
    d.pieslice([18*S, 7*S, 44*S, 33*S], -90, 90, fill=255)
    d.rectangle([28*S, 7*S, 31*S, 33*S], fill=255)
    d.pieslice([22*S, 10*S, 40*S, 30*S], -90, 90, fill=0)
    for y, dy in beams:
        line(d, (6, y + dy), (22, y), 3)

def icon(kind):
    im, d = canvas()
    if kind == 'LOW':  lamp(d, [(10, 4), (17, 4), (24, 4), (31, 4)])
    if kind == 'HIGH': lamp(d, [(10, 0), (17, 0), (24, 0), (31, 0)])
    if kind in ('FOGF', 'FOGR'):
        lamp(d, [(11, 3), (20, 3), (29, 3)])
        pts = [(13 + 2.2*math.sin(y/3.0), y) for y in range(5, 37, 2)]
        d.line(P(*pts), fill=255, width=int(2.6*S))
        if kind == 'FOGR':
            im = im.transpose(Image.FLIP_LEFT_RIGHT)
    if kind == 'POS':
        for cx, sgn in ((17, -1), (35, 1)):
            d.pieslice([(cx-9)*S, 11*S, (cx+9)*S, 29*S], 90 if sgn > 0 else -90, 270 if sgn > 0 else 90, fill=255)
            for ang in (-45, 0, 45):
                a = math.radians(ang)
                line(d, (cx + sgn*4 + sgn*math.cos(a)*3, 20 + math.sin(a)*8),
                        (cx + sgn*4 + sgn*math.cos(a)*11, 20 + math.sin(a)*17), 2.6)
    if kind in ('TURNL', 'TURNR'):
        d.polygon(P((4, 20), (24, 3), (24, 12), (46, 12), (46, 28), (24, 28), (24, 37)), fill=255)
        if kind == 'TURNR':
            im = im.transpose(Image.FLIP_LEFT_RIGHT)
    if kind in ('PARK', 'BRAKE'):
        ell(d, (13, 7, 39, 33), outline=255, width=int(3*S))
        arc(d, (4, 3, 48, 37), 140, 220)
        arc(d, (4, 3, 48, 37), -40, 40)
        if kind == 'PARK':
            line(d, (22, 13), (22, 28), 3.4); arc(d, (17, 13.5, 32, 22.5), -90, 90, 3.2)
            line(d, (22, 14.8), (25, 14.8), 3.2); line(d, (22, 21), (25, 21), 3.2)
        else:
            line(d, (26, 13), (26, 23), 3.8); ell(d, (24, 25.5, 28, 29.5), fill=255)
    if kind == 'DOOR':
        d.rounded_rectangle([19*S, 4*S, 33*S, 36*S], radius=6*S, outline=255, width=3*S)
        line(d, (20, 14), (6, 22), 3); line(d, (32, 14), (46, 22), 3)
        line(d, (21, 12), (31, 12), 2); line(d, (21, 28), (31, 28), 2)
    if kind == 'TEMP':
        line(d, (24, 5), (24, 24), 4.5); ell(d, (18, 21, 30, 33), fill=255)
        for y in (8, 14, 20): line(d, (26, y), (33, y), 2.6)
        for x0 in (6, 33):
            d.line(P(*[(x0 + i, 36 + 1.6*math.sin(i/2.0)) for i in range(0, 14)]), fill=255, width=int(2.4*S))
    if kind == 'BT':
        d.line(P((17, 11), (34, 28), (26, 36), (26, 4), (34, 12), (17, 29)), fill=255, width=int(2.8*S), joint='curve')
    return im.resize((W, H), Image.LANCZOS)

ICONS = ['TURNL', 'POS', 'LOW', 'HIGH', 'FOGF', 'FOGR', 'PARK', 'BRAKE', 'DOOR', 'TEMP', 'BT', 'TURNR']

def icons():
    path = os.path.join(ROOT, 'src', 'assets', 'icons.h')
    with open(path, 'w') as f:
        f.write('// Généré par tools/make_fonts.py\n#pragma once\n#include <stdint.h>\n\n')
        f.write(f'static const int ICON_W = {W}, ICON_H = {H};\n')
        for n in ICONS:
            emit_bytes(f, f'ICON_{n}', pack4(icon(n)))
    print('->', path)

if __name__ == '__main__':
    fonts(); icons()
