"""Letters, Arabic captions, gift tag and the source panel used by flower.c"""
import os, re
import numpy as np
from PIL import Image, ImageDraw, ImageFont

TEXTS = {   # first line, last line, gift tag, font, sizes
    "ar": ("الكل يهدي ورداً", "وأنا أهديك كوداً  يُزهر", "إليك", "arabic.ttf", (104, 98, 78)),
    "en": ("Everyone gives flowers", "I give you code that blooms", "for you", "latin.ttf", (82, 70, 58)),
    "no": ("Alle gir bort blomster", "Jeg gir deg kode som blomstrer", "til deg", "latin.ttf", (82, 62, 58)),
}
LANG = os.environ.get("LANG_CODE", "ar")
LINE_1, LINE_2, TAG, ARABIC, SIZES = TEXTS[LANG]
MONO = "DejaVuSansMono-Bold.ttf"
MONO_R = "DejaVuSansMono.ttf"

with open("atlas.raw", "wb") as f:
    f_ = ImageFont.truetype(MONO, 300)
    big = []
    for ch in "abcdefghijklmnopqrstuvwxyz":
        im = Image.new("L", (384, 384))
        ImageDraw.Draw(im).text((192, 290), ch, font=f_, fill=255, anchor="ms")
        big.append(im)
    for n in (96, 68, 48, 34, 24, 17, 12, 8, 6):
        for im in big:
            f.write(np.asarray(im.resize((n, n), Image.BOX if n < 20 else Image.LANCZOS)).tobytes())

for name, text, size in (("cap1", LINE_1, SIZES[0]), ("cap2", LINE_2, SIZES[1])):
    im = Image.new("L", (1080, 220))
    ImageDraw.Draw(im).text((540, 110), text, font=ImageFont.truetype(ARABIC, size), fill=255, anchor="mm")
    open(name + ".raw", "wb").write(im.tobytes())

s = 3
im = Image.new("RGBA", (300 * s, 170 * s))
d = ImageDraw.Draw(im)
d.rounded_rectangle((6 * s, 6 * s, 294 * s, 164 * s), 24 * s, fill=(34, 8, 24, 245), outline=(255, 206, 226, 255), width=4 * s)
d.rounded_rectangle((16 * s, 16 * s, 284 * s, 154 * s), 17 * s, outline=(255, 120, 180, 150), width=2 * s)
d.ellipse((258 * s, 75 * s, 278 * s, 95 * s), fill=(8, 2, 6, 255), outline=(255, 206, 226, 255), width=3 * s)
d.text((138 * s, 80 * s), TAG, font=ImageFont.truetype(ARABIC, SIZES[2] * s), fill=(255, 226, 238, 255), anchor="mm")
open("tag.raw", "wb").write(im.resize((300, 170), Image.LANCZOS).tobytes())

src = open("flower.c", encoding="utf8").read().split("// ---- the rose")[1]
lines = ("// ---- the rose" + src).split("\n")[:62]
f = ImageFont.truetype(MONO_R, 19)
LH = 29
im = Image.new("RGB", (1080, LH * len(lines) + 60))
d = ImageDraw.Draw(im)
cw = f.getlength("a")
rx = re.compile(r'(?P<c>//.*)|(?P<s>"[^"]*")|(?P<k>\b(static|void|float|int|for|if|return|const)\b)|(?P<n>\b\d*\.?\d+f?\b|\.\d+f?)|(?P<t>\b(CORE|MID|OUTER|RIM|DEEP|LEAF0|LEAF1|PETALS|MU|MV|PI|T|V|Mesh)\b)')
COL = dict(c=(126, 104, 118), s=(250, 190, 160), k=(255, 120, 180), n=(250, 205, 150), t=(170, 200, 255))
for i, l in enumerate(lines):
    y = 30 + i * LH
    d.text((34, y), f"{i + 1:>3}", font=f, fill=(84, 60, 72))
    d.text((96, y), l, font=f, fill=(205, 192, 200))
    for m in rx.finditer(l):
        x = 96 + cw * m.start()
        d.rectangle((x, y - 2, x + cw * len(m.group()) - 1, y + LH - 5), fill=0)
        d.text((x, y), m.group(), font=f, fill=COL[m.lastgroup])
open("code.raw", "wb").write(im.tobytes())
print(im.height)
