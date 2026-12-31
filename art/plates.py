"""The data plates and the coated glass, drawn with Pillow: python plates.py <out folder>. Names nobody's brand."""
import math
import random
import sys

from PIL import Image, ImageDraw, ImageFilter, ImageFont

OUT = sys.argv[1]
FONT = "/usr/share/fonts/TTF/DejaVuSansCondensed-Bold.ttf"


def plate(number, lines, ground, ink, size=(512, 256), bars=False):
    image = Image.new("RGB", size, ground)
    draw = ImageDraw.Draw(image)
    draw.rounded_rectangle((10, 10, size[0] - 11, size[1] - 11), 14, outline=ink, width=5)
    y = 26
    share = min(1.0, (size[1] - 2 * y) / sum(height * 1.24 for _, height in lines))
    for text, height in ((text, int(height * share)) for text, height in lines):
        font = ImageFont.truetype(FONT, height)
        while draw.textlength(text, font) > size[0] - 56:
            height -= 1
            font = ImageFont.truetype(FONT, height)
        draw.text((28, y), text, ink, font)
        y += int(height * 1.24)
    if bars:
        dice, x = random.Random(number), 28
        while x < size[0] - 40:
            w = dice.choice((3, 3, 5, 8))
            draw.rectangle((x, size[1] - 78, x + w, size[1] - 28), ink)
            x += w + dice.choice((4, 4, 7))
    image.save(f"{OUT}/label{number}.png")


plate(0, [("VIEWER, NIGHT VISION", 44), ("PART NO  0482-1177-3", 36), ("SER NO   20931", 36), ("DEMIL REQUIRED", 32), ("3.0 VDC", 32)], (50, 50, 49), (184, 180, 166))
plate(1, [("CAUTION", 72), ("DO NOT EXPOSE TO", 42), ("BRIGHT LIGHT WHEN ON", 42)], (190, 158, 58), (30, 28, 26))
plate(2, [("SER  0077416", 58), ("BATT  2 x AA  1.5 V", 42)], (188, 186, 178), (34, 34, 34), bars=True)
plate(3, [("ИЗДЕЛИЕ 57-Б", 54), ("БЛОК ПИТАНИЯ", 44), ("№ 4417     26 В", 44), ("1978 г.", 44)], (148, 148, 142), (36, 36, 36))
plate(4, [("IMAGER, THERMAL", 56), ("MINI   AN/PAS-23", 46), ("PART NO  0519-3360-1", 36), ("SER NO   01184", 36), ("2 x CR123  3.0 VDC", 36)], (40, 41, 40), (184, 180, 166))
plate(5, [("ТЕПЛОВИЗОР", 56), ("«КАТРАН-2»", 52), ("№ 0163     2 x АА", 44), ("3 В", 44)], (148, 148, 142), (36, 36, 36))
plate(6, [("SIGHT, NIGHT VISION", 46), ("MINI   AN/PVS-17B", 44), ("PART NO  0733-2954-2", 34), ("SER NO   02296", 34), ("1 x AA   1.5 VDC", 32)], (40, 41, 40), (184, 180, 166))
plate(7, [("ПРИЦЕЛ НОЧНОЙ", 48), ("1ПН93-1", 56), ("№ 0871", 40), ("1 х АА   1,5 В", 40)], (148, 148, 142), (36, 36, 36))

# Four coatings in one square: each a dish of glass, seen dark in the middle, its colour thickening to the rim.
CELL = 128
COATS = [((8, 14, 13), (52, 106, 88), (126, 84, 150)),    # intensifier glass: green, a violet edge
         ((10, 10, 11), (84, 60, 38), (120, 96, 58)),     # old amber
         ((96, 100, 108), (136, 134, 146), (170, 150, 138)),  # germanium: opaque, silvery blue
         ((16, 4, 4), (52, 10, 9), (90, 24, 18))]         # infrared black glass
sheet = Image.new("RGB", (CELL * 2, CELL * 2))
for i, (middle, body, rim) in enumerate(COATS):
    cell = Image.new("RGB", (CELL, CELL))
    for y in range(CELL):
        for x in range(CELL):
            dx, dy = (x + 0.5) / CELL * 2 - 1, (y + 0.5) / CELL * 2 - 1
            r = min(1.0, math.hypot(dx, dy) / 0.96)
            a, b = (middle, body) if r < 0.72 else (body, rim)
            t = (r / 0.72) ** 2.2 if r < 0.72 else (r - 0.72) / 0.28
            # The sky in it, high and to the left, and its ghost off the back of the glass.
            glint = max(0.0, 1 - math.hypot((dx + 0.36) / 0.42, (dy + 0.42) / 0.26)) ** 1.5 * 0.5
            glint += max(0.0, 1 - math.hypot((dx - 0.34) / 0.2, (dy - 0.42) / 0.12)) * 0.16
            dark = 1 - 0.65 * max(0.0, (r - 0.93) / 0.07)
            cell.putpixel((x, y), tuple(min(255, int((p + (q - p) * t) * dark + (215 - 0.6 * p) * glint)) for p, q in zip(a, b)))
    # V runs up in Blender: cells 0 and 1 are the bottom row.
    sheet.paste(cell.filter(ImageFilter.GaussianBlur(0.8)), (CELL * (i % 2), CELL * (1 - i // 2)))
random.seed(4)
noise = Image.effect_noise(sheet.size, 26).filter(ImageFilter.GaussianBlur(1.2)).convert("RGB")
Image.blend(sheet, noise, 0.05).save(f"{OUT}/lens_d.png")
Image.new("RGB", (16, 16), (235, 235, 235)).save(f"{OUT}/lens_s.png")
