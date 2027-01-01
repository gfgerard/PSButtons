# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 gfgerard and the PSButtons contributors
# Additional permissions under GNU GPL version 3 section 7: see COPYING.md

"""Draws PSButtons' own PlayStation button icons (src/PSButtons/icons/*.png), used in games that ship none.

Everything is drawn from lines and polygons here (letters too), so the set carries no font or third-party art. White
shapes with dark symbols read on any background and survive a game's tint. 128 px: UI icons are usually drawn at 40-80 px
and the engine imports a PNG without mipmaps, so a larger source would shimmer.

Usage: python tools/make_icons.py [contact-sheet.png]
"""
import math, os, sys
from PIL import Image, ImageChops, ImageDraw

SIZE, SS = 128, 8                # output size, supersampling
WHITE, DARK, DIM = (255, 255, 255, 255), (22, 24, 28, 255), (255, 255, 255, 90)
OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'src', 'PSButtons', 'icons')

# Letters as strokes in a 0..1 box (y down).
GLYPHS = {
    'L': [[(.12, 0), (.12, 1), (.88, 1)]],
    'R': [[(.12, 1), (.12, 0), (.55, 0)] + [(.55 + .3 * math.sin(a), .27 - .27 * math.cos(a)) for a in
          [math.pi * i / 16 for i in range(17)]] + [(.12, .54)], [(.5, .54), (.9, 1)]],
    '1': [[(.2, .2), (.55, 0), (.55, 1)]],
    '2': [[(.5 + .36 * math.cos(a), .3 + .3 * math.sin(a)) for a in
          [math.radians(d) for d in range(190, 391, 10)]] + [(.12, 1), (.9, 1)]],
    '3': [[(.48 + .34 * math.cos(math.radians(d)), .25 + .25 * math.sin(math.radians(d))) for d in range(200, 451, 10)],
          [(.48 + .38 * math.cos(math.radians(d)), .74 + .26 * math.sin(math.radians(d))) for d in range(270, 521, 10)]],
}


class Canvas:
    def __init__(self):
        self.im = Image.new('RGBA', (SIZE * SS, SIZE * SS), (255, 255, 255, 0))
        self.d = ImageDraw.Draw(self.im)

    def p(self, pts):
        return [(x * SS, y * SS) for x, y in pts]

    def disc(self, x, y, r, fill):
        self.d.ellipse(self.p([(x - r, y - r), (x + r, y + r)]), fill=fill)

    def ring(self, x, y, r, w, fill):
        self.d.ellipse(self.p([(x - r, y - r), (x + r, y + r)]), outline=fill, width=round(w * SS))

    def line(self, pts, w, fill):  # round caps and joins
        self.d.line(self.p(pts), fill=fill, width=round(w * SS))
        for x, y in pts:
            self.disc(x, y, w / 2, fill)

    def poly(self, pts, r, fill):  # polygon grown by r, with round corners
        layer = Image.new('L', self.im.size, 0)
        ld = ImageDraw.Draw(layer)
        ld.polygon(self.p(pts), fill=255)
        q = self.p(pts)
        ld.line(q + [q[0], q[1]], fill=255, width=round(2 * r * SS))
        for x, y in q:
            ld.ellipse([x - r * SS, y - r * SS, x + r * SS, y + r * SS], fill=255)
        self.im.paste(fill, (0, 0), layer)
        self.d = ImageDraw.Draw(self.im)

    def text(self, s, x, y, h, w, fill=DARK):  # centred on x, y; h = cap height, w = stroke width
        cw, gap = h * .62, h * .24
        x0 = x - (len(s) * cw + (len(s) - 1) * gap) / 2
        for i, ch in enumerate(s):
            for stroke in GLYPHS[ch]:
                self.line([(x0 + i * (cw + gap) + u * cw, y - h / 2 + v * h) for u, v in stroke], w, fill)

    def save(self, name):
        # Transparent pixels stay white, so filtering at the edges never darkens them.
        premul = [ImageChops.multiply(c, self.im.getchannel('A')).resize((SIZE, SIZE), Image.BOX) for c in self.im.split()[:3]]
        alpha = self.im.getchannel('A').resize((SIZE, SIZE), Image.BOX)
        px_a, px = alpha.load(), [c.load() for c in premul]
        out = Image.new('RGBA', (SIZE, SIZE))
        po = out.load()
        for yy in range(SIZE):
            for xx in range(SIZE):
                al = px_a[xx, yy]
                po[xx, yy] = tuple(min(255, round(c[xx, yy] * 255 / al)) if al else 255 for c in px) + (al,)
        out.save(os.path.join(OUT, name + '.png'), optimize=True)


def face(name, draw):
    c = Canvas()
    c.disc(64, 64, 58, WHITE)
    draw(c)
    c.save(name)


def shoulder(name, s, trigger):
    c = Canvas()
    right = s[0] == 'R'
    pts = [(26, 24), (94, 24), (106, 104), (52, 110), (28, 92)] if trigger else [(26, 50), (60, 34), (108, 36), (116, 92), (12, 92)]
    if right:
        pts = [(128 - x, y) for x, y in pts][::-1]
    c.poly(pts, 9, WHITE)
    c.text(s, 64 + ((-2 if right else 2) if trigger else 0), 66 if trigger else 65, 40 if trigger else 36, 8.5)
    c.save(name)


def stick(name, letter, arrow=None, click=False):
    c = Canvas()
    c.disc(64, 64, 58, WHITE)
    c.ring(64, 64, 49, 4, (150, 153, 160, 255))
    if click:
        c.text(letter + '3', 64, 64, 38, 8.5)
    else:
        c.text(letter, 65, 64, 42, 9.5)
    if arrow:
        s = -1 if arrow == 'up' else 1
        y = 64 + s * 52
        c.poly([(50, y - s * 9), (78, y - s * 9), (64, y + s * 6)], 3, DARK)
    c.save(name)


def dpad(name, active):
    # Four pentagon keys pointing at the centre, like the DualSense's.
    c = Canvas()
    key = [(-14, -56), (14, -56), (14, -28), (0, -13), (-14, -28)]
    for k, d in enumerate(['up', 'right', 'down', 'left']):
        a = math.radians(90 * k)
        pts = [(64 + x * math.cos(a) - y * math.sin(a), 64 + x * math.sin(a) + y * math.cos(a)) for x, y in key]
        on = active in (None, d)
        c.poly(pts, 4, WHITE if on else DIM)
        if on and active:
            tri = [(-7, -40), (7, -40), (0, -50)]
            c.poly([(64 + x * math.cos(a) - y * math.sin(a), 64 + x * math.sin(a) + y * math.cos(a)) for x, y in tri], 2, DARK)
    c.save(name)


def main():
    os.makedirs(OUT, exist_ok=True)
    w = 9
    face('cross', lambda c: (c.line([(40, 40), (88, 88)], w, DARK), c.line([(88, 40), (40, 88)], w, DARK)))
    face('circle', lambda c: c.ring(64, 64, 33, w, DARK))
    face('square', lambda c: c.line([(38, 38), (90, 38), (90, 90), (38, 90), (38, 38)], w, DARK))
    face('triangle', lambda c: c.line([(64, 30), (95, 83), (33, 83), (64, 30)], w, DARK))
    face('options', lambda c: [c.line([(40, y), (88, y)], 8, DARK) for y in (46, 64, 82)])
    face('create', lambda c: (c.line([(64, 34), (64, 60)], 8, DARK), c.line([(35, 46), (48, 66)], 8, DARK),
                              c.line([(93, 46), (80, 66)], 8, DARK), c.line([(44, 86), (84, 86)], 8, DARK)))
    for s in ('L1', 'R1'):
        shoulder(s.lower(), s, False)
    for s in ('L2', 'R2'):
        shoulder(s.lower(), s, True)
    for s in 'LR':
        n = s.lower() + 'stick'
        stick(n, s)
        stick(n + '_up', s, 'up')
        stick(n + '_down', s, 'down')
        stick(s.lower() + '3', s, click=True)
    dpad('dpad', None)
    for d in ('up', 'down', 'left', 'right'):
        dpad('dpad_' + d, d)
    c = Canvas()
    c.poly([(18, 36), (110, 36), (100, 92), (28, 92)], 9, WHITE)
    c.line([(46, 64), (82, 64)], 7, DARK)
    c.save('touchpad')

    names = sorted(os.listdir(OUT))
    print(len(names), 'icons,', sum(os.path.getsize(os.path.join(OUT, n)) for n in names), 'bytes')
    if len(sys.argv) > 1:
        sheet = Image.new('RGB', (6 * 150, (len(names) + 5) // 6 * 165), (90, 60, 60))
        d = ImageDraw.Draw(sheet)
        for i, n in enumerate(names):
            im = Image.open(os.path.join(OUT, n))
            x, y = i % 6 * 150, i // 6 * 165
            sheet.paste(im, (x + 5, y + 5), im)
            s = im.resize((36, 36), Image.BILINEAR)
            sheet.paste(s, (x + 112, y + 112), s)
            d.text((x + 8, y + 145), n)
        sheet.save(sys.argv[1])


main()
