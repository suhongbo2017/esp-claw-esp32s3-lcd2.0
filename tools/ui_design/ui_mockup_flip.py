"""Flip-clock style System UI mockups for 320x240."""
from PIL import Image, ImageDraw, ImageFont
import os

W, H = 320, 240
OUT = "D:/PI/esp-claw/tools/ui_mockups/"
os.makedirs(OUT, exist_ok=True)

NUM = "C:/Windows/Fonts/consolab.ttf"   # bold digits
CN = "C:/Windows/Fonts/Dengb.ttf"       # chinese
TXT = "C:/Windows/Fonts/Deng.ttf"


def f(p, s):
    return ImageFont.truetype(p, s)


def center(d, y, text, font, fill, cx=W // 2):
    bb = d.textbbox((0, 0), text, font=font)
    d.text((cx - (bb[2] - bb[0]) // 2 - bb[0], y), text, font=font, fill=fill)


def card_digit(d, box, ch, font_size=48, card=(245, 246, 248), ink=(18, 20, 24),
               line=(190, 194, 200), radius=5):
    """Draw one flip-clock card with a big digit."""
    x0, y0, x1, y1 = box
    d.rounded_rectangle(box, radius=radius, fill=card, outline=line, width=1)
    # center divider line (flip hinge)
    d.line([x0 + 2, (y0 + y1) // 2, x1 - 2, (y0 + y1) // 2], fill=line, width=1)
    ft = f(NUM, font_size)
    bb = d.textbbox((0, 0), ch, font=ft)
    tw, th = bb[2] - bb[0], bb[3] - bb[1]
    d.text((x0 + (x1 - x0 - tw) // 2 - bb[0], y0 + (y1 - y0 - th) // 2 - bb[1]), ch, font=ft, fill=ink)


# ================= Variant 1: single row HH MM SS (follows reference closely) =================
def v1():
    bg = (8, 10, 14)
    img = Image.new("RGB", (W, H), bg)
    d = ImageDraw.Draw(img)

    # subtle top accent line (reference has a dark bezel with blue glow)
    d.rectangle([0, 0, W, 2], fill=(30, 90, 130))

    cw, ch = 44, 82          # card size
    gap = 4
    groups = ["11", "06", "42"]
    total = 3 * (2 * cw + gap) + 2 * 14
    x = (W - total) // 2
    y = 26
    for gi, g in enumerate(groups):
        for k, chr_ in enumerate(g):
            card_digit(d, [x, y, x + cw, y + ch], chr_)
            x += cw + gap
        x -= gap
        if gi < len(groups) - 1:
            # separator dots
            cx = x + 7
            d.ellipse([cx - 2, y + 30, cx + 2, y + 34], fill=(90, 180, 220))
            d.ellipse([cx - 2, y + 48, cx + 2, y + 52], fill=(90, 180, 220))
            x += 14
        else:
            x += 14

    # info row (like reference: year, date badge, weekday, lunar, temp/humidity)
    iy = 128
    d.text((10, iy), "2026", font=f(TXT, 15), fill=(200, 206, 214))
    # date badge (orange)
    d.rounded_rectangle([52, iy - 1, 96, iy + 20], radius=3, fill=(232, 122, 48))
    bb = d.textbbox((0, 0), "10 31", font=f(TXT, 14))
    d.text((74 - (bb[2] - bb[0]) // 2, iy + 1), "10 31", font=f(TXT, 14), fill=(255, 255, 255))
    # weekday (green box)
    d.rounded_rectangle([102, iy - 1, 150, iy + 20], radius=3, fill=(28, 132, 122))
    bb = d.textbbox((0, 0), "星期六", font=f(CN, 13))
    d.text((126 - (bb[2] - bb[0]) // 2, iy + 1), "星期六", font=f(CN, 13), fill=(235, 245, 244))

    # lunar + temp/humidity line
    ly = 158
    d.rounded_rectangle([10, ly - 1, 92, ly + 20], radius=3, fill=(28, 60, 130))
    d.text((16, ly + 1), "九月廿二", font=f(CN, 13), fill=(228, 236, 250))

    # temperature / humidity chips
    d.rounded_rectangle([100, ly - 1, 160, ly + 20], radius=3, fill=(120, 36, 40))
    d.text((106, ly + 1), "26°", font=f(TXT, 14), fill=(255, 220, 210))
    d.rounded_rectangle([166, ly - 1, 226, ly + 20], radius=3, fill=(20, 70, 120))
    d.text((172, ly + 1), "47%", font=f(TXT, 14), fill=(210, 232, 255))

    # PIR presence strip (our added value)
    py = 196
    d.rounded_rectangle([10, py, W - 10, py + 28], radius=6, fill=(14, 22, 18), outline=(30, 70, 40))
    d.ellipse([22, py + 9, 32, py + 19], fill=(57, 255, 20))
    d.text((40, py + 5), "有人  MOTION", font=f(CN, 14), fill=(120, 230, 130))
    d.text((W - 116, py + 7), "GPIO8  level=1", font=f(TXT, 12), fill=(90, 130, 100))
    return img


# ================= Variant 2: two rows, HH:MM big + seconds smaller =================
def v2():
    bg = (6, 8, 12)
    img = Image.new("RGB", (W, H), bg)
    d = ImageDraw.Draw(img)
    d.rectangle([0, 0, W, 2], fill=(40, 120, 170))

    # HH MM row: 4 big cards
    cw, ch = 62, 108
    gap = 5
    total = 4 * cw + 3 * gap + 16
    x = (W - total) // 2
    y = 20
    digits = "1106"
    for i, chr_ in enumerate(digits):
        card_digit(d, [x, y, x + cw, y + ch], chr_, font_size=64)
        x += cw + gap
        if i == 1:
            cx = x + 8
            d.ellipse([cx - 3, y + 36, cx + 3, y + 42], fill=(90, 180, 220))
            d.ellipse([cx - 3, y + 64, cx + 3, y + 70], fill=(90, 180, 220))
            x += 16

    # seconds row: small cards + info
    sy = 140
    sw, sh = 40, 56
    sx = (W - total) // 2
    for chr_ in "42":
        card_digit(d, [sx, sy, sx + sw, sy + sh], chr_, font_size=32)
        sx += sw + 5

    d.text((sx + 12, sy + 4), "2026", font=f(TXT, 14), fill=(190, 196, 204))
    d.rounded_rectangle([sx + 12, sy + 26, sx + 58, sy + 46], radius=3, fill=(232, 122, 48))
    d.text((sx + 17, sy + 28), "10 31", font=f(TXT, 13), fill=(255, 255, 255))
    d.text((sx + 66, sy + 28), "星期六", font=f(CN, 13), fill=(120, 200, 190))

    # bottom status
    py = 206
    d.rounded_rectangle([10, py, W - 10, py + 24], radius=6, fill=(14, 22, 18), outline=(30, 70, 40))
    d.ellipse([20, py + 7, 30, py + 17], fill=(57, 255, 20))
    d.text((36, py + 3), "有人 MOTION", font=f(CN, 13), fill=(120, 230, 130))
    d.text((W - 108, py + 5), "26°  47%  WIFI", font=f(TXT, 12), fill=(110, 140, 120))
    return img


for name, fn in (("D_flip_v1", v1), ("E_flip_v2", v2)):
    im = fn()
    im.resize((W * 2, H * 2), Image.LANCZOS).save(f"{OUT}{name}.png")
    print("saved", name)
