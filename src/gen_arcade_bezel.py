#!/usr/bin/env python3
"""
Retro Arcade Cabinet Bezel Generator for K-Race 2001 Remaster (640x480, 8-color indexed).
Supports both English (--lang en) and Vietnamese (--lang vi) bezels.
"""
import argparse
import os
import struct
import subprocess
import sys
from PIL import Image, ImageDraw, ImageFont

ARCADE_PAL = [
    (255,   0,   0),  # 0: Cutout key (512x384 game screen hole)
    ( 12,  14,  22),  # 1: Deep CRT Bezel Black
    ( 56,  26,  18),  # 2: Dark Arcade Mahogany Wood
    (108,  52,  32),  # 3: Warm Arcade Wood Highlight / Trim
    (248, 250, 252),  # 4: Crisp Pure White
    ( 34, 211, 238),  # 5: Neon Arcade Cyan
    (250, 204,  21),  # 6: Arcade Marquee Gold
    (215,  32,  48),  # 7: Arcade Crimson Red
]

W, H = 640, 480
MAX_LZH_SIZE = 10068  # 0x34c48 - 0x324f4 in KRACE.EXE

LOCALE_TEXT = {
    "vi": {
        "title": "★ ĐUA NGỰA XÈNG • K-RACE 2001 ★",
        "subtitle": "REMASTERED BY BONANO•  ARCADE CABINET EDITION",
        "left_header": "PHÍM",
        "left_items": [
            ("NẠP XU", "F8+F9", 6, 6),
            ("RÚT XU", "F8+F12", 5, 5),
            ("ĐUA",    "ENTER", 7, 4),
            ("H.DẪN",  "F1",    4, 4),
            ("THOÁT",  "ESC",   7, 4),
        ],
        "coin_label": "XÈNG",
        "right_header": "CƯỢC",
        "right_items": [
            ("NGỰA 1", "Q - T", 6),
            ("NGỰA 2", "A - F", 5),
            ("NGỰA 3", "I - P", 6),
            ("NGỰA 4", "K - L", 5),
            ("NGỰA 5", "phím .", 4),
        ],
    },
    "en": {
        "title": "★ HORSE RACING • K-RACE 2001 ★",
        "subtitle": "REMASTERED BY BONANO•  ARCADE CABINET EDITION",
        "left_header": "KEYS",
        "left_items": [
            ("COIN IN", "F8+F9", 6, 6),
            ("KEY OUT", "F8+F12", 5, 5),
            ("START",   "ENTER", 7, 4),
            ("HELP",    "F1",    4, 4),
            ("EXIT",    "ESC",   7, 4),
        ],
        "coin_label": "COIN",
        "right_header": "BETS",
        "right_items": [
            ("HORSE 1", "Q - T", 6),
            ("HORSE 2", "A - F", 5),
            ("HORSE 3", "I - P", 6),
            ("HORSE 4", "K - L", 5),
            ("HORSE 5", "KEY .", 4),
        ],
    },
}


def find_bold_font():
    candidates = [
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
        "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf",
        "C:/Windows/Fonts/arialbd.ttf",
        "C:/Windows/Fonts/segoeui.ttf",
        "/System/Library/Fonts/Supplemental/Arial Bold.ttf",
    ]
    for path in candidates:
        if os.path.exists(path):
            return path
    raise FileNotFoundError("Could not find a bold TrueType font (DejaVuSans-Bold / Arial Bold).")


def generate_bezel(lang: str, out_dir: str, lzhuf_bin: str) -> tuple[str, str, str]:
    if lang not in LOCALE_TEXT:
        raise ValueError(f"Unsupported lang: {lang}")

    cfg = LOCALE_TEXT[lang]
    os.makedirs(out_dir, exist_ok=True)
    buf = bytearray([2] * (W * H))

    def set_px(x, y, c):
        if 0 <= x < W and 0 <= y < H:
            buf[y * W + x] = c

    def fill_rect(x1, y1, x2, y2, c):
        for y in range(max(0, y1), min(H, y2 + 1)):
            row = y * W
            for x in range(max(0, x1), min(W, x2 + 1)):
                buf[row + x] = c

    def draw_rect(x1, y1, x2, y2, c):
        for x in range(max(0, x1), min(W, x2 + 1)):
            set_px(x, y1, c)
            set_px(x, y2, c)
        for y in range(max(0, y1), min(H, y2 + 1)):
            set_px(x1, y, c)
            set_px(x2, y, c)

    def draw_circle(cx, cy, r, c):
        r2 = r * r
        for dy in range(-r, r + 1):
            for dx in range(-r, r + 1):
                if dx * dx + dy * dy <= r2:
                    set_px(cx + dx, cy + dy, c)

    font_path = find_bold_font()
    f_title = ImageFont.truetype(font_path, 20)
    f_sub = ImageFont.truetype(font_path, 11)
    f_lbl = ImageFont.truetype(font_path, 8)
    f_key = ImageFont.truetype(font_path, 10)

    def draw_text(x, y, text, font, color, center_x=None, shadow_color=None):
        tmp = Image.new("1", (640, 60), 0)
        d = ImageDraw.Draw(tmp)
        bbox = d.textbbox((0, 0), text, font=font)
        tw, th = bbox[2] - bbox[0], bbox[3] - bbox[1]
        if center_x is not None:
            x = int(center_x - tw // 2)
        d.text((-bbox[0], -bbox[1]), text, font=font, fill=1)
        px = tmp.load()
        if shadow_color is not None:
            for yy in range(th + 2):
                for xx in range(tw + 2):
                    if xx < 640 and yy < 60 and px[xx, yy]:
                        set_px(x + xx + 1, y + yy + 1, shadow_color)
        for yy in range(th + 2):
            for xx in range(tw + 2):
                if xx < 640 and yy < 60 and px[xx, yy]:
                    set_px(x + xx, y + yy, color)

    # 1. Outer wood trim
    draw_rect(0, 0, W - 1, H - 1, 1)
    draw_rect(1, 1, W - 2, H - 2, 3)
    draw_rect(2, 2, W - 3, H - 3, 3)

    # 2. Top Arcade Marquee (y=6..80, x=10..629)
    fill_rect(10, 6, 629, 80, 1)
    draw_rect(10, 6, 629, 80, 3)
    draw_rect(12, 8, 627, 78, 6)
    draw_rect(13, 9, 626, 77, 6)
    fill_rect(16, 12, 623, 74, 1)
    draw_rect(16, 12, 623, 74, 7)
    draw_rect(18, 14, 621, 72, 5)

    # Corner golden rivets
    for rx, ry in [(24, 20), (615, 20), (24, 66), (615, 66)]:
        draw_circle(rx, ry, 3, 6)
        set_px(rx - 1, ry - 1, 4)

    # Symmetric retro marquee side stripes (Red - Gold - Red)
    for i, sx in enumerate([36, 44, 52]):
        fill_rect(sx, 22, sx + 3, 64, 6 if i == 1 else 7)
    for i, sx in enumerate([584, 592, 600]):
        fill_rect(sx, 22, sx + 3, 64, 6 if i == 1 else 7)

    draw_text(0, 19, cfg["title"], f_title, 6, center_x=320, shadow_color=7)
    draw_text(0, 49, cfg["subtitle"], f_sub, 4, center_x=320, shadow_color=2)

    # 3. CRT Monitor Bezel around 512x384 game cutout (x=64..575, y=90..473)
    fill_rect(58, 84, 581, 479, 1)
    draw_rect(58, 84, 581, 479, 3)
    draw_rect(60, 86, 579, 477, 2)
    draw_rect(62, 88, 577, 475, 5)
    draw_rect(63, 89, 576, 474, 1)

    # 4. Left Side Panel (x=5..55, y=90..382): Arcade Shortcuts + Coin Slot
    fill_rect(5, 90, 55, 382, 1)
    draw_rect(5, 90, 55, 382, 6)
    draw_text(0, 96, cfg["left_header"], f_key, 6, center_x=30)
    fill_rect(10, 110, 50, 111, 7)

    yy = 124
    for lbl, key, bcol, tcol in cfg["left_items"]:
        draw_text(0, yy, lbl, f_lbl, 4, center_x=30)
        fill_rect(7, yy + 12, 53, yy + 27, 7 if bcol == 7 else 2)
        draw_rect(7, yy + 12, 53, yy + 27, bcol)
        draw_text(0, yy + 15, key, f_lbl, tcol, center_x=30)
        yy += 51

    # Retro Coin Slot Box (bottom-left, y=390..470)
    fill_rect(7, 390, 53, 470, 1)
    draw_rect(7, 390, 53, 470, 3)
    draw_rect(9, 392, 51, 468, 2)
    fill_rect(16, 400, 44, 424, 7)
    draw_rect(16, 400, 44, 424, 6)
    draw_text(0, 406, cfg["coin_label"], f_lbl, 6, center_x=30)
    fill_rect(27, 434, 33, 458, 3)
    fill_rect(29, 437, 31, 455, 1)
    draw_rect(27, 434, 33, 458, 4)

    # 5. Right Side Panel (x=584..634, y=90..345): Betting Keys + Joystick
    fill_rect(584, 90, 634, 345, 1)
    draw_rect(584, 90, 634, 345, 6)
    draw_text(0, 96, cfg["right_header"], f_key, 6, center_x=609)
    fill_rect(589, 110, 629, 111, 5)

    yy = 122
    for lbl, key, col in cfg["right_items"]:
        draw_text(0, yy, lbl, f_lbl, 4, center_x=609)
        fill_rect(586, yy + 12, 632, yy + 27, 2)
        draw_rect(586, yy + 12, 632, yy + 27, col)
        draw_text(0, yy + 15, key, f_lbl, col, center_x=609)
        yy += 43

    # Retro Arcade Joystick & Push-Buttons (bottom-right, y=354..470)
    fill_rect(584, 354, 634, 470, 1)
    draw_rect(584, 354, 634, 470, 3)
    draw_circle(609, 396, 12, 2)
    draw_circle(609, 396, 8, 3)
    fill_rect(607, 376, 611, 396, 4)
    draw_circle(609, 372, 10, 7)
    draw_circle(606, 369, 3, 4)
    draw_circle(599, 432, 9, 3)
    draw_circle(599, 432, 7, 6)
    draw_circle(597, 430, 2, 4)
    draw_circle(619, 448, 9, 3)
    draw_circle(619, 448, 7, 5)
    draw_circle(617, 446, 2, 4)

    # 6. Exact 512x384 game screen cutout = color 0
    fill_rect(64, 90, 575, 473, 0)

    raw_path = os.path.join(out_dir, f"arcade_frame0_{lang}.raw")
    lzh_path = os.path.join(out_dir, f"arcade_frame0_{lang}.lzh")
    png_path = os.path.join(out_dir, f"arcade_bezel_{lang}_preview.png")

    with open(raw_path, "wb") as f:
        f.write(struct.pack("<II", W, H))
        f.write(buf)

    subprocess.run([lzhuf_bin, raw_path, lzh_path], check=True)
    cdata = open(lzh_path, "rb").read()
    print(f"[{lang.upper()}] Arcade bezel compressed size: {len(cdata)} B (max {MAX_LZH_SIZE} B) -> {'FITS!' if len(cdata) <= MAX_LZH_SIZE else 'TOO BIG!'}")
    assert len(cdata) <= MAX_LZH_SIZE, f"[{lang}] Arcade bezel too large ({len(cdata)} > {MAX_LZH_SIZE})!"

    img = Image.new("RGB", (W, H))
    px = img.load()
    for y in range(H):
        for x in range(W):
            c = buf[y * W + x]
            px[x, y] = (18, 24, 34) if c == 0 else ARCADE_PAL[c]
    img.save(png_path)
    return raw_path, lzh_path, png_path


def main():
    parser = argparse.ArgumentParser(description="Generate K-Race 2001 Retro Arcade Cabinet Bezel.")
    parser.add_argument("--lang", choices=["vi", "en", "all"], default="all")
    parser.add_argument("--out-dir", default="build")
    parser.add_argument("--lzhuf", default="./lzhuf_enc")
    args = parser.parse_args()

    langs = ["vi", "en"] if args.lang == "all" else [args.lang]
    for lang in langs:
        generate_bezel(lang, args.out_dir, args.lzhuf)


if __name__ == "__main__":
    main()
