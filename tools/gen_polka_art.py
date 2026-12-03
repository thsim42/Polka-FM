#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Polka-FM's start screen: an alpine picture (a purple sunset over the mountains, a chalet with five windows, a cow,
a couple in Lederhosen and Dirndl), drawn here as 120 x 120 pixel art that the FM-1 shows at 2x (240 x 240).

  tools/gen_polka_art.py OUT.h            the picture as a C header (a palette and runs, polka_ui.c draws it)
  tools/gen_polka_art.py --cow OUT.png [N]     the cow alone (the installer's progress bar), N times the size
  tools/gen_polka_art.py --png OUT.png [--scale N] [--meter 3/4] [--slots 10100]
                                          a PNG (the installer page's picture, previews), N times the size, with the
                                          cow's spots and the windows as the FM-1 draws them

The parts the firmware draws over the picture (polka_ui.c) are #defines: the chalet's windows (the save slots), the
cow's patch where its spots spell the meter, the bubble, the strip of sky for messages. All in picture pixels.

v0.5, the idle village: the header's picture is the background alone (no cow, no couple, no smoke); the cow and the
couple are sprites (two frames each: walking), which the firmware moves about, with the smoke and a cloud, over it.
"""
import sys
from pathlib import Path

from PIL import Image, ImageDraw

W = H = 120

# the palette (RGB); the firmware gets RGB565
PAL = {
    "sky0": (58, 36, 104), "sky1": (86, 48, 128), "sky2": (128, 62, 142), "sky3": (176, 84, 140),
    "sky4": (222, 120, 128), "sky5": (246, 168, 112), "sun": (255, 220, 150),
    "mtb": (112, 96, 168), "mtb_d": (88, 74, 140), "snow": (244, 240, 255), "snow_s": (196, 188, 232),
    "mtf": (74, 64, 120), "mtf_d": (58, 50, 98),
    "hill": (86, 156, 70), "hill_d": (62, 128, 56), "grass": (110, 178, 76), "grass_d": (78, 146, 60),
    "wood": (138, 86, 46), "wood_d": (98, 58, 32), "roof": (110, 52, 40), "roof_d": (78, 36, 30),
    "plaster": (236, 228, 210), "win": (40, 34, 60), "lit": (255, 214, 96), "flower": (226, 54, 70),
    "white": (250, 250, 246), "black": (24, 22, 26), "pink": (244, 158, 170), "bell": (236, 190, 60),
    "skin": (246, 196, 160), "hat": (54, 100, 58), "leder": (110, 70, 38), "shirt": (246, 246, 240),
    "dirndl": (196, 32, 54), "apron": (70, 118, 196), "hair": (214, 160, 70),
    "fence": (164, 112, 70), "smoke": (200, 190, 220),
}
# names that share a colour (the runs have 5 bits of colour: 32 at most)
for _a, _b in (("grass_d", "hill_d"), ("roof_d", "wood_d"), ("hair", "bell"), ("fence", "wood"), ("smoke", "snow_s"),
               ("shirt", "white")):
    PAL[_a] = PAL[_b]
NAMES = []
for _n in PAL:
    if PAL[_n] not in [PAL[m] for m in NAMES]:
        NAMES.append(_n)
assert len(NAMES) <= 32

# what the firmware draws over the picture
SKY_STRIP = 12            # rows 0 .. 11 are sky0 alone: messages go there
WIN_X0, WIN_Y, WIN_W, WIN_H, WIN_STEP = 13, 61, 5, 6, 8     # the five windows of the chalet's upper floor
COW_X, COW_Y = 76, 82     # the cow's body (its top left)
SPOT_X, SPOT_Y = 81, 85   # where its spots spell the meter: 3 x 5 digits, a slash
BUBBLE_X, BUBBLE_Y = 92, 62
SMOKE_X, SMOKE_Y = 47, 38
TEXT_X, TEXT_Y = 81, 99   # the corner of plain grass for the beer bottles (X: the signature went up into the sky)
BOTTLE_X, BOTTLE_Y, BOTTLE_STEP = 83, 101, 7   # X: TimeWarp's five beer bottles (polka_ui.c), 5 x 12 each


def cow(im, x, y, frame=0):
    """the cow, its body's top left at (x, y): a white body (its spots are the firmware's: the meter), head to the right;
    frame 1: a step (the legs nearer each other)"""
    d = ImageDraw.Draw(im)
    P = PAL

    def rect(x, y, w, h, c):
        if w > 0 and h > 0:
            d.rectangle([x, y, x + w - 1, y + h - 1], fill=P[c])

    rect(x, y, 26, 12, "white")
    rect(x - 1, y + 1, 1, 10, "white")
    rect(x + 26, y + 1, 1, 10, "white")
    rect(x - 2, y + 2, 1, 6, "black")                           # the tail
    rect(x - 3, y + 8, 2, 2, "black")
    for lx in ((x + 1, x + 5, x + 19, x + 23) if not frame else (x + 2, x + 4, x + 20, x + 22)):   # the legs
        rect(lx, y + 12, 2, 6, "white")
        rect(lx, y + 17, 2, 1, "black")
    rect(x + 11, y + 12, 5, 2, "pink")                          # the udder
    hx, hy = x + 26, y - 3                                      # the head
    rect(hx, hy, 8, 7, "white")
    rect(hx + 2, hy + 7, 7, 3, "pink")                          # the muzzle
    im.putpixel((hx + 3, hy + 8), P["black"])
    im.putpixel((hx + 6, hy + 8), P["black"])
    im.putpixel((hx + 3, hy + 2), P["black"])                   # an eye
    im.putpixel((hx + 6, hy + 2), P["black"])
    rect(hx + 1, hy - 2, 1, 2, "bell")                          # the horns
    rect(hx + 6, hy - 2, 1, 2, "bell")
    rect(hx - 2, hy + 1, 2, 2, "black")                         # the ears
    rect(hx + 8, hy + 1, 2, 2, "black")
    rect(hx + 1, hy + 10, 4, 3, "bell")                         # the bell on its neck
    im.putpixel((hx + 3, hy + 13), P["wood_d"])
    rect(x + 22, y + 2, 3, 3, "black")                          # a spot that is only a spot



def draw(scene=True):
    """the picture; scene False: the background alone (the firmware's: it draws the cow, the couple and the smoke)"""
    im = Image.new("RGB", (W, H), PAL["sky0"])
    d = ImageDraw.Draw(im)
    P = PAL

    def rect(x, y, w, h, c):
        if w > 0 and h > 0:
            d.rectangle([x, y, x + w - 1, y + h - 1], fill=P[c])

    # the sky: bands from deep purple to the sunset's orange, dithered where they meet
    bands = [("sky0", SKY_STRIP), ("sky1", 9), ("sky2", 9), ("sky3", 8), ("sky4", 7), ("sky5", 20)]
    y = 0
    for i, (c, h) in enumerate(bands):
        rect(0, y, W, h, c)
        if i:
            prev = bands[i - 1][0]
            for x in range(0, W, 2):
                im.putpixel(((x + (y & 1)) % W, y), P[prev])
            for x in range(1, W, 4):
                im.putpixel((x, y + 1), P[prev])
        y += h
    # the sun, low behind the mountains
    for yy in range(30, 52):
        for xx in range(70, 92):
            if (xx - 81) ** 2 + (yy - 40) ** 2 <= 8 ** 2 + 4:
                im.putpixel((xx, yy), P["sun"])

    # the back range: peaks with snow
    def ridge(points, c, cd, snow_to=None):
        pts = [(0, H)] + points + [(W - 1, H)]
        d.polygon(pts, fill=P[c])
        for (x0, y0), (x1, y1) in zip(points, points[1:]):        # the shaded slopes (to the right of a peak)
            if y1 > y0:
                d.polygon([(x0, y0), (x1, y1), (x1, H), (x0 + (x1 - x0) // 2, H)], fill=P[cd])
        if snow_to:
            for (x0, y0) in points:
                for dy in range(snow_to):
                    for dx in range(-dy, dy + 1):
                        xx, yy = x0 + dx, y0 + dy
                        if 0 <= xx < W and im.getpixel((xx, yy)) in (P[c], P[cd]):
                            jag = (dy == snow_to - 1 and (xx % 3) == 0)
                            if not jag:
                                im.putpixel((xx, yy), P["snow"] if dx <= 0 else P["snow_s"])

    ridge([(0, 50), (12, 40), (24, 47), (40, 26), (54, 42), (66, 34), (80, 46), (96, 30), (110, 42), (119, 38)],
          "mtb", "mtb_d", snow_to=7)
    ridge([(0, 62), (16, 50), (30, 60), (46, 48), (62, 62), (84, 52), (104, 62), (119, 54)], "mtf", "mtf_d", snow_to=4)

    # the meadow: two hills, then the grass
    d.ellipse([-40, 64, 80, 120], fill=P["hill_d"])
    d.ellipse([30, 66, 170, 130], fill=P["hill"])
    rect(0, 92, W, 28, "grass")
    for x in range(W):                                          # a soft edge where the hills meet the grass
        if x % 2 == 0:
            im.putpixel((x, 92), P["hill"])
    for (fx, fy) in [(6, 104), (20, 110), (34, 101), (52, 114), (96, 101), (110, 104), (12, 116), (44, 108),
                     (80, 104), (28, 115)]:
        im.putpixel((fx, fy), P["flower"])
        im.putpixel((fx + 1, fy + 1), P["white"])
    for k in range(70):                                         # tufts (none in the signature's corner)
        x, y = (k * 37 + 11) % W, 94 + (k * 53 + k * k * 7) % 25
        if not (x >= TEXT_X - 2 and y >= TEXT_Y - 2):
            im.putpixel((x, y), P["grass_d"])
            if x + 1 < W:
                im.putpixel((x + 1, y - 1), P["grass_d"])

    # a fence along the hill
    for x in range(64, 120, 6):
        rect(x, 86 - (x - 64) // 14, 1, 7, "fence")
    for x in range(64, 120):
        im.putpixel((x, 88 - (x - 64) // 14), P["fence"])

    # the chalet: a white lower floor, a wooden upper floor with five windows and a balcony, a deep roof
    cx, cy, cw = 8, 58, 48
    rect(cx, cy, cw, 16, "wood")                                # upper floor
    for yy in range(cy + 1, cy + 16, 3):
        rect(cx, yy, cw, 1, "wood_d")
    rect(cx, cy + 16, cw, 18, "plaster")                        # lower floor
    rect(cx + 20, cy + 22, 8, 12, "wood_d")                     # the door
    rect(cx + 21, cy + 23, 6, 11, "wood")
    im.putpixel((cx + 25, cy + 29), P["bell"])
    for wx in (cx + 5, cx + 35):                                # the lower windows with shutters
        rect(wx - 2, cy + 22, 2, 7, "hat")
        rect(wx, cy + 22, 6, 7, "win")
        rect(wx + 6, cy + 22, 2, 7, "hat")
        rect(wx, cy + 25, 6, 1, "wood")
    rect(cx - 2, cy + 13, cw + 4, 2, "wood_d")                  # the balcony
    for xx in range(cx - 2, cx + cw + 2, 3):
        rect(xx, cy + 11, 1, 2, "wood_d")
    rect(cx - 2, cy + 10, cw + 4, 1, "wood_d")
    for k in range(5):                                          # the five windows (the slots: polka_ui.c draws them)
        wx = WIN_X0 + k * WIN_STEP
        rect(wx - 1, WIN_Y - 1, WIN_W + 2, WIN_H + 2, "wood_d")
        rect(wx, WIN_Y, WIN_W, WIN_H, "win")
        rect(wx, WIN_Y + WIN_H + 1, WIN_W, 1, "flower")         # flower boxes on the balcony rail
    roof = [(cx - 8, cy + 1), (cx + cw // 2, cy - 18), (cx + cw + 7, cy + 1)]
    d.polygon(roof, fill=P["roof"])
    d.polygon([(cx + cw // 2, cy - 18), (cx + cw + 7, cy + 1), (cx + cw // 2, cy + 1)], fill=P["roof_d"])
    rect(cx + cw // 2 - 3, cy - 6, 6, 5, "wood")                # the gable's little window
    rect(cx + cw // 2 - 2, cy - 5, 4, 3, "win")
    rect(cx + 37, cy - 18, 5, 12, "plaster")                    # the chimney
    rect(cx + 37, cy - 19, 5, 1, "wood_d")
    rect(cx - 1, cy + 34, cw + 2, 2, "wood_d")                  # the foundation

    if scene:
        cow(im, COW_X, COW_Y)
        couple(im, 58, 96)
        for k, (sx, sy) in enumerate([(SMOKE_X, SMOKE_Y), (SMOKE_X + 2, SMOKE_Y - 4), (SMOKE_X + 5, SMOKE_Y - 8)]):
            rect(sx, sy, 3 - (k == 0), 2, "smoke")
    return im


def couple(im, x, y, frame=0):
    """the couple, hand in hand: Lederhosen and Dirndl, the man's top left at (x, y), she 8 px to his right; frame 1:
    a step (the legs nearer each other)"""
    d = ImageDraw.Draw(im)
    P = PAL

    def rect(x, y, w, h, c):
        if w > 0 and h > 0:
            d.rectangle([x, y, x + w - 1, y + h - 1], fill=P[c])

    def man(x, y):
        rect(x, y, 5, 2, "hat")                                 # the hat and its feather
        rect(x + 1, y - 1, 3, 1, "hat")
        im.putpixel((x + 4, y - 2), P["white"])
        rect(x + 1, y + 2, 3, 3, "skin")
        rect(x, y + 5, 5, 5, "shirt")
        rect(x + 1, y + 5, 1, 5, "leder")                       # the braces
        rect(x + 3, y + 5, 1, 5, "leder")
        rect(x + 1, y + 7, 3, 1, "leder")
        rect(x, y + 10, 5, 4, "leder")                          # the Lederhosen
        for lx in ((x, x + 3) if not frame else (x + 1, x + 2)):
            rect(lx, y + 14, 2, 3, "skin")
            rect(lx, y + 16, 2, 1, "white")                     # socks
            rect(lx, y + 17, 2, 1, "black")
        rect(x + 5, y + 6, 1, 3, "shirt")                       # the arm to her

    def woman(x, y):
        rect(x, y, 5, 2, "hair")
        rect(x + 1, y + 2, 3, 3, "skin")
        rect(x - 1, y + 2, 1, 4, "hair")                        # the plait
        rect(x, y + 5, 5, 3, "shirt")
        rect(x, y + 7, 5, 2, "dirndl")                          # the bodice
        rect(x - 1, y + 9, 7, 6, "dirndl")                      # the skirt
        rect(x + 1, y + 9, 3, 5, "apron")
        for lx in ((x + 1, x + 3) if not frame else (x + 2, x + 2)):
            rect(lx, y + 15, 1, 2, "skin")
            rect(lx, y + 17, 1, 1, "black")
        rect(x - 1, y + 6, 1, 3, "shirt")                       # the arm to him

    man(x, y)
    woman(x + 8, y)


# the meter on the cow: 3 x 5 digits, the slash between
DIGITS = {
    "3": ["###", "..#", ".##", "..#", "###"], "4": ["#.#", "#.#", "###", "..#", "..#"],
    "6": ["###", "#..", "###", "#.#", "###"], "8": ["###", "#.#", "###", "#.#", "###"],
    "/": ["..#", "..#", ".#.", "#..", "#.."],
}


def meter_pixels(meter):
    """[(x, y), ..] picture pixels of the cow's spots for the meter (as polka_ui.c draws them)"""
    out = []
    for k, ch in enumerate(meter):
        for yy, row in enumerate(DIGITS[ch]):
            for xx, c in enumerate(row):
                if c == "#":
                    out.append((SPOT_X + 4 * k + xx, SPOT_Y + yy))
    return out


def rgb565(c):
    r, g, b = c
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)


# the sprites (v0.5): (name, w, h, the drawing at its origin); the box's top left in picture pixels is the drawing's
# origin minus (ox, oy)
COW_OX, COW_OY, COW_SW, COW_SH = 3, 5, 39, 23    # the cow's sprite: its body at (3, 5)
PPL_OX, PPL_OY, PPL_SW, PPL_SH = 1, 2, 15, 20    # the couple's: the man at (1, 2)


def sprite(kind, frame):
    im = Image.new("RGBA", (COW_SW, COW_SH) if kind == "cow" else (PPL_SW, PPL_SH), (0, 0, 0, 0))
    if kind == "cow":
        cow(im, COW_OX, COW_OY, frame)
    else:
        couple(im, PPL_OX, PPL_OY, frame)
    return im


def sprite_bytes(im, idx):
    """palette indices, 255 transparent"""
    w, h = im.size
    out = []
    for y in range(h):
        for x in range(w):
            r, g, b, a = im.getpixel((x, y))
            out.append(idx[(r, g, b)] if a else 255)
    return out


def header(im):
    idx = {PAL[n]: i for i, n in enumerate(NAMES)}
    px = [idx[im.getpixel((x, y))] for y in range(H) for x in range(W)]
    runs = []
    i = 0
    while i < len(px):                       # a byte: colour (5 bits), run - 1 (3 bits); 7: a byte more of run
        c, n = px[i], 1
        while i + n < len(px) and px[i + n] == c and n < 7 + 256:
            n += 1
        if n >= 8:
            runs += [c | 7 << 5, n - 8]
        else:
            runs.append(c | (n - 1) << 5)
        i += n
    L = ["/* generated by tools/gen_polka_art.py: Polka-FM's start screen, 120 x 120, shown at 2x */",
         f"#define POLKA_ART_W {W}", f"#define POLKA_ART_H {H}"]
    for k in ("SKY_STRIP", "WIN_X0", "WIN_Y", "WIN_W", "WIN_H", "WIN_STEP", "COW_X", "COW_Y", "SPOT_X", "SPOT_Y",
              "BUBBLE_X", "BUBBLE_Y", "SMOKE_X", "SMOKE_Y", "TEXT_X", "TEXT_Y", "BOTTLE_X", "BOTTLE_Y", "BOTTLE_STEP", "COW_OX", "COW_OY", "COW_SW", "COW_SH",
              "PPL_OX", "PPL_OY", "PPL_SW", "PPL_SH"):
        L.append(f"#define POLKA_ART_{k} {globals()[k]}")
    for n in ("sky0", "win", "lit", "white", "black", "wood_d", "smoke", "sky1", "grass", "snow"):
        L.append(f"#define POLKA_ART_{n.upper()} 0x{rgb565(PAL[n]):04X}u")
    L.append(f"static const uint16_t POLKA_ART_PAL[{len(NAMES)}] = {{" +
             ", ".join(f"0x{rgb565(PAL[n]):04X}" for n in NAMES) + "};")
    L.append(f"static const uint8_t POLKA_ART_RUNS[{len(runs)}] = {{")
    for k in range(0, len(runs), 24):
        L.append("    " + ", ".join(str(b) for b in runs[k:k + 24]) + ",")
    L.append("};")
    # the palette indices the village needs: the sky's (a cloud goes behind the mountains), the smoke's, the cloud's
    sky = [idx[PAL[n]] for n in ("sky0", "sky1", "sky2", "sky3", "sky4", "sky5", "sun")]
    L.append("#define POLKA_ART_SKYMASK 0x%08Xu" % sum(1 << i for i in set(sky)))
    for n in ("smoke", "snow", "white", "black", "wood", "wood_d", "lit", "grass_d"):
        L.append(f"#define POLKA_ART_I_{n.upper()} {idx[PAL[n]]}u")
    for kind, name in (("cow", "COW"), ("ppl", "PPL")):
        data = sprite_bytes(sprite(kind, 0), idx) + sprite_bytes(sprite(kind, 1), idx)
        L.append(f"static const uint8_t POLKA_ART_{name}[2][{len(data) // 2}] = {{{{")
        half = len(data) // 2
        for f in range(2):
            d = data[f * half:(f + 1) * half]
            for k in range(0, len(d), 32):
                L.append("    " + ", ".join(str(b) for b in d[k:k + 32]) + ",")
            L.append("}, {" if f == 0 else "}};")
    return "\n".join(L) + "\n", len(runs)


def preview(im, meter="4/4", slots="00000", sel=0):
    im = im.copy()
    for (x, y) in meter_pixels(meter):
        im.putpixel((x, y), PAL["black"])
    for k in range(5):
        c = PAL["lit"] if slots[k] == "1" else PAL["win"]
        for yy in range(WIN_H):
            for xx in range(WIN_W):
                im.putpixel((WIN_X0 + k * WIN_STEP + xx, WIN_Y + yy), c)
        if k == sel:
            for xx in range(WIN_W):
                im.putpixel((WIN_X0 + k * WIN_STEP + xx, WIN_Y + WIN_H), PAL["white"])
    return im


def cow_sprite(spots=True):
    """the cow alone on a transparent background, 40 x 26 (the installer page's progress bar)"""
    im = Image.new("RGBA", (40, 26), (0, 0, 0, 0))
    cow(im, 4, 6)
    if spots:
        for (x, y, w, h) in ((8, 8, 4, 3), (14, 12, 3, 4), (20, 7, 3, 2), (10, 14, 2, 2)):
            for yy in range(h):
                for xx in range(w):
                    im.putpixel((x + xx, y + yy), PAL["black"] + (255,))
    return im


def main(argv):
    im = draw()
    assert len(set(im.get_flattened_data() if hasattr(im, 'get_flattened_data') else im.getdata()) - set(PAL.values())) == 0, "a colour off the palette"
    if argv and argv[0] == "--cow":
        scale = int(argv[2]) if len(argv) > 2 else 1
        cow_sprite().resize((40 * scale, 26 * scale), Image.NEAREST).save(argv[1])
        return
    if argv and argv[0] == "--png":
        out, scale, meter, slots = Path(argv[1]), 1, "4/4", "00000"
        a = argv[2:]
        while a:
            if a[0] == "--scale":
                scale = int(a[1])
            elif a[0] == "--meter":
                meter = a[1]
            elif a[0] == "--slots":
                slots = a[1]
            a = a[2:]
        p = preview(im, meter, slots)
        p.resize((W * scale, H * scale), Image.NEAREST).save(out)
        return
    text, n = header(draw(scene=False))
    Path(argv[0]).write_text(text)
    print(f"polka art: {W} x {H}, {len(NAMES)} colours, {n} B of runs -> {argv[0]}")


if __name__ == "__main__":
    main(sys.argv[1:])
