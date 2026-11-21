"""Render 320x240 System UI design mockups."""
from PIL import Image, ImageDraw, ImageFont

W, H = 320, 240
OUT = "D:/PI/esp-claw/tools/ui_mockups/"
import os
os.makedirs(OUT, exist_ok=True)

CLOCK = "C:/Windows/Fonts/consolab.ttf"
TEXT = "C:/Windows/Fonts/Deng.ttf"
TEXTB = "C:/Windows/Fonts/Dengb.ttf"


def f(path, size):
    return ImageFont.truetype(path, size)


def rounded(d, box, r, fill=None, outline=None, width=1):
    d.rounded_rectangle(box, radius=r, fill=fill, outline=outline, width=width)


def center_text(d, y, text, font, fill, cx=W // 2):
    bb = d.textbbox((0, 0), text, font=font)
    d.text((cx - (bb[2] - bb[0]) // 2 - bb[0], y), text, font=font, fill=fill)


# ---------------- Design A: Neon Dark ----------------
def design_a():
    bg = (7, 8, 12)
    neon = (57, 255, 20)       # neon green
    cyan = (0, 214, 255)
    muted = (120, 132, 148)
    img = Image.new("RGB", (W, H), bg)
    d = ImageDraw.Draw(img)

    # thin neon frame
    d.rectangle([3, 3, W - 4, H - 4], outline=(20, 60, 30), width=1)

    # status pill top-center
    pill = "WIFI  ·  AP esp-claw"
    pf = f(TEXT, 13)
    bb = d.textbbox((0, 0), pill, font=pf)
    pw = bb[2] - bb[0] + 26
    rounded(d, [W // 2 - pw // 2, 12, W // 2 + pw // 2, 32], 10, fill=(14, 24, 20), outline=(28, 70, 40))
    d.text((W // 2 - (bb[2] - bb[0]) // 2, 16), pill, font=pf, fill=(110, 200, 130))

    # clock
    clock = "14:28"
    cf = f(CLOCK, 76)
    center_text(d, 58, clock, cf, neon)

    # date
    center_text(d, 146, "WED  ·  19 NOV", f(TEXT, 15), muted)

    # PIR status row (dot + label)
    status = "MOTION"
    color = neon
    sf = f(TEXTB, 14)
    bb = d.textbbox((0, 0), status, font=sf)
    tw = bb[2] - bb[0]
    total = 10 + 8 + tw
    sx = W // 2 - total // 2
    d.ellipse([sx, 186, sx + 10, 196], fill=color)
    d.text((sx + 18, 181), status, font=sf, fill=color)

    # accent underline
    d.rectangle([W // 2 - 40, 214, W // 2 + 40, 216], fill=(30, 90, 45))
    return img


# ---------------- Design B: Warm gradient ----------------
def design_b():
    img = Image.new("RGB", (W, H), (20, 10, 34))
    d = ImageDraw.Draw(img)
    # vertical gradient violet -> magenta -> deep orange
    for y in range(H):
        t = y / H
        if t < 0.5:
            k = t / 0.5
            c = (int(24 + 90 * k), int(10 + 20 * k), int(58 + 90 * k))
        else:
            k = (t - 0.5) / 0.5
            c = (int(114 + 60 * k), int(30 + 90 * k), int(148 - 60 * k))
        d.line([(0, y), (W, y)], fill=c)

    # soft top status
    center_text(d, 14, "WIFI  ·  esp-claw-AEBBB5", f(TEXT, 12), (255, 235, 255))

    # clock with glow effect (draw blurred copies)
    clock = "14:28"
    cf = f(CLOCK, 76)
    glow = Image.new("RGB", (W, H), (0, 0, 0))
    gd = ImageDraw.Draw(glow)
    bb = gd.textbbox((0, 0), clock, font=cf)
    gx = W // 2 - (bb[2] - bb[0]) // 2
    gd.text((gx, 58), clock, font=cf, fill=(255, 200, 255))
    from PIL import ImageFilter
    glow = glow.filter(ImageFilter.GaussianBlur(9))
    img = Image.blend(img, Image.blend(img, glow, 0.0), 0.0)
    img = Image.composite(img, img, Image.new("L", (W, H), 0))
    img.paste(Image.blend(img.crop((0, 0, W, H)), glow, 0.55), (0, 0))
    d = ImageDraw.Draw(img)
    d.text((gx, 58), clock, font=cf, fill=(255, 255, 255))

    center_text(d, 148, "WED · 19 NOVEMBER", f(TEXT, 14), (240, 220, 255))

    # PIR pill
    label = "● MOTION"
    pf = f(TEXTB, 14)
    bb = d.textbbox((0, 0), label, font=pf)
    pw = bb[2] - bb[0] + 30
    rounded(d, [W // 2 - pw // 2, 184, W // 2 + pw // 2, 210], 13,
            fill=(255, 255, 255), outline=None)
    d.text((W // 2 - (bb[2] - bb[0]) // 2, 189), label, font=pf, fill=(80, 20, 90))
    return img


# ---------------- Design C: Card layout ----------------
def design_c():
    bg = (10, 12, 18)
    card = (22, 26, 36)
    line = (44, 52, 68)
    accent = (0, 214, 255)
    accent2 = (57, 255, 20)
    img = Image.new("RGB", (W, H), bg)
    d = ImageDraw.Draw(img)

    # top narrow bar
    d.rectangle([0, 0, W, 3], fill=accent)

    # status text top-left / right
    d.text((14, 14), "esp-claw", font=f(TEXTB, 14), fill=(210, 216, 226))
    wtxt = "WIFI"
    bb = d.textbbox((0, 0), wtxt, font=f(TEXT, 13))
    d.text((W - 14 - (bb[2] - bb[0]), 15), wtxt, font=f(TEXT, 13), fill=(110, 200, 130))

    # left card: clock
    rounded(d, [12, 44, 190, 200], 12, fill=card, outline=line)
    d.text((24, 54), "LOCAL TIME", font=f(TEXT, 11), fill=(120, 130, 148))
    center_text(d, 92, "14:28", f(CLOCK, 62), (245, 248, 252), cx=101)
    center_text(d, 162, "WED 19 NOV", f(TEXT, 13), (150, 162, 180), cx=101)

    # right cards: PIR + info
    rounded(d, [202, 44, 308, 112], 12, fill=card, outline=line)
    d.text((214, 54), "PRESENCE", font=f(TEXT, 11), fill=(120, 130, 148))
    d.ellipse([214, 76, 226, 88], fill=accent2)
    d.text((232, 74), "MOTION", font=f(TEXTB, 15), fill=accent2)

    rounded(d, [202, 124, 308, 200], 12, fill=card, outline=line)
    d.text((214, 134), "DEVICE", font=f(TEXT, 11), fill=(120, 130, 148))
    d.text((214, 156), "8 MB PSRAM", font=f(TEXT, 12), fill=(190, 198, 210))
    d.text((214, 176), "16 MB FLASH", font=f(TEXT, 12), fill=(190, 198, 210))

    # bottom hint
    center_text(d, 212, "swipe  ›  apps", f(TEXT, 11), (90, 100, 116))
    return img


for name, fn in (("A_neon_dark", design_a), ("B_warm_gradient", design_b), ("C_card_layout", design_c)):
    im = fn()
    # upscale 2x for easier viewing
    im.resize((W * 2, H * 2), Image.NEAREST).save(f"{OUT}{name}.png")
    print("saved", name)
