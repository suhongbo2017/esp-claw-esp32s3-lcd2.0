"""Render flip-clock palette variants at 320x240 (real device layout)."""
from PIL import Image, ImageDraw, ImageFont
import os

W, H = 320, 240
OUT = "D:/PI/esp-claw/tools/ui_mockups/"
os.makedirs(OUT, exist_ok=True)

NUM = "C:/Windows/Fonts/arialbd.ttf"
NUMB = "C:/Windows/Fonts/consolab.ttf"
CN = "C:/Windows/Fonts/Dengb.ttf"
TXT = "C:/Windows/Fonts/Deng.ttf"


def font(p, s):
    try:
        return ImageFont.truetype(p, s)
    except Exception:
        return ImageFont.truetype("C:/Windows/Fonts/arial.ttf", s)


def ctext(d, cx, cy, text, ft, fill):
    bb = d.textbbox((0, 0), text, font=ft)
    d.text((cx - (bb[2] - bb[0]) / 2 - bb[0], cy - (bb[3] - bb[1]) / 2 - bb[1]), text, font=ft, fill=fill)


def card(d, x, y, w, h, bg, ink, edge, digit, radius=6):
    d.rounded_rectangle([x, y, x + w - 1, y + h - 1], radius=radius, fill=bg, outline=edge)
    # hinge
    d.line([x + 2, y + h // 2, x + w - 3, y + h // 2], fill=edge, width=1)
    ctext(d, x + w / 2, y + h / 2, digit, font(NUMB, 46), ink)


def chip(d, x, y, w, h, bg, fg, text, ft):
    d.rounded_rectangle([x, y, x + w - 1, y + h - 1], radius=4, fill=bg)
    ctext(d, x + w / 2, y + h / 2, text, ft, fg)


def base(bg_top, bg_bot):
    img = Image.new("RGB", (W, H), bg_top)
    d = ImageDraw.Draw(img)
    for y in range(H):
        t = y / (H - 1)
        c = tuple(int(bg_top[i] * (1 - t) + bg_bot[i] * t) for i in range(3))
        d.line([(0, y), (W, y)], fill=c)
    return img, d


def layout(img, d, p):
    """p: palette dict"""
    cw, ch = 42, 80
    x = 10
    y = 16
    groups = "110642"
    for i, ch_ in enumerate(groups):
        is_sec = i >= 4
        card(d, x, y, cw, ch,
             p["sec_card"] if is_sec else p["card"],
             p["sec_ink"] if is_sec else p["ink"],
             p["sec_edge"] if is_sec else p["edge"],
             ch_)
        x += cw
        if i == 1:
            for k in range(2):
                cx = x + 7
                cy = y + ch // 3 + k * 18
                d.ellipse([cx - 3, cy - 3, cx + 3, cy + 3], fill=p["colon"])
            x += 14
        elif i < 5:
            x += 4

    chip(d, 10, 104, 74, 26, p["year_bg"], p["year_fg"], "2026", font(TXT, 17))
    chip(d, 90, 104, 56, 26, p["date_bg"], p["date_fg"], "11 20", font(TXT, 13))
    chip(d, 152, 104, 62, 26, p["week_bg"], p["week_fg"], "星期五", font(CN, 13))
    chip(d, 220, 104, 90, 26, p["lunar_bg"], p["lunar_fg"], "农历十月十二", font(CN, 12))

    chip(d, 10, 136, 58, 24, p["temp_bg"], p["temp_fg"], "23°C", font(TXT, 12))
    chip(d, 74, 136, 58, 24, p["humi_bg"], p["humi_fg"], "48%", font(TXT, 12))
    chip(d, 138, 136, 172, 24, p["net_bg"], p["net_fg"], "esp-claw device  ·  WIFI", font(TXT, 12))

    # PIR strip
    d.rounded_rectangle([10, 168, 10 + 300 - 1, 168 + 32 - 1], radius=8, fill=p["pir_bg"], outline=p["pir_edge"])
    d.ellipse([22, 178, 34, 190], fill=p["pir_dot"])
    d.text((42, 175), "有人  MOTION", font=font(CN, 15), fill=p["pir_fg"])
    d.text((238, 178), "GPIO8 1", font=font(TXT, 11), fill=p["pir_sub"])


PALETTES = {
    "G_classic_flip": dict(
        bg_top=(26, 28, 32), bg_bot=(14, 15, 18),
        card=(238, 238, 232), ink=(24, 24, 26), edge=(90, 92, 96),
        sec_card=(238, 238, 232), sec_ink=(24, 24, 26), sec_edge=(90, 92, 96),
        colon=(120, 124, 130),
        year_bg=(46, 49, 55), year_fg=(232, 232, 226),
        date_bg=(46, 49, 55), date_fg=(232, 232, 226),
        week_bg=(46, 49, 55), week_fg=(200, 200, 194),
        lunar_bg=(46, 49, 55), lunar_fg=(180, 182, 188),
        temp_bg=(46, 49, 55), temp_fg=(210, 212, 216),
        humi_bg=(46, 49, 55), humi_fg=(210, 212, 216),
        net_bg=(30, 32, 36), net_fg=(140, 144, 150),
        pir_bg=(22, 24, 28), pir_edge=(64, 140, 84), pir_dot=(80, 220, 120),
        pir_fg=(200, 230, 205), pir_sub=(100, 140, 110),
    ),
    "H_steel_blue": dict(
        bg_top=(12, 20, 34), bg_bot=(6, 10, 18),
        card=(226, 234, 244), ink=(12, 20, 32), edge=(70, 100, 140),
        sec_card=(28, 52, 84), sec_ink=(150, 220, 255), sec_edge=(60, 120, 180),
        colon=(90, 170, 230),
        year_bg=(24, 44, 70), year_fg=(180, 220, 255),
        date_bg=(24, 44, 70), date_fg=(200, 226, 250),
        week_bg=(24, 44, 70), week_fg=(170, 200, 235),
        lunar_bg=(18, 34, 56), lunar_fg=(150, 190, 240),
        temp_bg=(30, 24, 20), temp_fg=(255, 200, 150),
        humi_bg=(18, 32, 48), humi_fg=(150, 200, 240),
        net_bg=(14, 26, 42), net_fg=(120, 150, 190),
        pir_bg=(10, 20, 30), pir_edge=(40, 110, 170), pir_dot=(60, 190, 255),
        pir_fg=(180, 220, 250), pir_sub=(90, 140, 190),
    ),
    "I_mono_amber": dict(
        bg_top=(10, 10, 12), bg_bot=(6, 6, 8),
        card=(245, 245, 245), ink=(10, 10, 12), edge=(120, 120, 124),
        sec_card=(245, 245, 245), sec_ink=(10, 10, 12), sec_edge=(120, 120, 124),
        colon=(240, 170, 40),
        year_bg=(20, 20, 22), year_fg=(245, 180, 60),
        date_bg=(20, 20, 22), date_fg=(230, 230, 230),
        week_bg=(20, 20, 22), week_fg=(190, 190, 190),
        lunar_bg=(20, 20, 22), lunar_fg=(230, 170, 70),
        temp_bg=(20, 20, 22), temp_fg=(200, 200, 200),
        humi_bg=(20, 20, 22), humi_fg=(200, 200, 200),
        net_bg=(16, 16, 18), net_fg=(120, 120, 124),
        pir_bg=(16, 16, 18), pir_edge=(240, 170, 40), pir_dot=(255, 190, 60),
        pir_fg=(240, 220, 180), pir_sub=(140, 120, 80),
    ),
    "J_warm_ivory": dict(
        bg_top=(38, 30, 26), bg_bot=(22, 17, 14),
        card=(250, 246, 238), ink=(48, 36, 28), edge=(150, 120, 90),
        sec_card=(198, 118, 62), sec_ink=(255, 250, 244), sec_edge=(150, 84, 40),
        colon=(230, 150, 90),
        year_bg=(250, 246, 238), year_fg=(120, 64, 30),
        date_bg=(88, 64, 48), date_fg=(250, 246, 238),
        week_bg=(88, 64, 48), week_fg=(240, 220, 200),
        lunar_bg=(198, 118, 62), lunar_fg=(255, 250, 240),
        temp_bg=(88, 64, 48), temp_fg=(255, 220, 190),
        humi_bg=(88, 64, 48), humi_fg=(240, 220, 200),
        net_bg=(60, 44, 34), net_fg=(210, 190, 170),
        pir_bg=(40, 30, 24), pir_edge=(150, 190, 120), pir_dot=(160, 220, 120),
        pir_fg=(230, 240, 210), pir_sub=(150, 150, 120),
    ),
}

for name, pal in PALETTES.items():
    img, d = base(pal["bg_top"], pal["bg_bot"])
    layout(img, d, pal)
    img.resize((W * 2, H * 2), Image.LANCZOS).save(f"{OUT}{name}.png")
    print("saved", name)
