#!/usr/bin/env python3
"""Draw the logo and the player faces once, and write them for every platform.

    python3 tools/mkart.py [--preview DIR]

Needs Pillow and a heavy sans font (--font). The generated sources are checked
in, so a normal build needs neither.
"""
import argparse
import math
import struct
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
W, H = 320, 112
SS = 4  # shapes are drawn this much bigger, then thresholded: no stray pens

# The pens, in IBM order so that an EGA or CGA text screen gets close with its
# fixed colors. src/planar/art.c hands the same table to the VGA and the Amiga.
PALETTE = [
    (0x0, 0x0, 0x2), (0x2, 0x3, 0xA), (0x1, 0xA, 0x4), (0x0, 0x9, 0xB),
    (0xD, 0x2, 0x3), (0x8, 0x2, 0xA), (0xE, 0x7, 0x1), (0xB, 0xB, 0xD),
    (0x3, 0x4, 0x6), (0x5, 0x8, 0xF), (0x6, 0xE, 0x5), (0x6, 0xE, 0xF),
    (0xF, 0x6, 0x5), (0xF, 0x7, 0xC), (0xF, 0xE, 0x3), (0xF, 0xF, 0xF),
]
BLACK, BLUE, GREEN, CYAN, RED, MAGENTA, ORANGE, GREY = range(8)
DARK, LBLUE, LGREEN, LCYAN, LRED, PINK, YELLOW, WHITE = range(8, 16)


class Canvas:
    def __init__(self, w, h, pen=BLACK, wide=None):
        """wide: the picture's width, where that is not the drawing's"""
        self.size = w, h
        self.img = Image.new("P", (wide or w, h), pen)
        flat = [c * 17 for rgb in PALETTE for c in rgb]
        self.img.putpalette(flat + [0] * (768 - len(flat)))

    def stamp(self, mask, pen, dx=0, dy=0):
        """Paint pen wherever the big mask covers at least half a pixel."""
        small = mask.resize(self.img.size, Image.BOX).point(lambda v: 255 if v >= 128 else 0)
        if dx or dy:
            moved = Image.new("L", self.img.size, 0)
            moved.paste(small, (dx, dy))
            small = moved
        self.img.paste(pen, (0, 0, *self.img.size), small)

    def mask(self):
        m = Image.new("L", (self.size[0] * SS, self.size[1] * SS), 0)
        return m, ImageDraw.Draw(m)


def scaled(points):
    return [(x * SS, y * SS) for x, y in points]


def letter_mask(canvas, font, ch, cx, cy, angle):
    m, _ = canvas.mask()
    size = font.size * 2
    tile = Image.new("L", (size, size), 0)
    ImageDraw.Draw(tile).text((size // 2, size // 2), ch, font=font, fill=255, anchor="mm")
    tile = tile.rotate(angle, Image.BICUBIC)
    m.paste(tile, (int(cx * SS - size / 2), int(cy * SS - size / 2)))
    return m


def outlined(canvas, m, fill, top=None, split=0, edge=BLACK, shadow=3):
    """A fat letter: drop shadow, outline, and a lighter upper half."""
    for d in range(shadow, 0, -1):
        for ox, oy in ((-1, 0), (1, 0), (0, -1), (0, 1), (0, 0)):
            canvas.stamp(m, edge, ox + d, oy + d)
    for ox in (-2, -1, 0, 1, 2):
        for oy in (-2, -1, 0, 1, 2):
            if abs(ox) + abs(oy) < 4:
                canvas.stamp(m, edge, ox, oy)
    canvas.stamp(m, fill)
    if top is not None:
        cut = Image.new("L", m.size, 0)
        ImageDraw.Draw(cut).rectangle((0, 0, m.width, split * SS), fill=255)
        canvas.stamp(ImageChops.multiply(m, cut), top)


def draw_logo(fontfile, wide=W):
    c = Canvas(W, H, wide=wide)
    m, d = c.mask()
    centre = (160, 46)
    for i in range(0, 32, 2):
        a, b = (math.tau * k / 32 for k in (i, i + 1))
        d.polygon(scaled([centre] + [(centre[0] + 400 * math.cos(t), centre[1] + 400 * math.sin(t))
                                     for t in (a, b)]), fill=255)
    c.stamp(m, BLUE)

    # The buffer: seven memory cells, too small for what is in them.
    cell, x0, top, bottom = 39, 23, 9, 54
    for i in range(7):
        x = x0 + i * cell
        m, d = c.mask()
        d.rectangle((x * SS, top * SS, (x + cell) * SS - 1, bottom * SS - 1), fill=255)
        c.stamp(m, BLACK, 3, 3)
        c.stamp(m, WHITE)
        m, d = c.mask()
        d.rectangle(((x + 2) * SS, (top + 2) * SS, (x + cell - 2) * SS - 1, (bottom - 2) * SS - 1), fill=255)
        c.stamp(m, (RED, MAGENTA)[i & 1])
    big = ImageFont.truetype(fontfile, 49 * SS)
    for i, ch in enumerate("BLUFFER"):
        x = x0 + i * cell + cell / 2
        tilt, y = ((0, 32), (3, 31), (-4, 32), (4, 31), (-6, 31), (6, 30), (12, 27))[i]
        outlined(c, letter_mask(c, big, ch, x + (5 if i == 6 else 0), y, tilt), YELLOW, WHITE, y - 6)

    # What spilled: OVERFLOW, whose first letter is the bluffer himself.
    small = ImageFont.truetype(fontfile, 37 * SS)
    pens = ((LCYAN, WHITE), (LGREEN, WHITE), (LCYAN, WHITE), (LGREEN, WHITE), (LCYAN, WHITE), (LGREEN, WHITE), (LCYAN, WHITE))
    spots = ((104, 83, 9), (134, 85, -6), (163, 82, 8), (190, 86, -9), (214, 82, 7), (243, 86, -7), (281, 84, -8))
    for ch, (x, y, tilt), (pen, hi) in zip("VERFLOW", spots, pens):
        outlined(c, letter_mask(c, small, ch, x, y, tilt), pen, hi, y - 6)

    m, d = c.mask()
    d.ellipse(scaled([(51, 63), (89, 105)]), fill=255)
    outlined(c, m, ORANGE, YELLOW, 92)
    face, d = c.mask()
    d.ellipse(scaled([(60, 72), (68, 83)]), fill=255)
    d.ellipse(scaled([(74, 72), (82, 83)]), fill=255)
    c.stamp(face, BLACK)
    m, d = c.mask()
    d.ellipse(scaled([(61, 73), (67, 81)]), fill=255)
    d.ellipse(scaled([(75, 73), (81, 81)]), fill=255)
    c.stamp(m, WHITE)
    m, d = c.mask()
    d.ellipse(scaled([(61, 75), (64, 79)]), fill=255)
    d.ellipse(scaled([(75, 75), (78, 79)]), fill=255)
    c.stamp(m, BLACK)
    m, d = c.mask()  # a grin with teeth
    d.chord(scaled([(60, 84), (82, 100)]), 0, 180, fill=255)
    c.stamp(m, BLACK)
    m, d = c.mask()
    d.chord(scaled([(62, 86), (80, 97)]), 0, 180, fill=255)
    c.stamp(m, WHITE)
    m, d = c.mask()  # and the nose of an experienced liar
    d.polygon(scaled([(70, 82), (70, 90), (19, 83), (16, 80), (19, 77)]), fill=255)
    outlined(c, m, ORANGE, LRED, 82, shadow=2)
    return c.img


def draw_faces():
    """Eight 16x16 characters. Around them is pen 1, the scene's own color."""
    pens = [LRED, LCYAN, YELLOW, LGREEN, PINK, ORANGE, LBLUE, GREY]
    faces = []
    for i, pen in enumerate(pens):
        c = Canvas(16, 16)
        d = ImageDraw.Draw(c.img)
        d.rounded_rectangle((1, 3, 14, 15), 4, fill=pen)
        eyes, mouth = (4, 10), 12
        if i == 0:  # little devil
            d.polygon([(1, 0), (1, 5), (5, 3)], fill=RED)
            d.polygon([(14, 0), (14, 5), (10, 3)], fill=RED)
        elif i == 1:  # robot
            d.rectangle((1, 4, 14, 15), fill=pen)
            d.line((7, 0, 7, 3), fill=WHITE)
            d.rectangle((6, 0, 8, 1), fill=RED)
        elif i == 2:  # cat
            d.polygon([(1, 0), (1, 6), (6, 3)], fill=pen)
            d.polygon([(14, 0), (14, 6), (9, 3)], fill=pen)
        elif i == 3:  # alien
            d.line((3, 0, 5, 3), fill=pen)
            d.line((12, 0, 10, 3), fill=pen)
        elif i == 4:  # bow
            d.polygon([(4, 0), (4, 4), (8, 2)], fill=RED)
            d.polygon([(12, 0), (12, 4), (8, 2)], fill=RED)
        elif i == 5:  # top hat
            d.rectangle((4, 0, 11, 3), fill=DARK)
            d.rectangle((2, 4, 13, 4), fill=DARK)
        elif i == 6:  # mohawk
            d.rectangle((6, 0, 9, 4), fill=PINK)
        else:  # ghost
            d.rounded_rectangle((1, 1, 14, 14), 6, fill=WHITE)
            for x in (1, 5, 9, 13):
                d.rectangle((x, 12, x + 1, 15), fill=WHITE)
        if i == 5:  # monocle and moustache
            d.rectangle((9, 6, 13, 10), outline=WHITE)
        for x in eyes:
            if i == 3:
                d.rectangle((x - 1, 6, x + 2, 9), fill=BLACK)
                c.img.putpixel((x, 7), WHITE)
            elif i == 6:
                d.rectangle((x - 1, 7, x + 2, 9), fill=DARK)
            else:
                d.rectangle((x, 7, x + 1, 9), fill=BLACK)
        if i == 6:
            d.line((3, 7, 12, 7), fill=DARK)
        if i == 0:
            d.line((3, 6, 5, 7), fill=BLACK)
            d.line((12, 6, 10, 7), fill=BLACK)
        if i in (0, 4, 6):
            d.line((5, mouth, 10, mouth), fill=BLACK)
            c.img.putpixel((4 if i != 6 else 11, mouth - 1), BLACK)
            c.img.putpixel((11, mouth - 1), BLACK)
        elif i == 1:
            d.rectangle((4, 12, 11, 13), fill=DARK)
            for x in (5, 7, 9, 11):
                c.img.putpixel((x, 12), WHITE)
        elif i == 2:
            c.img.putpixel((7, 11), RED)
            c.img.putpixel((8, 11), RED)
            d.line((5, 13, 10, 13), fill=BLACK)
            c.img.putpixel((7, 12), BLACK)
        elif i == 5:
            d.line((4, 12, 11, 12), fill=DARK)
            d.line((3, 11, 3, 11), fill=DARK)
            d.line((12, 11, 12, 11), fill=DARK)
        else:
            d.rectangle((6, 11, 9, 13), fill=BLACK)
        for corner in ((0, 0), (15, 0), (0, 15), (15, 15), (7, 0)):
            if c.img.getpixel(corner) == BLACK:
                ImageDraw.floodfill(c.img, corner, BLUE)
        faces.append(c.img)
    return faces


def plane_rows(img, depth=4):
    """Rows of plane 0..depth-1, most significant pixel first."""
    px, out = img.load(), bytearray()
    for y in range(img.height):
        for p in range(depth):
            for x in range(0, img.width, 8):
                out.append(sum(((px[x + b, y] >> p) & 1) << (7 - b) for b in range(8)))
    return bytes(out)


def packbits(data):
    """n < 128: n+1 literal bytes follow; else the next byte 257-n times."""
    out, i = bytearray(), 0
    while i < len(data):
        run = 1
        while i + run < len(data) and run < 128 and data[i + run] == data[i]:
            run += 1
        if run > 2:
            out += bytes((257 - run, data[i]))
            i += run
            continue
        j = i
        while j < len(data) and j - i < 128 and not (j + 2 < len(data) and data[j] == data[j + 1] == data[j + 2]):
            j += 1
        out.append(j - i - 1)
        out += data[i:j]
        i = j
    return bytes(out)


def lz(data):
    """n < 128: n+1 literal bytes follow; else n-126 bytes again from as many
    bytes back as the next one says"""
    size = len(data)
    cost, step = [0] * (size + 1), [None] * size
    for i in range(size - 1, -1, -1):
        cost[i], step[i] = min((1 + n + cost[i + n], (n, 0)) for n in range(1, min(128, size - i) + 1))
        for back in range(1, min(i, 255) + 1):
            n = 0
            while i + n < size and n < 129 and data[i + n] == data[i + n - back]:
                n += 1
            if n >= 2 and 2 + cost[i + n] < cost[i]:
                cost[i], step[i] = 2 + cost[i + n], (n, back)
    out, i = bytearray(), 0
    while i < size:
        n, back = step[i]
        out += bytes((n + 126, back)) if back else bytes((n - 1,)) + data[i:i + n]
        i += n
    return bytes(out)


def c_array(name, data, ctype="const unsigned char"):
    body = "\n".join("    " + ",".join(f"0x{b:02x}" for b in data[i:i + 16]) + "," for i in range(0, len(data), 16))
    return f"{ctype} {name}[{len(data)}] = {{\n{body}\n}};\n"


HEAD = "/* Made by tools/mkart.py: do not edit. */\n"

# Atari ANTIC mode E has four colors: 0 background, 1 rays and cells,
# 2 letters, 3 highlights. src/atari/ui.c changes 2 on the way down.
ATARI = {BLACK: 0, BLUE: 1, RED: 1, MAGENTA: 1, WHITE: 3, YELLOW: 2, LCYAN: 2, LGREEN: 2, ORANGE: 2, LRED: 3}


def atari_logo(img):
    px, out = img.load(), bytearray()
    pick = Image.new("P", (W // 2, H))
    pick.putpalette([0, 0, 0, 60, 60, 200, 255, 220, 60, 255, 255, 255] + [0] * 756)
    for y in range(H):
        for x in range(0, W, 8):
            byte = 0
            for k in range(0, 8, 2):
                a, b = ATARI[px[x + k, y]], ATARI[px[x + k + 1, y]]
                # Keep outlines: black wins over rays, letters over highlights.
                v = 0 if 0 in (a, b) else min(max(a, b), 3)
                pick.putpixel(((x + k) // 2, y), v)
                byte = byte << 2 | v
            out.append(byte)
    return bytes(out), pick


def atari_faces(faces):
    """One bit deep, as 2x2 characters each: a light head on a dark screen."""
    out = bytearray()
    for f in faces:
        px = f.load()
        for cy in (0, 8):
            for cx in (0, 8):
                for y in range(8):
                    out.append(sum((px[cx + b, cy + y] not in (BLACK, DARK, BLUE)) << (7 - b) for b in range(8)))
    return bytes(out)


# Pens to the C64's colors
C64 = {BLACK: 0, BLUE: 6, GREEN: 5, CYAN: 3, RED: 2, MAGENTA: 4, ORANGE: 8, GREY: 15,
       DARK: 11, LBLUE: 14, LGREEN: 13, LCYAN: 3, LRED: 10, PINK: 10, YELLOW: 7, WHITE: 1}
C64_RGB = [(0, 0, 0), (255, 255, 255), (136, 57, 50), (103, 182, 189), (139, 63, 150), (85, 160, 73),
           (64, 49, 141), (191, 206, 114), (139, 84, 41), (87, 66, 0), (184, 105, 98), (80, 80, 80),
           (120, 120, 120), (148, 224, 137), (120, 105, 196), (159, 159, 159)]


def c64_logo(img):
    """Multicolor bitmap: pixels two wide, and black and three colors in each
    cell. Bitmap, colors 1 and 2, color 3, in the order of the VIC's memory."""
    px = img.load()
    show = Image.new("RGB", (W // 2, H))
    bitmap, screen, color = bytearray(), bytearray(), bytearray()
    for cy in range(0, H, 8):
        for cx in range(0, W, 8):
            cell = []
            for y in range(8):
                for x in range(0, 8, 2):
                    a, b = px[cx + x, cy + y], px[cx + x + 1, cy + y]
                    cell.append(0 if BLACK in (a, b) else C64[a if a == b or a > b else b])
            used = sorted({c for c in cell if c}, key=cell.count, reverse=True)
            pens = sorted(used[:3]) + [0] * (3 - len(used[:3]))

            def nearest(c):
                if c == 0 or c in pens:
                    return c
                return min(pens, key=lambda p: sum((i - j) ** 2 for i, j in zip(C64_RGB[c], C64_RGB[p])))

            for y in range(8):
                byte = 0
                for x in range(4):
                    c = nearest(cell[y * 4 + x])
                    show.putpixel(((cx >> 1) + x, cy + y), C64_RGB[c])
                    byte = byte << 2 | (pens.index(c) + 1 if c else 0)
                bitmap.append(byte)
            screen.append(pens[0] << 4 | pens[1])
            color.append(pens[2])
    return bytes(bitmap), bytes(screen), bytes(color), show


def coco_logo(img):
    """PMODE 4: black, white, and stripes that a television shows in color. Each
    line as its difference from the one above, which packs better"""
    stripe_1, stripe_2 = (BLUE, MAGENTA), (RED, ORANGE)
    px, out = img.load(), bytearray()
    for y in range(img.height):
        for x in range(0, img.width, 8):
            byte = 0
            for b in range(8):
                pen = px[x + b, y]
                bit = b & 1 if pen in stripe_1 else 1 - (b & 1) if pen in stripe_2 else pen != BLACK
                byte = byte << 1 | bit
            out.append(byte)
    return line_differences(out, img.width // 8)


# Pens to the Apple II's hi-res colors. Two pixels make one: even ones violet or
# blue, odd ones green or orange. Bit 7 chooses for a whole byte, 7 pixels.
APPLE_EVEN, APPLE_ODD = (BLUE, MAGENTA), (RED, ORANGE, LCYAN, LGREEN)
APPLE_BIT7 = {BLUE: 1, RED: 3, ORANGE: 3, MAGENTA: -3, LCYAN: -3, LGREEN: -3}


def apple_logo(img):
    px, out = img.load(), bytearray()
    for y in range(img.height):
        for x in range(0, img.width, 7):
            byte = vote = 0
            for b in range(7):
                pen = px[x + b, y]
                odd = (x + b) & 1
                bit = 1 - odd if pen in APPLE_EVEN else odd if pen in APPLE_ODD else pen != BLACK
                byte |= bit << b
                vote += APPLE_BIT7.get(pen, 0)
            out.append(byte | (128 if vote > 0 else 0))
    return bytes(out)


def line_differences(data, row):
    return bytes(b ^ (data[i - row] if i >= row else 0) for i, b in enumerate(data))


def apple_preview(data):
    """Roughly what a color monitor makes of it"""
    show = Image.new("RGB", (280, len(data) // 40))
    for y in range(show.height):
        line = data[y * 40:y * 40 + 40]
        on = [0] + [line[x // 7] >> x % 7 & 1 for x in range(280)] + [0]
        for x in range(280):
            high = line[x // 7] >> 7
            lit = on[x + 1]
            if lit and (on[x] or on[x + 2]):
                c = (255, 255, 255)
            elif lit or (on[x] and on[x + 2]):
                odd = x & 1 if lit else 1 - (x & 1)
                c = ((20, 150, 255), (255, 106, 60))[odd] if high else ((227, 67, 255), (27, 203, 1))[odd]
            else:
                c = (0, 0, 0)
            show.putpixel((x, y), c)
    return show


def apple_faces(faces):
    """One bit deep, 14 pixels wide, bit 0 leftmost: the outer columns are empty"""
    out = bytearray()
    for f in faces:
        px = f.load()
        for y in range(16):
            for x in (1, 8):
                out.append(sum((px[x + b, y] not in (BLACK, DARK, BLUE)) << b for b in range(7)))
    return bytes(out)


def row_faces(faces):
    """One bit deep, rows of two bytes"""
    cells = atari_faces(faces)
    return bytes(cells[f + r // 8 * 16 + r % 8 + s] for f in range(0, 256, 32) for r in range(16) for s in (0, 8))


def amiga_icon():
    """The bluffer's face as a Workbench tool icon in the original format, which
    every Workbench loads. Pens 0 to 3 are blue, white, black and orange in 1.3;
    its pixels are twice as tall as wide."""
    big = Image.new("P", (64 * SS, 52 * SS), 0)
    d = ImageDraw.Draw(big)

    def oval(x0, y0, x1, y1, pen):
        d.ellipse(scaled([(x0, y0), (x1, y1)]), fill=pen)

    oval(20, 2, 62, 50, 2)
    oval(22, 4, 60, 48, 3)
    for x in (31, 46):
        oval(x, 11, x + 10, 25, 1)
        oval(x, 15, x + 5, 22, 2)
    d.chord(scaled([(31, 27), (55, 44)]), 0, 180, fill=2)
    d.chord(scaled([(34, 32), (52, 42)]), 0, 180, fill=1)
    d.polygon(scaled([(43, 21), (43, 33), (3, 28), (0, 24), (3, 20)]), fill=2)
    d.polygon(scaled([(41, 24), (41, 31), (4, 26), (3, 24), (4, 22)]), fill=1)
    icon = big.resize((64, 26), Image.NEAREST)
    w, h = icon.size
    gadget = struct.pack(">LhhhhHHHLLLLLHL", 0, 0, 0, w, h, 4, 3, 1, 1, 0, 0, 0, 0, 0, 0)
    head = struct.pack(">HH", 0xE310, 1) + gadget
    head += struct.pack(">BBLLllLLl", 3, 0, 0, 0, -0x80000000, -0x80000000, 0, 0, 4096)
    image = struct.pack(">hhhhhLBBL", 0, 0, w, h, 2, 1, 3, 0, 0)
    px = icon.load()
    planes = bytes(sum((px[x + b, y] >> p & 1) << (7 - b) for b in range(8))
                   for p in range(2) for y in range(h) for x in range(0, w, 8))
    return head + image + planes


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--font", default="/usr/share/fonts/noto/NotoSans-Black.ttf")
    ap.add_argument("--preview", type=Path)
    args = ap.parse_args()

    logo, faces = draw_logo(args.font), draw_faces()
    packed = packbits(plane_rows(logo))
    face_bits = b"".join(plane_rows(f) for f in faces)
    rgb = bytes(v for c in PALETTE for v in c)
    (ROOT / "src/planar").mkdir(parents=True, exist_ok=True)
    (ROOT / "src/atari").mkdir(parents=True, exist_ok=True)
    (ROOT / "src/planar/art.c").write_text(
        HEAD + '#include "art.h"\n\n'
        "/* 4-bit red, green, blue for each pen */\n" + c_array("art_palette", rgb) +
        "\n/* PackBits; rows of four 40-byte planes */\n" + c_array("art_logo", packed) +
        "\n/* eight 16x16 faces; rows of four 2-byte planes */\n" + c_array("art_faces", face_bits))
    (ROOT / "amiga/bluffer.info").write_bytes(amiga_icon())
    logo.save(ROOT / "server/logo.png", optimize=True)      # for the web page
    raw, pick = atari_logo(logo)
    (ROOT / "src/atari/art.c").write_text(
        HEAD + '#include "screen.h"\n\n' + c_array("art_logo", packbits(raw)) + "\n" +
        c_array("art_faces", atari_faces(faces)))
    *parts, show = c64_logo(logo)
    c64 = b"".join(packbits(p) for p in parts)
    (ROOT / "src/c64").mkdir(parents=True, exist_ok=True)
    (ROOT / "src/c64/art.c").write_text(
        HEAD + '#include "screen.h"\n\n' + c_array("art_logo", c64) + "\n" +
        c_array("art_faces", atari_faces(faces)))
    coco = lz(coco_logo(draw_logo(args.font, 256)))
    (ROOT / "src/coco").mkdir(parents=True, exist_ok=True)
    (ROOT / "src/coco/art.c").write_text(
        HEAD + '#include "screen.h"\n\n' + c_array("art_logo", coco) + "\n" +
        c_array("art_faces", row_faces(faces)))
    apple = apple_logo(draw_logo(args.font, 280))
    packed_apple = lz(line_differences(apple, 40))
    (ROOT / "src/apple2").mkdir(parents=True, exist_ok=True)
    (ROOT / "src/apple2/art.c").write_text(
        HEAD + '#include "screen.h"\n\n' + c_array("art_logo", packed_apple) + "\n" +
        c_array("art_faces", apple_faces(faces)))
    print(f"C64 {len(c64)} bytes packed, CoCo {len(coco)}, Apple II {len(packed_apple)}")
    print(f"logo {len(packed)} bytes packed; Atari {len(packbits(raw))} of {len(raw)}")

    if args.preview:
        args.preview.mkdir(parents=True, exist_ok=True)
        sheet = Image.new("RGB", (960, 336 + 336 + 80), (0, 0, 34))
        sheet.paste(logo.convert("RGB").resize((960, 336), 0), (0, 0))
        sheet.paste(pick.convert("RGB").resize((960, 336), 0), (0, 336))
        for i, f in enumerate(faces):
            sheet.paste(f.convert("RGB").resize((64, 64), 0), (8 + i * 80, 680))
        sheet.save(args.preview / "art.png")
        show.resize((960, 336), 0).save(args.preview / "c64.png")
        apple_preview(apple).resize((840, 336), 0).save(args.preview / "apple2.png")


if __name__ == "__main__":
    main()
