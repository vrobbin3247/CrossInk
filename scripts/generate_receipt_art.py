#!/usr/bin/env python3
"""Generate the reading receipts' art and small fonts (needs Pillow).

    python3 scripts/generate_receipt_art.py

Writes src/activities/boot_sleep/receipt/ReceiptAssets.h. Art is drawn in page coordinates on a
480 x 800 page and cropped, so each picture remembers where it goes. All six designs share the
same few 1-bit, Latin-only fonts; text those cannot show falls back to the UI font on the device.
"""

import math
import random
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = Path(__file__).resolve().parent.parent
SOURCES = ROOT / "lib/EpdFont/builtinFonts/source"
OUT = ROOT / "src/activities/boot_sleep/receipt/ReceiptAssets.h"
SS = 4  # art is drawn at 4x and thresholded, so curves stay smooth in one bit
PAGE = (480, 800)

LATIN = ((0x20, 0x7E), (0xA0, 0x17F), (0x2010, 0x2027), (0x20AC, 0x20AC), (0xFFFD, 0xFFFD))
ASCII = ((0x20, 0x7E),)
NUMERALS = ((0x20, 0x20), (0x30, 0x39), (0x69, 0x69), (0x6D, 0x6E))  # digits and "min"
FONTS = (
    ("boldFont", "ChareInk7/ChareInk7-Bold.ttf", 21, LATIN),
    ("italicFont", "ChareInk7/ChareInk7-Italic.ttf", 18, LATIN),
    ("scriptFont", "Bitter/Bitter-BoldItalic.ttf", 23, LATIN),
    ("bigFont", "Inter/Inter-UI-800.ttf", 40, ASCII),
    ("numeralFont", "Bitter/Bitter-Bold.ttf", 60, NUMERALS),
    ("stampFont", "Inter/Inter-UI-800.ttf", 21, ASCII),
)


OVERSAMPLE = 8
INK_THRESHOLD = 105  # Coverage, out of 255, at which a pixel is inked.


def font(path, size):
    return ImageFont.truetype(str(SOURCES / path), size)


class Pen:
    """Draws on a 4x layer, in page pixels from the given origin."""

    def __init__(self, d, ox=0, oy=0):
        self.d, self.ox, self.oy = d, ox, oy

    def _p(self, x, y):
        return ((x + self.ox) * SS, (y + self.oy) * SS)

    def _box(self, box):
        return [*self._p(box[0], box[1]), *self._p(box[2], box[3])]

    def ellipse(self, box, on=255, width=0):
        if width:
            self.d.ellipse(self._box(box), outline=on, width=int(width * SS))
        else:
            self.d.ellipse(self._box(box), fill=on)

    def rect(self, box, on=255, r=0):
        self.d.rounded_rectangle(self._box(box), radius=r * SS, fill=on)

    def poly(self, pts, on=255):
        self.d.polygon([self._p(x, y) for x, y in pts], fill=on)

    def line(self, pts, width, on=255):
        self.d.line([self._p(x, y) for x, y in pts], fill=on, width=int(width * SS), joint="curve")
        r = width / 2
        for x, y in (pts[0], pts[-1]):
            self.ellipse((x - r, y - r, x + r, y + r), on)

    def arc(self, box, a0, a1, width, on=255):
        self.d.arc(self._box(box), a0, a1, fill=on, width=int(width * SS))


class Sheet:
    """A page sized ink layer: 255 is ink, whatever colour the device paints it."""

    def __init__(self):
        self.img = Image.new("L", (PAGE[0] * SS, PAGE[1] * SS), 0)
        self.d = ImageDraw.Draw(self.img)

    def icon(self, fn, cx, cy, w, h, on=255):
        layer = Image.new("L", self.img.size, 0)
        fn(Pen(ImageDraw.Draw(layer), cx - w / 2, cy - h / 2))
        self.img.paste(on, (0, 0), layer)

    def text(self, x, y, s, path, size, anchor="ms", on=255):
        self.d.text((x * SS, y * SS), s, font=font(path, size * SS), anchor=anchor, fill=on)

    def spaced(self, cx, y, s, path, size, gap):
        f = font(path, size * SS)
        total = sum(f.getlength(c) for c in s) / SS + gap * (len(s) - 1)
        x = cx - total / 2
        for c in s:
            self.text(x, y, c, path, size, "ls")
            x += f.getlength(c) / SS + gap

    def arc_text(self, cx, cy, radius, s, path, size, gap):
        """Lettering bent over the top of a circle."""
        f = font(path, size * SS)
        widths = [f.getlength(c) / SS + gap for c in s]
        angle = -sum(widths) / 2 / radius
        for c, w in zip(s, widths):
            angle += w / 2 / radius
            box = size * SS * 3
            layer = Image.new("L", (box, box), 0)
            ImageDraw.Draw(layer).text((box / 2, box / 2), c, font=f, anchor="mm", fill=255)
            layer = layer.rotate(-math.degrees(angle), resample=Image.BICUBIC)
            x = (cx + radius * math.sin(angle)) * SS
            y = (cy - radius * math.cos(angle)) * SS
            self.img.paste(255, (int(x - box / 2), int(y - box / 2)), layer)
            angle += w / 2 / radius

    def mono(self):
        return self.img.resize(PAGE, Image.BOX).point(lambda v: 255 if v > 115 else 0)


# ---------------------------------------------------------------- icons, drawn in their own box


def ic_book(p):  # 64 x 40
    for side in (-1, 1):
        x = lambda v: 32 + side * v
        p.line([(x(0), 9), (x(14), 3), (x(29), 7), (x(29), 33), (x(14), 29), (x(0), 37)], 3)
        for yy in (14, 20):
            p.line([(x(7), yy), (x(14), yy - 2), (x(22), yy)], 1.6)
    p.line([(32, 9), (32, 37)], 3)


def ic_spark(size):  # four-point star in a size x size box
    k = size / 20
    points = [(10, 0), (12, 8), (20, 10), (12, 12), (10, 20), (8, 12), (0, 10), (8, 8)]
    return lambda p: p.poly([(x * k, y * k) for x, y in points])


def ic_sprig(mirror):  # 90 x 30
    def draw(p):
        m = (lambda x: 90 - x) if mirror else (lambda x: x)
        p.line([(m(2), 22), (m(30), 17), (m(60), 14), (m(88), 6)], 2)
        for i, x in enumerate(range(14, 80, 14)):
            y = 20 - i * 2.4
            dy = -9 if i % 2 == 0 else 9
            p.poly([(m(x), y), (m(x + 6), y + dy * 0.9), (m(x + 16), y + dy), (m(x + 10), y + dy * 0.25)])
        p.ellipse((min(m(83), m(90)), 2, max(m(83), m(90)), 9))

    return draw


def ic_cup(p):  # 100 x 96
    for x in (34, 50, 66):
        p.line([(x, 34), (x - 5, 26), (x + 4, 17), (x - 2, 6)], 3.5)
    p.poly([(18, 44), (78, 44), (72, 76), (64, 84), (32, 84), (24, 76)])
    p.arc((64, 48, 92, 72), 270, 120, 6)
    p.rect((8, 86, 90, 92), r=3)
    p.ellipse((40, 56, 56, 72), on=0)
    p.ellipse((47, 53, 61, 67))


def ic_owl(p):  # 90 x 90
    p.poly([(14, 4), (32, 18), (58, 18), (76, 4), (76, 40), (14, 40)])
    p.ellipse((10, 14, 80, 86))
    for x in (30, 60):
        p.ellipse((x - 15, 24, x + 15, 54), on=0)
        p.arc((x - 9, 31, x + 9, 47), 20, 160, 3.5)
    p.poly([(39, 50), (51, 50), (45, 62)], on=0)
    for y, xs in ((68, (33, 45, 57)), (77, (39, 51))):
        for x in xs:
            p.arc((x - 6, y - 7, x + 6, y + 3), 20, 160, 2.2, on=0)


def ic_bean(p):  # 30 x 30
    p.ellipse((4, 2, 26, 28))
    p.line([(17, 3), (13, 10), (17, 19), (13, 27)], 2.6, on=0)


def ic_mortar(p):  # 80 x 70
    p.line([(58, 4), (38, 30)], 9)
    p.poly([(8, 30), (72, 30), (66, 50), (54, 60), (26, 60), (14, 50)])
    p.rect((4, 26, 76, 34), r=3)
    p.rect((22, 62, 58, 68), r=2)
    for x in (26, 40, 54):
        p.ellipse((x - 3, 42, x + 3, 48), on=0)


def ic_bottle(p):  # 30 x 44
    p.rect((9, 0, 21, 7), r=1)
    p.rect((11, 7, 19, 12))
    p.rect((3, 11, 27, 43), r=6)
    p.rect((7, 22, 23, 35), on=0)
    p.line([(15, 25), (15, 32)], 2.4)
    p.line([(11.5, 28.5), (18.5, 28.5)], 2.4)


def cat_ears(p, on, grow):
    p.poly([(14 - grow, 34), (15 - grow, 3 - grow), (33 + grow, 18)], on)
    p.poly([(35 - grow, 18), (53 + grow, 3 - grow), (54 + grow, 34)], on)

def ic_cat(p):  # 120 x 62, curled up asleep, facing us
    # Body: a high round back with a flat base.
    p.ellipse((34, 10, 112, 72))
    p.rect((0, 60, 120, 80), on=0)
    p.rect((48, 44, 98, 60), r=6)
    # A haunch line, so the back is not one blob.
    p.arc((70, 28, 112, 72), 185, 275, 2.2, on=0)
    # Head, cut clear of the body by a thin gap.
    cat_ears(p, 0, 3)
    p.ellipse((9, 11, 59, 58), on=0)
    cat_ears(p, 255, 0)
    p.ellipse((12, 14, 56, 55))
    p.poly([(18, 17), (19, 10), (26, 17)], on=0)
    p.poly([(42, 17), (49, 10), (50, 17)], on=0)
    for x in (24, 44):
        p.arc((x - 6, 27, x + 6, 37), 20, 160, 2.6, on=0)
    p.poly([(31, 39), (37, 39), (34, 43)], on=0)
    p.line([(34, 43), (31, 46), (28, 45)], 1.6, on=0)
    p.line([(34, 43), (37, 46), (40, 45)], 1.6, on=0)
    for y0, y1 in ((41, 39), (46, 48)):
        p.line([(17, y0), (1, y1)], 1.4)
        p.line([(17, y0), (12, y0 - (y0 - y1) * 0.3)], 1.6, on=0)
    # Tail wrapped round the front, its tip by the chin.
    tail = [(105, 40), (112, 50), (106, 57), (88, 56), (68, 55), (47, 55)]
    p.line(tail, 14, on=0)
    p.line(tail, 9)


def ic_train(p):  # 150 x 74
    p.rect((88, 14, 138, 54), r=3)
    p.rect((82, 6, 144, 15), r=2)
    for x in (95, 118):
        p.rect((x, 22, x + 14, 36), on=0, r=2)
    p.rect((22, 28, 90, 54), r=12)
    p.rect((34, 10, 48, 30))
    p.poly([(28, 2), (54, 2), (48, 12), (34, 12)])
    p.ellipse((58, 18, 76, 34))
    p.poly([(22, 46), (2, 64), (28, 64)])
    for x, r in ((46, 11), (76, 11), (116, 15)):
        p.ellipse((x - r - 2, 58 - r - 2, x + r + 2, 58 + r + 2), on=0)
        p.ellipse((x - r, 58 - r, x + r, 58 + r))
        p.ellipse((x - 3, 55, x + 3, 61), on=0)
    p.line([(46, 58), (116, 58)], 2.4)
    p.line([(0, 73), (150, 73)], 2)


def ic_crescent(size):
    k = size / 90

    def draw(p):
        p.ellipse((4 * k, 4 * k, 86 * k, 86 * k))
        p.ellipse((28 * k, -6 * k, 100 * k, 66 * k), on=0)

    return draw


def ic_cloud(p):  # 90 x 34
    p.ellipse((4, 12, 34, 34))
    p.ellipse((20, 0, 60, 34))
    p.ellipse((46, 8, 86, 34))


def ic_clip(p):  # 150 x 56
    p.arc((48, 2, 102, 56), 180, 360, 5)
    p.poly([(12, 26), (138, 26), (150, 52), (0, 52)])
    p.rect((20, 32, 130, 35), on=0)


# ---------------------------------------------------------------- pictures, in page coordinates

SERIF_BOLD = "Bitter/Bitter-Bold.ttf"
SERIF_BOLD_ITALIC = "Bitter/Bitter-BoldItalic.ttf"
SANS_HEAVY = "Inter/Inter-UI-800.ttf"


def night_owl_header():
    s = Sheet()
    s.icon(ic_owl, 118, 122, 90, 90)
    s.icon(ic_cup, 364, 120, 100, 96)
    s.text(240, 102, "Night", SERIF_BOLD_ITALIC, 34)
    s.text(240, 134, "Owl", SERIF_BOLD_ITALIC, 34)
    s.spaced(240, 162, "CAFÉ", SANS_HEAVY, 18, 6)
    return s.mono()


def clip_art():
    s = Sheet()
    s.icon(ic_clip, 240, 34, 150, 56)
    return s.mono()


def bookshop_header():
    s = Sheet()
    s.arc_text(240, 300, 246, "THE CORNER BOOKSHOP", SERIF_BOLD, 24, 2)
    s.icon(ic_book, 240, 112, 64, 40)
    for side in (-1, 1):
        s.icon(ic_spark(20), 240 + side * 62, 104, 20, 20)
        s.icon(lambda p: p.ellipse((0, 0, 5, 5)), 240 + side * 86, 120, 5, 5)
    return s.mono()


def apothecary_header():
    s = Sheet()
    s.icon(ic_mortar, 240, 72, 80, 70)
    s.icon(ic_sprig(True), 122, 78, 90, 30)
    s.icon(ic_sprig(False), 358, 78, 90, 30)
    s.arc_text(240, 728, 600, "DR. MARGINALIA'S", SERIF_BOLD, 23, 3)
    s.text(240, 178, "Apothecary of Tales", SERIF_BOLD_ITALIC, 30)
    s.icon(lambda p: p.rect((0, 0, 324, 1)), 240, 192, 324, 1)
    return s.mono()


def library_header():
    s = Sheet()
    s.icon(ic_book, 70, 58, 64, 40)
    s.text(290, 46, "PUBLIC LIBRARY", SANS_HEAVY, 25)
    s.text(290, 80, "of Small Hours", SERIF_BOLD_ITALIC, 27)
    return s.mono()


def train_window():
    """White on black: stars, moon, hills, the engine and the name of the line."""
    s = Sheet()
    rng = random.Random(11)
    for _ in range(26):
        x, y = rng.randrange(40, 440), rng.randrange(38, 110)
        s.icon(lambda p: p.rect((0, 0, 1.6, 1.6)), x, y, 2, 2)
    s.icon(ic_crescent(46), 414, 62, 46, 46)
    hills = [(28, 160), (92, 122), (150, 158), (214, 118), (300, 172), (366, 126), (452, 172)]
    s.d.line([(x * SS, y * SS) for x, y in hills], fill=255, width=2 * SS)
    for dx, dy in ((-5, 0), (5, 0), (0, -5), (0, 5), (-4, -4), (4, 4), (-4, 4), (4, -4)):
        s.icon(ic_train, 240 + dx, 148 + dy, 150, 74, on=0)
    s.icon(ic_train, 240, 148, 150, 74)
    s.d.line((28 * SS, 186 * SS, 452 * SS, 186 * SS), fill=255, width=2 * SS)
    for x in range(34, 450, 16):
        s.d.line((x * SS, 188 * SS, (x - 4) * SS, 190 * SS), fill=255, width=2 * SS)
    for cx, cy, r in ((214, 101, 6), (234, 94, 9), (262, 90, 12)):
        s.d.ellipse([(cx - r) * SS, (cy - r) * SS, (cx + r) * SS, (cy + r) * SS], outline=255, width=2 * SS)
    s.spaced(206, 68, "THE NIGHT EXPRESS", SANS_HEAVY, 27, 1)
    return s.mono()


def moon_sky():
    s = Sheet()
    s.icon(ic_crescent(90), 382, 66, 90, 90)
    s.icon(ic_cloud, 424, 100, 90, 34)
    return s.mono()


def moon_title():
    s = Sheet()
    s.text(240, 196, "The Moon's Tab", SERIF_BOLD_ITALIC, 36)
    return s.mono()


def sleeper(x, y, sizes):
    s = Sheet()
    for i, (dx, size) in enumerate(sizes):
        s.text(x + dx, y - i * 14, "z", SERIF_BOLD_ITALIC, size)
    return s.mono()


def cat():
    s = Sheet()
    s.icon(ic_cat, 60, 31, 120, 62)
    return s.mono()


def small(fn, size):
    s = Sheet()
    s.icon(fn, size / 2, size / 2, size, size)
    return s.mono()


def bean(angle):
    s = Sheet()
    s.icon(ic_bean, 15, 15, 30, 30)
    return s.mono().crop((0, 0, 30, 30)).rotate(angle, resample=Image.BICUBIC).point(lambda v: 255 if v > 118 else 0)


def pack(img):
    """Rows packed across byte boundaries, most significant bit first, set bits are ink."""
    w, h = img.size
    data = bytearray((w * h + 7) // 8)
    for i, value in enumerate(img.getdata()):
        if value:
            data[i // 8] |= 0x80 >> (i % 8)
    return data


def byte_rows(data):
    return "\n".join("    " + " ".join(f"0x{b:02X}," for b in data[i : i + 19]) for i in range(0, len(data), 19))


def byte_rows(data):
    return "\n".join("    " + " ".join(f"0x{b:02X}," for b in data[i : i + 19]) for i in range(0, len(data), 19))


def art(name, img, at_origin=False):
    """Crops to the ink. `at_origin` art is placed by the caller; the rest remembers its page position."""
    box = img.getbbox()
    cut = img.crop(box)
    x, y = (0, 0) if at_origin else box[:2]
    return (
        f"inline constexpr uint8_t {name}Bits[] = {{\n{byte_rows(pack(cut))}\n}};\n"
        f"inline constexpr Art {name} = {{{name}Bits, {cut.width}, {cut.height}, {x}, {y}}};\n"
    )


def build_font(name, path, size, intervals):
    """Glyphs come from the unhinted outline drawn 8x and shrunk. Pillow's own 1-bit drawing
    snaps each letter to whole pixels and leaves gaps inside words."""
    face = font(path, size)
    large = font(path, size * OVERSAMPLE)
    ascent, descent = face.getmetrics()
    margin, side = 2 * size, 5 * size
    bitmap, glyphs, spans, index = bytearray(), [], [], 0
    for first, last in intervals:
        spans.append(f"    {{0x{first:X}, 0x{last:X}, {index}}},")
        for cp in range(first, last + 1):
            char = chr(cp)
            canvas = Image.new("L", (side * OVERSAMPLE, side * OVERSAMPLE), 0)
            ImageDraw.Draw(canvas).text(
                (margin * OVERSAMPLE, (side - margin) * OVERSAMPLE), char, font=large, anchor="ls", fill=255
            )
            small = canvas.resize((side, side), Image.BOX).point(lambda v: 255 if v >= INK_THRESHOLD else 0)
            ink = small.getbbox()
            w = h = left = top = 0
            data = b""
            if ink:
                w, h = ink[2] - ink[0], ink[3] - ink[1]
                left, top = ink[0] - margin, side - margin - ink[1]
                data = pack(small.crop(ink))
            advance = round(large.getlength(char) * 16 / OVERSAMPLE)  # 12.4 fixed point.
            glyphs.append(f"    {{{w}, {h}, {advance}, {left}, {top}, {len(data)}, {len(bitmap)}}},")
            bitmap += data
            index += 1
    rows = "\n".join(glyphs)
    return (
        f"inline constexpr uint8_t {name}Bitmaps[] = {{\n{byte_rows(bitmap)}\n}};\n"
        f"inline constexpr EpdGlyph {name}Glyphs[] = {{\n{rows}\n}};\n"
        f"inline constexpr EpdUnicodeInterval {name}Intervals[] = {{\n" + "\n".join(spans) + "\n};\n"
        f"inline constexpr EpdFontData {name} = {{{name}Bitmaps, {name}Glyphs, {name}Intervals, {len(intervals)}, "
        f"{ascent + descent}, {ascent}, {-descent}, false}};\n"
    )


def main():
    clip_ink = clip_art()
    parts = [
        "// Generated by scripts/generate_receipt_art.py. Do not edit.",
        "#pragma once",
        "#include <EpdFontData.h>",
        "",
        "#include <cstdint>",
        "",
        "// clang-format off",
        "namespace receipt_art {",
        "struct Art {\n  const uint8_t* bits;\n  uint16_t width, height;\n  int16_t x, y;\n};",
        art("nightOwlHeader", night_owl_header()),
        art("clip", clip_ink),
        art("clipHalo", clip_ink.filter(ImageFilter.MaxFilter(7))),
        art("bookshopHeader", bookshop_header()),
        art("apothecaryHeader", apothecary_header()),
        art("libraryHeader", library_header()),
        art("trainWindow", train_window()),
        art("moonSky", moon_sky()),
        art("moonTitle", moon_title()),
        art("cat", cat(), at_origin=True),
        art("bookshopSnore", sleeper(362, 616, ((0, 13), (13, 17), (30, 22)))),
        art("moonSnore", sleeper(214, 112, ((0, 15), (16, 20), (36, 27)))),
        art("bottle", small(ic_bottle, 44), at_origin=True),
    ]
    for size in (12, 18):
        parts.append(art(f"spark{size}", small(ic_spark(size), size), at_origin=True))
    for i, angle in enumerate((35, -12, 8)):
        parts.append(art(f"bean{i}", bean(angle), at_origin=True))
    parts += [build_font(*spec) for spec in FONTS]
    parts += ["}  // namespace receipt_art", "// clang-format on", ""]
    OUT.parent.mkdir(exist_ok=True)
    OUT.write_text("\n".join(parts))
    print(f"wrote {OUT.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
