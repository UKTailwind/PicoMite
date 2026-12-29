"""mkfont.py TTF: makes font.h, printer.app's font: DejaVu Sans Mono (apps/printer/DejaVu-LICENSE.txt) drawn in cells 32 dots
wide and 62 high, 1 bit a dot, so that 80 columns are 2560 of the 2892 dots across an A4 page at 360 dpi. font.h is kept with
the sources, so this is needed only to change the font. It needs Pillow. MIT License, as cmm2img.h.

    python apps/printer/mkfont.py apps/browser/src/dejavu-fonts-ttf-2.37/ttf/DejaVuSansMono.ttf
"""
import os, sys
from PIL import Image, ImageDraw, ImageFont

W, H, BASE = 32, 62, 49                                 # the cell, and its baseline's row
SIZE = W / (1233 / 2048)                                # (the font's advance is 1233 of 2048 units)
CHARS = list(range(32, 127)) + list(range(160, 256))    # ASCII and Latin-1

font = ImageFont.truetype(sys.argv[1], SIZE)
rows, most = [], 0
for c in CHARS:
    im = Image.new('L', (W, H), 0)
    if c not in (32, 160, 173):
        ImageDraw.Draw(im).text((0, BASE), chr(c), font=font, fill=255, anchor='ls')
    px, glyph = im.load(), []
    for y in range(H):
        bits = [px[x, y] >= 112 for x in range(W)]
        most = max(most, 1 + sum(bits[i] != bits[i - 1] for i in range(1, W)))
        glyph.append(sum(1 << (31 - x) for x in range(W) if bits[x]))
    rows.append(glyph)

out = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'font.h')
with open(out, 'w', newline='\n') as f:
    f.write('/* font.h: made by mkfont.py from DejaVu Sans Mono (DejaVu-LICENSE.txt): ASCII 32-126, then Latin-1 160-255. Each\n'
            '   row of a character is a word, its left dot in the top bit. */\n'
            '#define FONT_W %d\n#define FONT_H %d\n#define FONT_RUNS %d    /* the most runs of one colour in a row of a character */\n'
            '#define FONT_CHARS %d\n' % (W, H, most, len(CHARS)))
    f.write('static const uint32_t font_bits[FONT_CHARS][FONT_H] = {\n')
    for c, g in zip(CHARS, rows):
        f.write('/* %d */{' % c)
        for i in range(0, H, 10):
            f.write(('' if i == 0 else '\n ') + ','.join('0x%X' % v if v else '0' for v in g[i:i + 10]) + (',' if i + 10 < H else ''))
        f.write('},\n')
    f.write('};\n')
print('font.h: %d characters, at most %d runs in a row' % (len(CHARS), most))
