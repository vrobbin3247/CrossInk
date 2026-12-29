#!/usr/bin/env python3
"""Generate the Night Owl reading receipt's art and small fonts (needs Pillow).

    python3 scripts/generate_receipt_art.py

Writes src/activities/boot_sleep/NightOwlAssets.h. The fonts are 1-bit and Latin only; text they
cannot show falls back to the UI font on the device.
"""

from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = Path(__file__).resolve().parent.parent
SOURCES = ROOT / "lib/EpdFont/builtinFonts/source"
OUT = ROOT / "src/activities/boot_sleep/NightOwlAssets.h"
SS = 4  # art is drawn at 4x and thresholded, so curves stay smooth in one bit

LATIN = ((0x20, 0x7E), (0xA0, 0x17F), (0x2010, 0x2027), (0x20AC, 0x20AC), (0xFFFD, 0xFFFD))
ASCII = ((0x20, 0x7E),)
FONTS = (
    ("nightOwlBold", "ChareInk7/ChareInk7-Bold.ttf", 21, LATIN),
    ("nightOwlItalic", "ChareInk7/ChareInk7-Italic.ttf", 18, LATIN),
    ("nightOwlScript", "Bitter/Bitter-BoldItalic.ttf", 23, LATIN),
    ("nightOwlBig", "Inter/Inter-UI-800.ttf", 40, ASCII),
)


OVERSAMPLE = 8
INK_THRESHOLD = 105  # Coverage, out of 255, at which a pixel is inked.


def font(path, size):
    return ImageFont.truetype(str(SOURCES / path), size)


class Pen:
    def __init__(self, d):
        self.d = d

    def ellipse(self, box, on=255):
        self.d.ellipse([v * SS for v in box], fill=on)

    def rect(self, box, on=255, r=0):
        self.d.rounded_rectangle([v * SS for v in box], radius=r * SS, fill=on)

    def poly(self, pts, on=255):
        self.d.polygon([(x * SS, y * SS) for x, y in pts], fill=on)

    def line(self, pts, width, on=255):
        self.d.line([(x * SS, y * SS) for x, y in pts], fill=on, width=int(width * SS), joint="curve")
        r = width / 2
        for x, y in (pts[0], pts[-1]):
            self.ellipse((x - r, y - r, x + r, y + r), on)

    def arc(self, box, a0, a1, width, on=255):
        self.d.arc([v * SS for v in box], a0, a1, fill=on, width=int(width * SS))


def icon(fn, w, h, angle=0):
    layer = Image.new("L", (w * SS, h * SS), 0)
    fn(Pen(ImageDraw.Draw(layer)))
    layer = layer.resize((w, h), Image.LANCZOS)
    if angle:
        layer = layer.rotate(angle, resample=Image.BICUBIC, expand=True)
    return layer.point(lambda v: 255 if v > 118 else 0)


def owl(p):  # 90 x 90
    p.poly([(14, 4), (32, 18), (58, 18), (76, 4), (76, 40), (14, 40)])
    p.ellipse((10, 14, 80, 86))
    for x in (30, 60):
        p.ellipse((x - 15, 24, x + 15, 54), on=0)
        p.arc((x - 9, 31, x + 9, 47), 20, 160, 3.5)
    p.poly([(39, 50), (51, 50), (45, 62)], on=0)
    for y, xs in ((68, (33, 45, 57)), (77, (39, 51))):
        for x in xs:
            p.arc((x - 6, y - 7, x + 6, y + 3), 20, 160, 2.2, on=0)


def cup(p):  # 100 x 96
    for x in (34, 50, 66):
        p.line([(x, 34), (x - 5, 26), (x + 4, 17), (x - 2, 6)], 3.5)
    p.poly([(18, 44), (78, 44), (72, 76), (64, 84), (32, 84), (24, 76)])
    p.arc((64, 48, 92, 72), 270, 120, 6)
    p.rect((8, 86, 90, 92), r=3)
    p.ellipse((40, 56, 56, 72), on=0)
    p.ellipse((47, 53, 61, 67))


def bean(p):  # 30 x 30
    p.ellipse((4, 2, 26, 28))
    p.line([(17, 3), (13, 10), (17, 19), (13, 27)], 2.6, on=0)


def clip(p):  # 150 x 56
    p.arc((48, 2, 102, 56), 180, 360, 5)
    p.poly([(12, 26), (138, 26), (150, 52), (0, 52)])
    p.rect((20, 32, 130, 35), on=0)


def header():
    """Owl, name and cup in one 360 x 102 picture; its top left is (60, 70) on a 480 wide page."""
    img = Image.new("L", (360, 102), 0)
    for fn, w, h, cx, cy in ((owl, 90, 90, 118, 122), (cup, 100, 96, 364, 120)):
        mark = icon(fn, w, h)
        img.paste(255, (cx - w // 2 - 60, cy - h // 2 - 70), mark)
    d = ImageDraw.Draw(img)
    d.fontmode = "1"
    title = font("Bitter/Bitter-BoldItalic.ttf", 34)
    d.text((180, 102 - 70), "Night", font=title, anchor="ms", fill=255)
    d.text((180, 134 - 70), "Owl", font=title, anchor="ms", fill=255)
    small = font("Inter/Inter-UI-800.ttf", 18)
    x = 180 - (sum(d.textlength(c, font=small) for c in "CAFÉ") + 18) / 2
    for c in "CAFÉ":
        d.text((x, 162 - 70), c, font=small, anchor="ls", fill=255)
        x += d.textlength(c, font=small) + 6
    return img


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


def art(name, img):
    return (
        f"static const uint8_t {name}Bits[] = {{\n{byte_rows(pack(img))}\n}};\n"
        f"static const Art {name} = {{{name}Bits, {img.width}, {img.height}}};\n"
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
        f"static const uint8_t {name}Bitmaps[] = {{\n{byte_rows(bitmap)}\n}};\n"
        f"static const EpdGlyph {name}Glyphs[] = {{\n{rows}\n}};\n"
        f"static const EpdUnicodeInterval {name}Intervals[] = {{\n" + "\n".join(spans) + "\n};\n"
        f"static const EpdFontData {name}Data = {{{name}Bitmaps, {name}Glyphs, {name}Intervals, {len(intervals)}, "
        f"{ascent + descent}, {ascent}, {-descent}, false}};\n"
    )


def main():
    clip_ink = Image.new("L", (156, 62), 0)
    clip_ink.paste(icon(clip, 150, 56), (3, 3))
    parts = [
        "// Generated by scripts/generate_receipt_art.py. Do not edit.",
        "#pragma once",
        "#include <EpdFontData.h>",
        "",
        "#include <cstdint>",
        "",
        "// clang-format off",
        "namespace night_owl {",
        "struct Art {\n  const uint8_t* bits;\n  uint16_t width, height;\n};",
        art("headerArt", header()),
        art("clipArt", clip_ink),
        art("clipHaloArt", clip_ink.filter(ImageFilter.MaxFilter(7))),
    ]
    for i, angle in enumerate((35, -12, 8)):
        parts.append(art(f"beanArt{i}", icon(bean, 30, 30, angle)))
    parts += [build_font(*spec) for spec in FONTS]
    parts += ["}  // namespace night_owl", "// clang-format on", ""]
    OUT.write_text("\n".join(parts))
    print(f"wrote {OUT.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
