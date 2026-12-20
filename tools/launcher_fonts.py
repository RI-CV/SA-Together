#!/usr/bin/env python3
"""
Adds the Spanish letters to the launcher's fonts (src/launcher/res/fonts): they came with the Latin and Russian letters of
the game's own fonts, without accents, n with a tilde, the opening marks and the low line.

    python tools/launcher_fonts.py            write the missing letters into the fonts
    python tools/launcher_fonts.py --check    exit code 1 when one is missing

A letter is its plain one with a mark drawn above it in the style of the font; the opening marks are the closing ones
turned over. A letter already there is left as it is. Needs fontTools (pip install fonttools), only to write.
"""
import sys
from pathlib import Path

from fontTools.pens.recordingPen import DecomposingRecordingPen
from fontTools.pens.transformPen import TransformPen
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.ttLib import TTFont

FONTS = Path(__file__).resolve().parent.parent / "src" / "launcher" / "res" / "fonts"
ACUTE, TILDE, DOTS = "acute", "tilde", "dots"
MARKED = {"á": ("a", ACUTE), "é": ("e", ACUTE), "í": ("i", ACUTE), "ó": ("o", ACUTE), "ú": ("u", ACUTE), "ü": ("u", DOTS),
          "ñ": ("n", TILDE), "Á": ("A", ACUTE), "É": ("E", ACUTE), "Í": ("I", ACUTE), "Ó": ("O", ACUTE), "Ú": ("U", ACUTE),
          "Ü": ("U", DOTS), "Ñ": ("N", TILDE)}
TURNED = {"¿": "?", "¡": "!"}

# font units (1000 to the em): the gap over the letter, the mark's height and its stroke. `mark`: how its ends look
STYLE = {
    "sa-gothic": {"gap": 45, "gap_caps": 14, "h": 135, "stroke": 62, "mark": "blade"},
    "sa-menu": {"gap": 75, "gap_caps": 75, "h": 190, "stroke": 190, "mark": "block"},
    "sa-text": {"gap": 60, "gap_caps": 45, "h": 160, "stroke": 125, "mark": "round"},
    "sa-pricedown": {"gap": 32, "gap_caps": 32, "h": 110, "stroke": 120, "mark": "block"},
}


def polygon(pen, points):
    pen.moveTo(points[0])
    for p in points[1:]:
        pen.lineTo(p)
    pen.closePath()


def draw_mark(pen, kind, style, cx, y, width):
    """The mark over a letter `width` wide whose middle is cx; its foot at y."""
    h, s, look = style["h"], style["stroke"], style["mark"]
    if kind == ACUTE:
        lean = h * (0.9 if look != "blade" else 0.8)
        if look == "blade":  # the pen's stroke: thin at the foot, wide at the head
            polygon(pen, [(cx - lean / 2 - s * .15, y), (cx + lean / 2 - s * .6, y + h * .86), (cx + lean / 2 + s * .2, y + h),
                          (cx + lean / 2 + s * .6, y + h * .78), (cx - lean / 2 + s * .25, y)])
        else:
            polygon(pen, [(cx - lean / 2 - s / 2, y), (cx + lean / 2 - s / 2, y + h), (cx + lean / 2 + s / 2, y + h),
                          (cx - lean / 2 + s / 2, y)])
    elif kind == DOTS:
        d = min(h, {"blade": 100, "round": 150, "block": 175}[look] if h > 120 else h)
        apart = max(d * .78, width * .22)
        for x in (cx - apart, cx + apart):
            if look == "blade":
                polygon(pen, [(x - d / 2, y + d / 2), (x, y + d), (x + d / 2, y + d / 2), (x, y)])
            elif look == "block":
                polygon(pen, [(x - d / 2, y), (x - d / 2, y + d), (x + d / 2, y + d), (x + d / 2, y)])
            else:
                r, k, m = d / 2, d / 2 * .414, y + d / 2
                pen.moveTo((x, m + r))
                for a, b in (((x + k, m + r), None), ((x + r, m + k), (x + r, m)), ((x + r, m - k), None), ((x + k, m - r), (x, m - r)),
                             ((x - k, m - r), None), ((x - r, m - k), (x - r, m)), ((x - r, m + k), None), ((x - k, m + r), (x, m + r))):
                    if b is None:
                        first = a
                    else:
                        pen.qCurveTo(first, a, b)
                pen.closePath()
    else:  # a wave: up, down, its thickness t the same along it
        w = min(max(width * .62, h * 1.9), width * .95)
        t, x0, x1 = h * .5, cx - w / 2, cx + w / 2
        if look == "block":  # the fonts of straight cuts: two steps joined by a slope
            polygon(pen, [(x0, y), (x0, y + h * .55), (x0 + w * .12, y + h), (cx - w * .02, y + h), (cx + w * .14, y + t),
                          (x1 - w * .2, y + t), (x1 - w * .2, y + h), (x1, y + h), (x1, y + h * .45), (x1 - w * .12, y),
                          (cx + w * .02, y), (cx - w * .14, y + h - t), (x0 + w * .2, y + h - t), (x0 + w * .2, y)])
        else:
            lift = h - t
            pen.moveTo((x0, y))
            pen.lineTo((x0, y + t * .7))
            pen.qCurveTo((x0 + w * .12, y + h), (x0 + w * .30, y + h))
            pen.qCurveTo((cx - w * .08, y + h), (cx, y + t + lift * .5))
            pen.qCurveTo((cx + w * .12, y + t), (cx + w * .22, y + t))
            pen.qCurveTo((x1 - w * .06, y + t), (x1, y + h))
            pen.lineTo((x1, y + h - t * .7))
            pen.qCurveTo((x1 - w * .12, y), (x1 - w * .30, y))
            pen.qCurveTo((cx + w * .08, y), (cx, y + lift * .5))
            pen.qCurveTo((cx - w * .12, y + h - t), (cx - w * .22, y + h - t))
            pen.qCurveTo((x0 + w * .06, y + h - t), (x0, y))
            pen.closePath()


def contours(glyphs, name):
    """The outline of a glyph as lists of pen calls, one per contour, each with its box's lowest and highest y."""
    rec = DecomposingRecordingPen(glyphs)
    glyphs[name].draw(rec)
    out = []
    for op, args in rec.value:
        if op == "moveTo":
            out.append([])
        out[-1].append((op, args))
    return [(c, [p for _, a in c for p in a if p]) for c in out]


def replay(pen, contour):
    for op, args in contour:
        getattr(pen, op)(*args)


def add(path):
    font = TTFont(path)
    style, cmap = STYLE[path.stem], font.getBestCmap()
    glyphs, glyf, hmtx = font.getGlyphSet(), font["glyf"], font["hmtx"]
    caps_only = cmap[ord("a")] == cmap[ord("A")]
    added = {}
    for ch, (base, kind) in MARKED.items():
        if ord(ch) in cmap:
            continue
        parts = contours(glyphs, cmap[ord(base)])
        if base == "i" and not caps_only:  # without its dot: the part that starts over the others
            parts.sort(key=lambda p: min(y for _, y in p[1]))
            parts = parts[:-1]
        pts = [p for _, ps in parts for p in ps]
        left, right, top = min(x for x, _ in pts), max(x for x, _ in pts), max(y for _, y in pts)
        pen = TTGlyphPen(None)
        for c, _ in parts:
            replay(pen, c)
        gap = style["gap_caps"] if base.isupper() or caps_only else style["gap"]
        draw_mark(pen, kind, style, (left + right) / 2, top + gap, right - left)
        added[ch] = (pen.glyph(dropImpliedOnCurves=False), hmtx[cmap[ord(base)]][0])
    for ch, closing in TURNED.items():
        if ord(ch) in cmap:
            continue
        name = cmap[ord(closing)]
        g, pen = glyf[name], TTGlyphPen(None)
        # turned over and let down by a little: its dot stands at the height of the small letters
        drop = 0 if caps_only else round((g.yMax - g.yMin) * .16)
        turn = TransformPen(pen, (-1, 0, 0, -1, g.xMin + g.xMax, g.yMin + g.yMax - drop))
        glyphs[name].draw(turn)
        added[ch] = (pen.glyph(), hmtx[name][0])
    if ord("_") not in cmap:  # gta_sa.exe
        n, pen = glyf[cmap[ord("n")]], TTGlyphPen(None)
        polygon(pen, [(n.xMin, -110), (n.xMin, -40), (n.xMax, -40), (n.xMax, -110)])
        added["_"] = (pen.glyph(), hmtx[cmap[ord("n")]][0])
    for ch, (glyph, advance) in added.items():
        name = f"uni{ord(ch):04X}"
        font.setGlyphOrder(font.getGlyphOrder() + [name])
        glyf.glyphs[name] = glyph
        glyph.recalcBounds(glyf)
        hmtx[name] = (advance, getattr(glyph, "xMin", 0))
        for table in font["cmap"].tables:
            if table.isUnicode():
                table.cmap[ord(ch)] = name
    if added:
        font.save(path)
    return "".join(added)


if __name__ == "__main__":
    missing = False
    for stem in STYLE:
        path = FONTS / f"{stem}.ttf"
        if "--check" in sys.argv:
            lack = [c for c in (*MARKED, *TURNED, "_") if ord(c) not in TTFont(path).getBestCmap()]
            missing |= bool(lack)
            print(stem, "lacks " + "".join(lack) if lack else "ok")
        else:
            print(stem, "+", add(path) or "nothing")
    sys.exit(missing)
