#!/usr/bin/env python3
"""Bake the glyph atlases the C game loads (no font code in C).

atlas_<cw>x<ch>.raw: "ATL1" + u32 cw, ch, n, then n glyphs of cw*ch bytes (0/255). Glyphs 0..94 are the
printable ASCII characters 32..126 (index = code - 32); then the box-drawing and block glyphs the HUD uses and
the strokes, in the order of GLYPHS below (src/grid.h names them: GLYPH_BOX_H .. GLYPH_PAPER).
DejaVu Sans Mono Bold, 1-bit (Pillow fontmode "1": every lit pixel fully lit, no grey edges) like src/ascii_core.py
in pixel-story-project; cells below 6x12 are too small for hinting, so they are drawn at 4x and thresholded at 35 % ink.
"""
import os, struct
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "assets")
MONO = "/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf"
SIZES = ((2, 4), (3, 6), (4, 8), (6, 12), (12, 24), (24, 48))
# the hero, figures, the hero at 12x24, world cells, HUD text, letters of the 3D picture
GLYPHS = [chr(c) for c in range(32, 127)] + list("\u2500\u2502\u250c\u2510\u2514\u2518") + \
         [chr(c) for c in range(0x2581, 0x2589)] + ["stroke |", "stroke /", "stroke \\", "paper"]
#        ─ │ ┌ ┐ └ ┘ then ▁ ▂ ▃ ▄ ▅ ▆ ▇ █ then | / \ heavy and joined, no ink


def box_glyph(name, cw, ch):
    """Box-drawing glyphs are drawn geometrically so lines meet across cells (the font's leave a gap)."""
    im = Image.new("L", (cw, ch), 0)
    d = ImageDraw.Draw(im)
    t = max(1, cw // 6)
    x0, y0 = (cw - t) // 2, (ch - t) // 2          # the line's left/top edge through the cell centre
    h = (0, y0, cw - 1, y0 + t - 1)                 # full-width horizontal
    v = (x0, 0, x0 + t - 1, ch - 1)                 # full-height vertical
    right = (x0, y0, cw - 1, y0 + t - 1)
    left = (0, y0, x0 + t - 1, y0 + t - 1)
    down = (x0, y0, x0 + t - 1, ch - 1)
    up = (x0, 0, x0 + t - 1, y0 + t - 1)
    parts = {"h": [h], "v": [v], "tl": [right, down], "tr": [left, down], "bl": [right, up], "br": [left, up]}
    for box in parts[name]:
        d.rectangle(box, fill=255)
    return im


BOX = {"\u2500": "h", "\u2502": "v", "\u250c": "tl", "\u2510": "tr", "\u2514": "bl", "\u2518": "br"}


def stroke_glyph(name, cw, ch):
    """| / \\ from one edge of the cell to the other and two thirds of a fine cell wide, so a line of them has no
    gaps (the font's leave a third of the height empty)."""
    im = Image.new("L", (cw, ch), 0)
    width = max(2, cw // 5)
    free = cw - width
    for y in range(ch):
        up = (ch - 1 - y) / (ch - 1)
        x0 = round({"|": 0.5, "/": up, "\\": 1 - up}[name] * free - 0.01)
        ImageDraw.Draw(im).rectangle((x0, y, x0 + width - 1, y), fill=255)
    return im


def atlas(cw, ch):
    ss = 1 if cw >= 6 else 4
    size = max(4, round(cw / 0.602)) * ss                      # DejaVu Sans Mono advance is 0.602 em
    f = ImageFont.truetype(MONO, size)
    asc, desc = f.getmetrics()
    base = (ch * ss - (asc + desc)) // 2 + asc
    x = (cw * ss - f.getlength("M")) / 2
    out = bytearray()
    for glyph in GLYPHS:
        if glyph in BOX:
            out += box_glyph(BOX[glyph], cw, ch).tobytes()
            continue
        if glyph.startswith("stroke "):
            out += stroke_glyph(glyph[-1], cw, ch).tobytes()
            continue
        if glyph == "paper":
            out += bytes(cw * ch)
            continue
        im = Image.new("L", (cw * ss, ch * ss), 0)
        d = ImageDraw.Draw(im); d.fontmode = "1" if ss == 1 else "L"
        d.text((x, base), glyph, font=f, fill=255, anchor="ls")
        if ss > 1:
            im = im.resize((cw, ch), Image.BOX).point(lambda v: 255 if v >= 90 else 0)
        out += im.tobytes()
    path = os.path.join(OUT, "atlas_%dx%d.raw" % (cw, ch))
    with open(path, "wb") as fh:
        fh.write(b"ATL1" + struct.pack("<III", cw, ch, len(GLYPHS)) + out)
    return path


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    for cw, ch in SIZES:
        print(atlas(cw, ch))
