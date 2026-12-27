#!/usr/bin/env python3
"""
K-Race 2001 Remaster v2.3 Unified Builder (Vietnamese & English Editions)
Remastered by Bonano

Features:
- Retro Arcade Cabinet 640x480 8-color bezel replacing the original IE frame
- Full Vietnamese 8x8 pixel ROM font + 100% localized Z80 CPU2 ROM & Win32 UI (vi)
- Clean English Remaster ROM credit + Win32 UI polish (en)
- Windows 10/11 fixes:
  * Bypass KRACE.EXE filename lock
  * Unblock WM_SYSCOMMAND + prevent Alt+Tab / Win+D from closing the game
  * Full DirectDraw surface + palette restore on focus regain
  * F1 Help works in both Mouse & Keyboard modes and closes on SPACE
  * Native DirectInput mouse & original in-game cursor preserved (zero drift)
  * Borderless fullscreen on direct KRACE.EXE launch (WS_POPUP)
  * 1-click Windowed HD launcher via official FunkyFr3sh/cnc-ddraw (zero mouse hooks)
"""
import argparse
import os
import shutil
import struct
import subprocess
import sys
import zipfile
from PIL import Image

from gen_arcade_bezel import ARCADE_PAL, generate_bezel

VERSION = "v2.3"

# LZHUF constants matching KRACE.EXE decompressor
N, F, THRESHOLD = 4096, 60, 2
N_CHAR = 256 - THRESHOLD + F
T = N_CHAR * 2 - 1
R = T - 1
MAX_FREQ = 0x8000

# All Blob 2 (Z80 CPU 2 ROM) Vietnamese translations (exact byte lengths!)
# Note: space in status/audit = 0x25; space in betting screen (0x1fe0..0x21c4) = 0x4B!
BLOB2_PATCHES_VI = [
    # Status messages (0x09f1..0x0a78), each 11 bytes, space=0x25
    (0x09f1, 11, "  NẠP XU   ", 0x25),
    (0x09fe, 11, "    LỖI    ", 0x25),
    (0x0a0a, 11, " ĐẶT CƯỢC  ", 0x25),
    (0x0a16, 11, "BẤM BẮT ĐẦU", 0x25),
    (0x0a23, 11, " ĐỔI TỶ LỆ ", 0x25),
    (0x0a2f, 11, "  KHAY XU  ", 0x25),
    (0x0a3c, 11, " HẾT GIỜ!  ", 0x25),
    (0x0a48, 11, "  RÚT XU   ", 0x25),
    (0x0a55, 11, "    LỖI    ", 0x25),
    (0x0a61, 11, "  KHAY XU  ", 0x25),
    (0x0a6e, 11, "TRẢ QUÁ HẠN", 0x25),
    # WIN / WON
    (0x0aae,  3, "ĂN ", 0x25),
    (0x0ab2,  3, "ĂN!", 0x25),
    # INSERT COIN
    (0x0aff, 11, "  NẠP XU   ", 0x25),
    # Audit / Setup menu
    (0x0c02, 10, " MỨC CƯỢC ", 0x25),
    (0x0c0d, 16, "GIỚI HẠN ĐẶT XU ", 0x25),
    (0x0c1e, 16, "1 XU      ĐIỂM  ", 0x25),
    (0x0c2f,  5, "SỔ XU", 0x25),
    (0x0c35, 12, "XU TRONG HỘP", 0x25),
    (0x0c50,  5, " DẤU ", 0x25),
    (0x0c5a, 13, " QUA PHẢI    ", 0x25),
    (0x0c6c, 12, " QUA TRÁI   ", 0x25),
    (0x0c7d,  3, "LÊN", 0x25),
    (0x0c85,  5, "XUỐNG", 0x25),
    (0x0c8b,  7, "TIẾP   ", 0x25),
    (0x0d1a,  5, "SỐ XU", 0x25),
    # Betting screen (space = 0x4B!)
    (0x1fe1,  9, "TỶ LỆ CŨ ", 0x4B),
    (0x1fed,  7, "5 VÁN  ", 0x4B),
    (0x2006,  7, "GẦN ĐÂY", 0x4B),
    (0x20e7,  4, "TỶLỆ", 0x4B),
    (0x2107,  3, "ĐẶT", 0x4B),
    (0x213c,  7, "ĐẦU ĐUA", 0x4B),
    (0x215b,  8, "NƯỚC RÚT", 0x4B),
    (0x217b,  8, "TĂNG TỐC", 0x4B),
    (0x21ad, 20, "VIỆT HÓA BỞI BONANO ", 0x4B),
    # Boot RAM check
    (0x264d, 16, "KIỂM TRA RAM LƯU", 0x25),
    (0x265d, 11, "TỔNG KIỂM  ", 0x25),
    (0x2668, 16, "KIỂM TRA RAM CHG", 0x25),
]

# English Edition keeps all original arcade English ROM strings intact,
# updating only the bottom credit banner at 0x21ad (20 bytes).
BLOB2_PATCHES_EN = [
    (0x21ad, 20, "REMASTERED BY BONANO", 0x4B),
]

# 8x8 crisp pixel bitmap definitions for Vietnamese uppercase glyphs ('.'=bg 1, '#'=fg 3)
# Bottom-aligned at y=7 with 2px bold stems matching original arcade A..Z (y=1..7).
GLYPHS_8X8 = {
    'Á': ["....##..", "...##...", "..####..", ".##..##.", ".##..##.", ".######.", ".##..##.", ".##..##."],
    'À': ["..##....", "...##...", "..####..", ".##..##.", ".##..##.", ".######.", ".##..##.", ".##..##."],
    'Ả': ["...###..", "....##..", "..####..", ".##..##.", ".##..##.", ".######.", ".##..##.", ".##..##."],
    'Ạ': ["........", "..####..", ".##..##.", ".##..##.", ".######.", ".##..##.", "........", "...##..."],
    'Ă': [".##..##.", "..####..", "..####..", ".##..##.", ".##..##.", ".######.", ".##..##.", ".##..##."],
    'Ắ': [".#.#.##.", "..###...", "..####..", ".##..##.", ".##..##.", ".######.", ".##..##.", ".##..##."],
    'Ặ': [".##..##.", "..####..", ".##..##.", ".##..##.", ".######.", ".##..##.", "........", "...##..."],
    'Â': ["...##...", "..#..#..", "..####..", ".##..##.", ".##..##.", ".######.", ".##..##.", ".##..##."],
    'Ầ': [".#.##...", "..#..#..", "..####..", ".##..##.", ".##..##.", ".######.", ".##..##.", ".##..##."],
    'Ấ': ["..##.##.", ".#..#...", "..####..", ".##..##.", ".##..##.", ".######.", ".##..##.", ".##..##."],
    'Đ': ["........", ".#####..", ".##..##.", ".##...##", "####..##", ".##...##", ".##..##.", ".#####.."],
    'Ê': ["...##...", "..#..#..", "..######", "..##....", "..#####.", "..##....", "..##....", "..######"],
    'Ế': ["..##.##.", ".#..#...", "..######", "..##....", "..#####.", "..##....", "..##....", "..######"],
    'Ể': ["..##.##.", ".#.#.#..", "..######", "..##....", "..#####.", "..##....", "..##....", "..######"],
    'Ệ': ["...##...", "..#..#..", "..######", "..##....", "..#####.", "..######", "........", "....##.."],
    'Í': ["....##..", "...##...", "..####..", "...##...", "...##...", "...##...", "...##...", "..####.."],
    'Ó': ["....##..", "...##...", "..#####.", ".##...##", ".##...##", ".##...##", ".##...##", "..#####."],
    'Ố': ["..##.##.", ".#..#...", "..#####.", ".##...##", ".##...##", ".##...##", ".##...##", "..#####."],
    'Ổ': ["..##.##.", ".#.#.#..", "..#####.", ".##...##", ".##...##", ".##...##", ".##...##", "..#####."],
    'Ỗ': [".##..##.", "..#.##..", "..#####.", ".##...##", ".##...##", ".##...##", ".##...##", "..#####."],
    'Ộ': ["...##...", "..#..#..", "..#####.", ".##...##", ".##...##", "..#####.", "........", "...##..."],
    'Ờ': [".##.....", "..#...##", "..#####.", ".##..##.", ".##..##.", ".##..##.", ".##..##.", "..####.."],
    'Ớ': ["....##..", "...#..##", "..#####.", ".##..##.", ".##..##.", ".##..##.", ".##..##.", "..####.."],
    'Ở': ["..##....", ".#.#..##", "..#####.", ".##..##.", ".##..##.", ".##..##.", ".##..##.", "..####.."],
    'Ợ': ["......#.", "..####.#", ".##..##.", ".##..##.", ".##..##.", "..####..", "........", "...##..."],
    'Ú': ["....##..", "...##...", ".##...##", ".##...##", ".##...##", ".##...##", ".##...##", "..#####."],
    'Ũ': [".##..#..", ".#.##...", ".##...##", ".##...##", ".##...##", ".##...##", ".##...##", "..#####."],
    'Ư': ["........", "......##", ".##..###", ".##..##.", ".##..##.", ".##..##.", ".##..##.", "..####.."],
    'Ứ': ["...##.##", "..##..##", ".##..###", ".##..##.", ".##..##.", ".##..##.", ".##..##.", "..####.."],
    'Ừ': [".##...##", "..#...##", ".##..###", ".##..##.", ".##..##.", ".##..##.", ".##..##.", "..####.."],
    'Ử': ["..##..##", ".#.#..##", ".##..###", ".##..##.", ".##..##.", ".##..##.", ".##..##.", "..####.."],
    'Ự': ["......##", ".##..###", ".##..##.", ".##..##.", ".##..##.", "..####..", "........", "...##..."],
    'Ỷ': ["...###..", "....##..", ".##...##", "..##.##.", "...###..", "...##...", "...##...", "...##..."],
}

EXE_STR_PATCHES_VI = [
    (0x38bd0,  7, "Rut xu"),
    (0x38be8,  7, "Nap xu"),
    (0x38c00, 11, "vui ve!"),
    (0x38c14,  7, "Thoat"),
    (0x38c28,  7, "H.Dan"),
    (0x38c3c,  7, "Choi"),
    (0x38c54, 31, "Viet hoa: Bonano & Topo Shop"),
    (0x38c9c, 31, "Viet hoa boi Bonano"),
    (0x38cec, 27, "Loi ten tep thuc thi"),
    (0x38d08,  7, "Chu y"),
    (0x38d5c,  7, "Mo"),
    (0x38d6c,  7, "Di"),
    (0x38d7c, 11, "TRANG WEB"),
    (0x38d90, 79, "Tep (F)  Sua (E)  Xem (V)  Ua thich (A)  Cong cu (T)  Tro giup (H)"),
    (0x39110,  7, "SPACE!"),
    (0x39198, 19, "PHIM TAT (SPACE=OK)"),
    (0x391dc, 15, " - Viet Hoa"),
    (0x39204, 11, "K-RACE 2001"),
    (0x39214, 19, "Chon cach choi:"),
    (0x39260,  7, "Chuot"),
    (0x39278, 11, "Ban phim"),
    (0x392d4, 15, "%s dang chay"),
]

EXE_STR_PATCHES_EN = [
    (0x38c54, 31, "Remastered by Bonano - Topo Shop"),
    (0x38c9c, 31, "Remastered by Bonano (Arcade)"),
    (0x39110,  7, "SPACE!"),
    (0x39198, 19, "KEY MAP (SPACE=OK)"),
    (0x391dc, 15, " - Remaster"),
    (0x39204, 11, "K-RACE 2001"),
    (0x39214, 19, "Select Control:"),
    (0x39260,  7, "Mouse"),
    (0x39278, 11, "Keyboard"),
]

RSRC_UTF16_PATCHES_VI = [
    ("DIPSW  1", "GẠT    1"),
    ("DIPSW  2", "GẠT    2"),
    ("DIPSW  3", "GẠT    3"),
    ("DIPSW  4", "GẠT    4"),
    ("DIPSW  5", "GẠT    5"),
    ("DIPSW  6", "GẠT    6"),
    ("Setup System, Please Wait......", "Đang thiết lập hệ thống........"),
]


def ensure_lzhuf_encoder(src_dir: str, build_dir: str) -> str:
    exe_name = "lzhuf_enc.exe" if os.name == "nt" else "lzhuf_enc"
    bin_path = os.path.join(build_dir, exe_name)
    if os.path.exists(bin_path):
        return bin_path
    c_src = os.path.join(src_dir, "lzhuf_enc.c")
    if not os.path.exists(c_src):
        raise FileNotFoundError(f"Missing {c_src}")
    compiler = shutil.which("gcc") or shutil.which("clang") or shutil.which("cc")
    if not compiler:
        raise RuntimeError("No C compiler (gcc/clang/cc) found to build lzhuf_enc.c")
    print(f"Compiling {c_src} -> {bin_path} using {compiler}...")
    subprocess.run([compiler, "-O2", c_src, "-o", bin_path], check=True)
    return bin_path


def lzhuf_decompress(buf: bytes, offset: int, d_code: bytes, d_len: bytes):
    textsize = struct.unpack_from("<I", buf, offset)[0]
    pos = offset + 4
    getbuf = 0
    getlen = 0

    def getbit():
        nonlocal pos, getbuf, getlen
        while getlen <= 8:
            b = buf[pos] if pos < len(buf) else 0
            pos += 1
            getbuf |= (b << (8 - getlen)) & 0xFFFF
            getlen += 8
        bit = 1 if (getbuf & 0x8000) else 0
        getbuf = (getbuf << 1) & 0xFFFF
        getlen -= 1
        return bit

    def getbyte():
        nonlocal pos, getbuf, getlen
        while getlen <= 8:
            b = buf[pos] if pos < len(buf) else 0
            pos += 1
            getbuf |= (b << (8 - getlen)) & 0xFFFF
            getlen += 8
        val = (getbuf >> 8) & 0xFF
        getbuf = (getbuf << 8) & 0xFFFF
        getlen -= 8
        return val

    freq = [0] * (T + 1)
    prnt = [0] * (T + N_CHAR)
    son = [0] * T
    for i in range(N_CHAR):
        freq[i] = 1
        son[i] = i + T
        prnt[i + T] = i
    i, j = 0, N_CHAR
    while j <= R:
        freq[j] = freq[i] + freq[i + 1]
        son[j] = i
        prnt[i] = prnt[i + 1] = j
        i += 2
        j += 1
    freq[T] = 0xFFFF
    prnt[R] = 0

    def reconst():
        j_idx = 0
        for ii in range(T):
            if son[ii] >= T:
                freq[j_idx] = (freq[ii] + 1) >> 1
                son[j_idx] = son[ii]
                j_idx += 1
        ii, j_idx = 0, N_CHAR
        while j_idx < T:
            k = ii + 1
            f_val = freq[j_idx] = freq[ii] + freq[k]
            k = j_idx - 1
            while f_val < freq[k]:
                k -= 1
            k += 1
            l_len = j_idx - k
            freq[k + 1 : k + 1 + l_len] = freq[k : k + l_len]
            freq[k] = f_val
            son[k + 1 : k + 1 + l_len] = son[k : k + l_len]
            son[k] = ii
            ii += 2
            j_idx += 1
        for ii in range(T):
            k = son[ii]
            if k >= T:
                prnt[k] = ii
            else:
                prnt[k] = prnt[k + 1] = ii

    def update(c):
        if freq[R] == MAX_FREQ:
            reconst()
        c = prnt[c + T]
        while True:
            freq[c] += 1
            k = freq[c]
            l_idx = c + 1
            if k > freq[l_idx]:
                while k > freq[l_idx + 1]:
                    l_idx += 1
                freq[c] = freq[l_idx]
                freq[l_idx] = k
                ii = son[c]
                prnt[ii] = l_idx
                if ii < T:
                    prnt[ii + 1] = l_idx
                jj = son[l_idx]
                son[l_idx] = ii
                prnt[jj] = c
                if jj < T:
                    prnt[jj + 1] = c
                son[c] = jj
                c = l_idx
            c = prnt[c]
            if c == 0:
                break

    text_buf = bytearray([0x20] * N)
    r = N - F
    out = bytearray(textsize)
    count = 0
    while count < textsize:
        c = son[R]
        while c < T:
            c = son[c + getbit()]
        c -= T
        update(c)
        if c < 256:
            out[count] = c
            text_buf[r] = c
            r = (r + 1) & (N - 1)
            count += 1
        else:
            b = getbyte()
            ii = d_code[b] << 6
            jj = d_len[b] - 2
            while jj > 0:
                b = ((b << 1) | getbit()) & 0xFF
                jj -= 1
            dist = ii | (b & 0x3F)
            src_i = (r - dist - 1) & (N - 1)
            for k in range(c - 255 + THRESHOLD):
                ch = text_buf[(src_i + k) & (N - 1)]
                out[count] = ch
                text_buf[r] = ch
                r = (r + 1) & (N - 1)
                count += 1
    consumed = ((pos - offset) - (getlen >> 3) + 3) & ~3
    chk_off = offset + consumed
    exp_chk = struct.unpack_from("<I", buf, chk_off)[0]
    act_chk = sum(out) & 0xFFFFFFFF
    assert exp_chk == act_chk, f"Checksum mismatch: {hex(exp_chk)} vs {hex(act_chk)}"
    return bytearray(out), chk_off + 4


def get_ddraw_ini(lang: str) -> str:
    hdr = (
        "; Cau hinh chuan cnc-ddraw v2.3 - Khong can thiep chuot (hook=1, handlemouse=false), 0ms OpenGL!\r\n"
        if lang == "vi"
        else "; cnc-ddraw v2.3 optimal config - Zero mouse hooking (hook=1, handlemouse=false), 0ms OpenGL!\r\n"
    )
    return hdr + (
        "[ddraw]\r\n"
        "width=960\r\n"
        "height=720\r\n"
        "fullscreen=false\r\n"
        "windowed=true\r\n"
        "border=true\r\n"
        "resizable=true\r\n"
        "maintas=false\r\n"
        "boxing=false\r\n"
        "renderer=opengl\r\n"
        "nonexclusive=false\r\n"
        "vsync=false\r\n"
        "maxfps=-1\r\n"
        "maxgameticks=-1\r\n"
        "handlemouse=false\r\n"
        "adjmouse=false\r\n"
        "devmode=true\r\n"
        "noactivateapp=true\r\n"
        "hook=1\r\n"
    )


def get_companion_files(lang: str) -> dict[str, bytes]:
    ddraw_ini = get_ddraw_ini(lang).encode("utf-8")

    if lang == "vi":
        fix_bat = (
            "@echo off\r\n"
            "chcp 65001 >nul\r\n"
            "echo ============================================================\r\n"
            "echo   K-RACE 2001 VIET HOA v2.3 - TU DONG SUA LOI MAU WIN 10/11\r\n"
            "echo   Remastered by Bonano (Tai tro boi Topo Shop)\r\n"
            "echo ============================================================\r\n"
            "set \"EXE=%~dp0KRACE.EXE\"\r\n"
            "reg add \"HKCU\\Software\\Microsoft\\Windows NT\\CurrentVersion\\AppCompatFlags\\Layers\" /v \"%EXE%\" /t REG_SZ /d \"~ 256COLOR 640X480\" /f >nul\r\n"
            "if %errorlevel%==0 (\r\n"
            "  echo [OK] Da bat che do tuong thich 256 mau + 640x480 cho KRACE.EXE!\r\n"
            "  echo Ban co the mo KRACE.EXE de choi toan man hinh ngay.\r\n"
            ") else (\r\n"
            "  echo [LOI] Khong ghi duoc Registry. Hay chay file nay bang Run as Administrator.\r\n"
            ")\r\n"
            "pause\r\n"
        ).encode("utf-8")

        windowed_bat = (
            "@echo off\r\n"
            "chcp 65001 >nul\r\n"
            "echo ============================================================\r\n"
            "echo   K-RACE 2001 VIET HOA v2.3 - BAT CHE DO CUA SO 32-BIT HD\r\n"
            "echo   Remastered by Bonano\r\n"
            "echo ============================================================\r\n"
            "set \"DIR=%~dp0\"\r\n"
            "set \"EXE=%DIR%KRACE.EXE\"\r\n"
            "reg delete \"HKCU\\Software\\Microsoft\\Windows NT\\CurrentVersion\\AppCompatFlags\\Layers\" /v \"%EXE%\" /f >nul 2>&1\r\n"
            "if exist \"%DIR%ddraw.dll\" (\r\n"
            "  echo [OK] Da co san ddraw.dll! Dang mo game che do cua so...\r\n"
            "  start \"\" /D \"%DIR%\" \"%EXE%\"\r\n"
            "  exit /b 0\r\n"
            ")\r\n"
            "echo Dang tai cnc-ddraw (ddraw.dll) tu GitHub chinh thuc...\r\n"
            "set \"ZIP=%TEMP%\\cnc-ddraw.zip\"\r\n"
            "set \"URL=https://github.com/FunkyFr3sh/cnc-ddraw/releases/latest/download/cnc-ddraw.zip\"\r\n"
            "curl.exe -fSL \"%URL%\" -o \"%ZIP%\"\r\n"
            "if not exist \"%ZIP%\" (\r\n"
            "  powershell -NoProfile -ExecutionPolicy Bypass -Command \"[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12; Invoke-WebRequest -Uri '%URL%' -OutFile '%ZIP%' -UseBasicParsing\"\r\n"
            ")\r\n"
            "if exist \"%ZIP%\" (\r\n"
            "  tar -xf \"%ZIP%\" -C \"%DIR%\" ddraw.dll >nul 2>&1\r\n"
            "  if not exist \"%DIR%ddraw.dll\" (\r\n"
            "    powershell -NoProfile -ExecutionPolicy Bypass -Command \"Add-Type -AssemblyName System.IO.Compression.FileSystem; $z=[System.IO.Compression.ZipFile]::OpenRead('%ZIP%'); $e=$z.Entries | Where-Object { $_.Name -eq 'ddraw.dll' } | Select-Object -First 1; [System.IO.Compression.ZipFileExtensions]::ExtractToFile($e, '%DIR%ddraw.dll', $true); $z.Dispose()\"\r\n"
            "  )\r\n"
            "  del /f /q \"%ZIP%\" >nul 2>&1\r\n"
            ")\r\n"
            "if exist \"%DIR%ddraw.dll\" (\r\n"
            "  echo [OK] Da cai dat xong ddraw.dll! Dang mo game che do cua so 960x720...\r\n"
            "  echo (Bam Alt+Enter de doi Cua so / Toan man hinh bat ky luc nao)\r\n"
            "  start \"\" /D \"%DIR%\" \"%EXE%\"\r\n"
            ") else (\r\n"
            "  echo [LOI] Khong tai duoc ddraw.dll. Ban hay tai thu cong cnc-ddraw.zip tai:\r\n"
            "  echo https://github.com/FunkyFr3sh/cnc-ddraw/releases/latest\r\n"
            "  echo va chep duy nhat file ddraw.dll vao chung thu muc voi KRACE.EXE.\r\n"
            "  pause\r\n"
            ")\r\n"
        ).encode("utf-8")

        readme_txt = """========================================================================
  K-RACE 2001 (ĐUA NGỰA XÈNG) — BẢN VIỆT HÓA & REMASTER v2.3 (PC)
========================================================================
Remaster & Việt hóa bởi Bonano (Tài trợ bởi Topo Shop).
Chia sẻ miễn phí cho cộng đồng — Nghiêm cấm mua bán, thương mại hóa!

1. TÍNH NĂNG NỔI BẬT (v2.3)
------------------------------------------------------------------------
- Khung máy thùng Arcade Cabinet hoài niệm (640x480, 8 màu sắc nét),
  loại bỏ hoàn toàn giao diện giả lập trình duyệt cũ.
- Việt hóa 100% cả 2 tầng:
  + Tầng 1 (KRACE.EXE): Giao diện Windows, hộp thoại chọn điều khiển,
    bảng phím tắt, menu và công tắc DIPSW (GẠT 1–6), nhúng UTF-8 Manifest.
  + Tầng 2 (krace.exp — ROM Arcade CPU 2 & GFX Blob 5): Tích hợp bộ
    font pixel tiếng Việt có dấu 8x8 thẳng hàng trực tiếp vào ROM đồ họa,
    dịch đầy đủ TỶ LỆ CŨ / TỶ LỆ MỚI, 5 VÁN GẦN ĐÂY, ĐẦU ĐUA, NƯỚC RÚT,
    TĂNG TỐC, NẠP XU, ĐẶT CƯỢC, BẤM BẮT ĐẦU, ĂN!, KHAY XU, SỔ XU...
- Tối ưu toàn diện cho Windows 10/11:
  + Chống thoát game khi bấm Alt+Tab / Win+D và tự khôi phục bề mặt DirectDraw.
  + Chế độ cửa sổ 32-bit HD (960x720, OpenGL) giữ nguyên con trỏ gốc trong
    game và chuột DirectInput mượt mà không trôi, bấm Alt+Enter để chuyển
    Cửa sổ <-> Toàn màn hình bất kỳ lúc nào.
  + Chạy trực tiếp KRACE.EXE (không có ddraw.dll) mở toàn màn hình không viền.
  + Phím F1 mở hướng dẫn hoạt động cả chế độ Chuột & Bàn phím (SPACE để đóng).

2. HƯỚNG DẪN CHƠI TRÊN WINDOWS 10/11
------------------------------------------------------------------------
Cách 1 (Khuyên dùng — Chế độ Cửa sổ 32-bit HD 960x720, không đổi độ phân giải):
  1. Giải nén toàn bộ thư mục ra ổ cứng.
  2. Nhấp đúp "Bat_Che_Do_Cua_So_HD.bat".
  3. Lần đầu chạy, script sẽ tự tải ddraw.dll (cnc-ddraw chính thức) và mở game.
  4. Nhấn Alt+Enter để chuyển đổi nhanh giữa Cửa sổ và Toàn màn hình.

Cách 2 (Toàn màn hình gốc 640x480):
  1. Nếu đã tải ddraw.dll, tạm xóa hoặc di chuyển file ddraw.dll ra chỗ khác.
  2. Chạy "Fix_Mau_Win10_11.bat" (1 lần duy nhất).
  3. Mở trực tiếp KRACE.EXE để chơi toàn màn hình không viền.

3. BẢNG PHÍM TẮT TRONG GAME
------------------------------------------------------------------------
- F8 + F9 : Nạp xu (Key In)
- F8 + F12: Rút xu (Key Out)
- ENTER   : Bắt đầu đua / Đổi tỷ lệ (START)
- F1      : Mở bảng hướng dẫn & phím tắt (nhấn SPACE để đóng)
- Alt+Enter: Đổi Cửa sổ / Toàn màn hình (khi chạy chế độ Cửa sổ HD)
- Alt+Tab / Win+D : Chuyển cửa sổ xuống thanh tác vụ (không bị thoát game)
- ESC     : Thoát game
- Phím đặt cược 15 cặp ngựa:
    Q (1-6) | W (1-5) | E (1-4) | R (1-3) | T (1-2)
    A (2-6) | S (2-5) | D (2-4) | F (2-3)
    I (3-6) | O (3-5) | P (3-4)
    K (4-6) | L (4-5)
    . (5-6)

4. LUẬT CHƠI QUINELLA 6 NGỰA
------------------------------------------------------------------------
- Mỗi ván có 6 con ngựa (#1 đến #6). Chọn đặt xu vào 1 hoặc nhiều cặp
  trong 15 cặp (1-2 đến 5-6). Nếu 2 con ngựa trong cặp về NHẤT và NHÌ
  (không phân biệt thứ tự), bạn thắng: Tiền ăn = Xu cược x Tỷ lệ (Odds).
- 3 chỉ số phong độ:
  + ĐẦU ĐUA  (Starter) : Bứt tốc đoạn đầu.
  + NƯỚC RÚT (Finisher): Bứt phá giai đoạn về đích.
  + TĂNG TỐC (Sprinter): Duy trì tốc độ cao giữa đường đua.
- Nếu chưa ưng bảng tỷ lệ (và chưa đặt cược), nhấn ENTER để ĐỔI TỶ LỆ mới.

Chúc bạn chơi game vui vẻ!
""".encode("utf-8-sig")

        return {
            "Fix_Mau_Win10_11.bat": fix_bat,
            "Bat_Che_Do_Cua_So_HD.bat": windowed_bat,
            "ddraw.ini": ddraw_ini,
            "HUONG_DAN_CAI_DAT.txt": readme_txt,
        }

    # English edition companion files
    fix_bat_en = (
        "@echo off\r\n"
        "chcp 65001 >nul\r\n"
        "echo ============================================================\r\n"
        "echo   K-RACE 2001 REMASTER v2.3 - WIN 10/11 256-COLOR FIX\r\n"
        "echo   Remastered by Bonano (Arcade Cabinet Edition)\r\n"
        "echo ============================================================\r\n"
        "set \"EXE=%~dp0KRACE.EXE\"\r\n"
        "reg add \"HKCU\\Software\\Microsoft\\Windows NT\\CurrentVersion\\AppCompatFlags\\Layers\" /v \"%EXE%\" /t REG_SZ /d \"~ 256COLOR 640X480\" /f >nul\r\n"
        "if %errorlevel%==0 (\r\n"
        "  echo [OK] Enabled 256-color + 640x480 compatibility mode for KRACE.EXE!\r\n"
        "  echo You can launch KRACE.EXE directly for borderless fullscreen.\r\n"
        ") else (\r\n"
        "  echo [ERROR] Failed to write Registry. Please run as Administrator.\r\n"
        ")\r\n"
        "pause\r\n"
    ).encode("utf-8")

    windowed_bat_en = (
        "@echo off\r\n"
        "chcp 65001 >nul\r\n"
        "echo ============================================================\r\n"
        "echo   K-RACE 2001 REMASTER v2.3 - WINDOWED 32-BIT HD LAUNCHER\r\n"
        "echo   Remastered by Bonano\r\n"
        "echo ============================================================\r\n"
        "set \"DIR=%~dp0\"\r\n"
        "set \"EXE=%DIR%KRACE.EXE\"\r\n"
        "reg delete \"HKCU\\Software\\Microsoft\\Windows NT\\CurrentVersion\\AppCompatFlags\\Layers\" /v \"%EXE%\" /f >nul 2>&1\r\n"
        "if exist \"%DIR%ddraw.dll\" (\r\n"
        "  echo [OK] ddraw.dll ready! Launching K-Race 2001 in Windowed HD mode...\r\n"
        "  start \"\" /D \"%DIR%\" \"%EXE%\"\r\n"
        "  exit /b 0\r\n"
        ")\r\n"
        "echo Downloading official cnc-ddraw (ddraw.dll) from GitHub...\r\n"
        "set \"ZIP=%TEMP%\\cnc-ddraw.zip\"\r\n"
        "set \"URL=https://github.com/FunkyFr3sh/cnc-ddraw/releases/latest/download/cnc-ddraw.zip\"\r\n"
        "curl.exe -fSL \"%URL%\" -o \"%ZIP%\"\r\n"
        "if not exist \"%ZIP%\" (\r\n"
        "  powershell -NoProfile -ExecutionPolicy Bypass -Command \"[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12; Invoke-WebRequest -Uri '%URL%' -OutFile '%ZIP%' -UseBasicParsing\"\r\n"
        ")\r\n"
        "if exist \"%ZIP%\" (\r\n"
        "  tar -xf \"%ZIP%\" -C \"%DIR%\" ddraw.dll >nul 2>&1\r\n"
        "  if not exist \"%DIR%ddraw.dll\" (\r\n"
        "    powershell -NoProfile -ExecutionPolicy Bypass -Command \"Add-Type -AssemblyName System.IO.Compression.FileSystem; $z=[System.IO.Compression.ZipFile]::OpenRead('%ZIP%'); $e=$z.Entries | Where-Object { $_.Name -eq 'ddraw.dll' } | Select-Object -First 1; [System.IO.Compression.ZipFileExtensions]::ExtractToFile($e, '%DIR%ddraw.dll', $true); $z.Dispose()\"\r\n"
        "  )\r\n"
        "  del /f /q \"%ZIP%\" >nul 2>&1\r\n"
        ")\r\n"
        "if exist \"%DIR%ddraw.dll\" (\r\n"
        "  echo [OK] Installed ddraw.dll! Launching in 960x720 Windowed HD mode...\r\n"
        "  echo (Press Alt+Enter anytime to toggle Windowed / Fullscreen)\r\n"
        "  start \"\" /D \"%DIR%\" \"%EXE%\"\r\n"
        ") else (\r\n"
        "  echo [ERROR] Could not download ddraw.dll. Please download cnc-ddraw.zip manually:\r\n"
        "  echo https://github.com/FunkyFr3sh/cnc-ddraw/releases/latest\r\n"
        "  echo and copy only ddraw.dll into the same folder as KRACE.EXE.\r\n"
        "  pause\r\n"
        ")\r\n"
    ).encode("utf-8")

    readme_en = """========================================================================
  K-RACE 2001 (HORSE RACING) — ENGLISH REMASTER v2.3 (PC)
========================================================================
Remastered by Bonano (Arcade Cabinet Edition).
Free community release — Not for sale or commercial redistribution.

1. WHAT'S NEW IN REMASTER v2.3
------------------------------------------------------------------------
- Nostalgic Retro Arcade Cabinet Bezel (640x480, 8-color indexed),
  replacing the original fake browser/office frame with a clean arcade
  marquee, CRT bezel, control badges, coin slot, and joystick art.
- Full Windows 10/11 Compatibility & Stability Fixes:
  + Alt+Tab / Win+D no longer terminates the game; DirectDraw primary/back
    surfaces and palette are automatically restored when returning.
  + 1-Click Windowed 32-bit HD Launcher (960x720 OpenGL via cnc-ddraw)
    with zero mouse lag/drift and original in-game cursor intact.
    Press Alt+Enter anytime to toggle Windowed / Fullscreen.
  + Direct KRACE.EXE launch (without ddraw.dll) runs true borderless fullscreen.
  + F1 Help works in both Mouse & Keyboard modes (press SPACE to close).
  + Executable filename lock removed + UTF-8 manifest embedded.

2. HOW TO PLAY ON WINDOWS 10/11
------------------------------------------------------------------------
Option 1 (Recommended — Windowed 32-bit HD 960x720, crisp OpenGL):
  1. Extract the entire folder to your drive.
  2. Double-click "Launch_Windowed_HD.bat".
  3. On first run it automatically fetches official ddraw.dll (cnc-ddraw)
     and starts the game. Press Alt+Enter anytime for fullscreen.

Option 2 (Native 640x480 Borderless Fullscreen):
  1. Remove/rename ddraw.dll if present.
  2. Run "Fix_Colors_Win10_11.bat" once.
  3. Launch KRACE.EXE directly.

3. CONTROLS & SHORTCUTS
------------------------------------------------------------------------
- F8 + F9 : Insert Coin (Key In)
- F8 + F12: Payout / Key Out
- ENTER   : Start Race / Change Odds
- F1      : Help & Key Map (works in Mouse & Keyboard modes; SPACE to close)
- Alt+Enter: Toggle Windowed / Fullscreen (in Windowed HD mode)
- Alt+Tab / Win+D : Switch windows without quitting the game
- ESC     : Exit Game
- Quinella Betting Keys (15 horse pairs):
    Q (1-6) | W (1-5) | E (1-4) | R (1-3) | T (1-2)
    A (2-6) | S (2-5) | D (2-4) | F (2-3)
    I (3-6) | O (3-5) | P (3-4)
    K (4-6) | L (4-5)
    . (5-6)

4. HOW TO PLAY (6-HORSE QUINELLA)
------------------------------------------------------------------------
- Each race features 6 horses (#1 to #6). Bet coins on one or more of the
  15 pairs (1-2 through 5-6). If your pair finishes 1st and 2nd in either
  order, you win: Payout = Bet x Pair Odds.
- Horse form indicators:
  + STARTER  : Early breakaway speed
  + FINISHER : Final-stretch surge
  + SPRINTER : Mid-race cruising speed
- Press ENTER before placing bets to cycle to NEW ODDS.

Enjoy the races!
""".encode("utf-8")

    return {
        "Fix_Colors_Win10_11.bat": fix_bat_en,
        "Launch_Windowed_HD.bat": windowed_bat_en,
        "ddraw.ini": ddraw_ini,
        "README.txt": readme_en,
    }


def build_edition(lang: str, zip_src: str, src_dir: str, build_dir: str, out_dir: str) -> str:
    print(f"\n==================== BUILDING K-RACE 2001 ({lang.upper()}) {VERSION} ====================")
    lang_build_dir = os.path.join(build_dir, lang)
    os.makedirs(lang_build_dir, exist_ok=True)
    os.makedirs(out_dir, exist_ok=True)

    lzhuf_bin = ensure_lzhuf_encoder(src_dir, build_dir)

    with zipfile.ZipFile(zip_src) as zf:
        exe_orig = bytearray(zf.read("K Race/K Race/KRACE.EXE"))
        exp_orig = zf.read("K Race/K Race/krace.exp")
        dat_orig = zf.read("K Race/K Race/KRACE.DAT")

    d_code = exe_orig[0x302f4:0x303f4]
    d_len = exe_orig[0x303f4:0x304f4]

    # Step 1: Decompress original 6 ROM blobs from krace.exp
    exp_dec = bytes(b ^ (i & 0xFF) for i, b in enumerate(exp_orig))
    off = 0
    blobs = []
    for _ in range(6):
        b, off = lzhuf_decompress(exp_dec, off, d_code, d_len)
        blobs.append(b)
    print(f"[{lang.upper()}] Decompressed 6 ROM blobs OK (end off=0x{off:x})")

    # Step 2: Patch ROM blobs (Blob 2 strings + Blob 5 Vietnamese 8x8 pixel font if vi)
    char_to_byte = {}
    for i in range(10):
        char_to_byte[chr(ord('0') + i)] = i
    for i in range(26):
        char_to_byte[chr(ord('A') + i)] = 0x0A + i
    char_to_byte['!'] = 0x24

    b2 = blobs[1]
    if lang == "vi":
        base_chars = set("0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ! ")
        vn_chars = sorted(set(ch for _, _, txt, _ in BLOB2_PATCHES_VI for ch in txt if ch not in base_chars))
        assert len(vn_chars) <= 37, "Too many Vietnamese chars for 0x26..0x4A!"
        for idx, ch in enumerate(vn_chars):
            code = 0x26 + idx
            char_to_byte[ch] = code
            tile_idx = 0x100 + code
            bmp = GLYPHS_8X8[ch]
            tile_bytes = bytearray(64)
            for y in range(8):
                for x in range(8):
                    tile_bytes[y * 8 + x] = 3 if bmp[y][x] == '#' else 1
            blobs[4][tile_idx * 64 : (tile_idx + 1) * 64] = tile_bytes

        # Save zoomed Vietnamese pixel font preview
        cols = 10
        rows = (len(vn_chars) + cols - 1) // cols
        img = Image.new("RGB", (cols * 10 * 4, rows * 10 * 4), (20, 20, 30))
        px = img.load()
        for idx, ch in enumerate(vn_chars):
            gx = (idx % cols) * 10 + 1
            gy = (idx // cols) * 10 + 1
            tbytes = blobs[4][(0x100 + char_to_byte[ch]) * 64 : (0x101 + char_to_byte[ch]) * 64]
            for y in range(8):
                for x in range(8):
                    col = (255, 240, 120) if tbytes[y * 8 + x] == 3 else (30, 50, 80)
                    for dy in range(4):
                        for dx in range(4):
                            px[(gx + x) * 4 + dx, (gy + y) * 4 + dy] = col
        img.save(os.path.join(build_dir, "vn_font_preview.png"))

        for offset, length, text, sp_byte in BLOB2_PATCHES_VI:
            assert len(text) == length, f"Length mismatch at {hex(offset)}: '{text}'"
            b2[offset : offset + length] = bytes(sp_byte if ch == ' ' else char_to_byte[ch] for ch in text)

        # Shift dynamic "NEW " overwrite target 0x40e8 -> 0x40ee ("CŨ ") and write "MỚI"
        assert b2[0x01cc:0x01cf] == b'\x21\xe8\x40'
        b2[0x01cc:0x01cf] = b'\x21\xee\x40'
        assert b2[0x020f:0x0214] == b'\x04\x17\x0e\x20\x25'
        b2[0x020f:0x0214] = bytes([3, char_to_byte['M'], char_to_byte['Ớ'], char_to_byte['I'], 0x25])
        print(f"[VI] Patched {len(BLOB2_PATCHES_VI)} Blob 2 strings + {len(vn_chars)} 8x8 Vietnamese glyphs + dynamic MỚI OK!")
    else:
        for offset, length, text, sp_byte in BLOB2_PATCHES_EN:
            assert len(text) == length, f"Length mismatch at {hex(offset)}: '{text}'"
            b2[offset : offset + length] = bytes(sp_byte if ch == ' ' else char_to_byte[ch] for ch in text)
        print(f"[EN] Preserved all original English ROM strings + patched credit banner OK!")

    # Step 3: Re-compress 6 blobs and verify 100% bit-exact round-trip
    comp_all = bytearray()
    for idx, b in enumerate(blobs):
        raw_f = os.path.join(lang_build_dir, f"blob{idx + 1}.bin")
        cmp_f = os.path.join(lang_build_dir, f"blob{idx + 1}.lzh")
        open(raw_f, "wb").write(b)
        subprocess.run([lzhuf_bin, raw_f, cmp_f], check=True)
        cdata = open(cmp_f, "rb").read()
        comp_all.extend(cdata)

    assert len(comp_all) <= 65536, f"krace.exp overflow: {len(comp_all)} > 65536"
    comp_all.extend(exp_dec[len(comp_all):65536])
    exp_new = bytes(b ^ (i & 0xFF) for i, b in enumerate(comp_all))

    exp_verify_dec = bytes(b ^ (i & 0xFF) for i, b in enumerate(exp_new))
    v_off = 0
    for idx in range(6):
        vb, v_off = lzhuf_decompress(exp_verify_dec, v_off, d_code, d_len)
        assert vb == blobs[idx], f"Round-trip mismatch on Blob {idx + 1}!"
    print(f"[{lang.upper()}] Round-trip verification 6/6 blobs: 100% BIT-EXACT & CHECKSUMS OK!")

    # Step 4: Patch KRACE.EXE
    exe = bytearray(exe_orig)

    # 4a. Bypass filename check at 0x401c4b
    assert exe[0x1c4b:0x1c4f] == b'\x85\xc0\x74\x20'
    exe[0x1c4b:0x1c4f] = b'\x90\x90\xeb\x20'

    # 4b. Keep WS_POPUP (0x80000000) for true borderless fullscreen + unblock WM_SYSCOMMAND
    assert exe[0x63f9:0x63fe] == b'\x68\x00\x00\x00\x80'
    assert exe[0x6421:0x6426] == b'\x68\x00\x00\x00\x80'
    assert exe[0x6090:0x6092] == b'\x74\x4c'
    exe[0x6090:0x6092] = b'\x90\x90'

    # 4c. Prevent Alt+Tab / Win+D from terminating the game + full DirectDraw surface/palette restore
    assert exe[0x6051:0x6056] == b'\xa1\x60\xcc\x48\x00'
    act_cave_va = 0x422b70
    act_cave_raw = 0x22b70
    wm_activateapp_patch = bytearray([
        0x83, 0x7c, 0x24, 0x0c, 0x00,
        0x74, 0x3a,
        0xe9,
    ]) + struct.pack("<i", act_cave_va - 0x40605d) + bytes([0x90] * 22)
    assert len(wm_activateapp_patch) == 34
    exe[0x6051:0x6073] = wm_activateapp_patch

    act_cave = bytearray([
        0xa1, 0xe4, 0xd4, 0x49, 0x00, 0x85, 0xc0, 0x74, 0x06, 0x8b, 0x08, 0x50, 0xff, 0x51, 0x6c,
        0xa1, 0xa0, 0xba, 0x48, 0x00, 0x85, 0xc0, 0x74, 0x06, 0x8b, 0x08, 0x50, 0xff, 0x51, 0x6c,
        0xa1, 0xe4, 0xd4, 0x49, 0x00, 0x85, 0xc0, 0x74, 0x11, 0x8b, 0x15, 0xb0, 0xfb, 0x4b, 0x00,
        0x85, 0xd2, 0x74, 0x07, 0x8b, 0x08, 0x52, 0x50, 0xff, 0x51, 0x7c,
        0xc7, 0x05, 0xd4, 0xd4, 0x49, 0x00, 0xff, 0xff, 0xff, 0xff,
        0xb8, 0x1c, 0x00, 0x00, 0x00,
    ])
    act_cave += b'\xe9' + struct.pack("<i", 0x406092 - (act_cave_va + len(act_cave) + 5))
    assert exe[act_cave_raw : act_cave_raw + len(act_cave)] == b'\x00' * len(act_cave)
    exe[act_cave_raw : act_cave_raw + len(act_cave)] = act_cave

    # 4d. F1 Help works in Mouse & Keyboard modes, triggers immediately, closes on SPACE
    for site in [0x5456, 0x54e0, 0x54eb, 0x5537, 0x5550]:
        old_disp = struct.unpack_from("<i", exe, site)[0]
        struct.pack_into("<i", exe, site, old_disp - 0x1e)
    for site in [0x5570, 0x5574, 0x5579, 0x558d, 0x5594, 0x559b, 0x55a4]:
        new_disp = exe[site] - 0x1e
        assert 0 <= new_disp <= 0x7f
        exe[site] = new_disp
    assert exe[0x55de:0x55e1] == b'\x83\xf8\x04'
    exe[0x55de:0x55e1] = b'\x83\xf8\x01'
    assert exe[0x4996:0x499f] == b'\xf6\x05\x3b\xfd\x4d\x00\x80\x74\x11'
    exe[0x4996:0x499f] = b'\xf6\x05\x39\xfd\x4d\x00\x80\x75\x11'

    # 4e. Inject UTF-8 Manifest
    asm_name = "KRaceVietHoa" if lang == "vi" else "KRaceRemaster"
    new_manifest = (
        '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>\r\n'
        '<assembly xmlns="urn:schemas-microsoft-com:asm.v1" manifestVersion="1.0">\r\n'
        f'  <assemblyIdentity type="win32" name="{asm_name}" version="2.3.0.0" processorArchitecture="*"/>\r\n'
        '  <dependency>\r\n'
        '    <dependentAssembly>\r\n'
        '      <assemblyIdentity type="win32" name="Microsoft.Windows.Common-Controls" version="6.0.0.0" publicKeyToken="6595b64144ccf1df" language="*" processorArchitecture="*"/>\r\n'
        '    </dependentAssembly>\r\n'
        '  </dependency>\r\n'
        '  <application xmlns="urn:schemas-microsoft-com:asm.v3">\r\n'
        '    <windowsSettings>\r\n'
        '      <activeCodePage xmlns="http://schemas.microsoft.com/SMI/2019/WindowsSettings">UTF-8</activeCodePage>\r\n'
        '    </windowsSettings>\r\n'
        '  </application>\r\n'
        '</assembly>\r\n'
    ).encode("utf-8")
    assert 0x3c9a4 + len(new_manifest) < 0x3d000
    exe[0x3c9a4 : 0x3c9a4 + len(new_manifest)] = new_manifest
    struct.pack_into("<I", exe, 0x3b28c, len(new_manifest))

    # 4f. Patch Win32 UI strings in .data (and .rsrc UTF-16LE for vi)
    str_patches = EXE_STR_PATCHES_VI if lang == "vi" else EXE_STR_PATCHES_EN
    for off_s, cap, txt in str_patches:
        b = txt.encode("utf-8")
        assert len(b) <= cap, f"Overflow at {hex(off_s)}: '{txt}' ({len(b)} > {cap})"
        exe[off_s : off_s + cap + 1] = b + b'\x00' * (cap + 1 - len(b))

    if lang == "vi":
        for old_s, new_s in RSRC_UTF16_PATCHES_VI:
            ob = old_s.encode("utf-16le")
            nb = new_s.encode("utf-16le")
            assert len(ob) == len(nb)
            pos = exe.find(ob, 0x3b000, 0x3d000)
            assert pos != -1
            exe[pos : pos + len(nb)] = nb

    # 4g. Generate & inject Retro Arcade Cabinet Bezel + 8-color palette + clean BltFast
    raw_path, lzh_path, _ = generate_bezel(lang, build_dir, lzhuf_bin)
    arcade_lzh = open(lzh_path, "rb").read()
    arcade_raw = open(raw_path, "rb").read()
    assert len(arcade_lzh) <= (0x34c48 - 0x324f4)
    exe[0x324f4 : 0x324f4 + len(arcade_lzh)] = arcade_lzh
    dec_frame, _ = lzhuf_decompress(exe, 0x324f4, d_code, d_len)
    assert bytes(dec_frame) == arcade_raw, "Arcade bezel round-trip mismatch!"

    for i, (r_c, g_c, b_c) in enumerate(ARCADE_PAL):
        exe[0x383bc + i * 4 : 0x383bc + i * 4 + 4] = bytes([r_c, g_c, b_c, 0])

    assert exe[0x22a0:0x22a5] == b'\xa1\xa0\xba\x48\x00'
    clean_blit = bytes([
        0x8b, 0x15, 0xa0, 0xba, 0x48, 0x00,
        0xa1, 0xe4, 0xd4, 0x49, 0x00,
        0x6a, 0x11, 0x6a, 0x00,
        0x8b, 0x08, 0x52, 0x6a, 0x00, 0x6a, 0x00, 0x50,
        0xff, 0x51, 0x1c, 0xc3,
    ])
    exe[0x22a0 : 0x22a0 + len(clean_blit)] = clean_blit

    # Step 5: Package final PC release ZIP
    if lang == "vi":
        folder_name = f"K-Race_2001_VietHoa_{VERSION}"
        zip_name = f"K-Race_2001_VietHoa_{VERSION}_PC.zip"
    else:
        folder_name = f"K-Race_2001_English_{VERSION}"
        zip_name = f"K-Race_2001_English_{VERSION}_PC.zip"

    out_zip = os.path.join(out_dir, zip_name)
    companions = get_companion_files(lang)
    with zipfile.ZipFile(out_zip, "w", zipfile.ZIP_DEFLATED) as zout:
        zout.writestr(f"{folder_name}/KRACE.EXE", exe)
        zout.writestr(f"{folder_name}/krace.exp", exp_new)
        zout.writestr(f"{folder_name}/KRACE.DAT", dat_orig)
        for fname, fdata in companions.items():
            zout.writestr(f"{folder_name}/{fname}", fdata)

    print(f"[{lang.upper()}] SUCCESS! Created {out_zip} ({os.path.getsize(out_zip):,} bytes)")
    return out_zip


def main():
    parser = argparse.ArgumentParser(description="Build K-Race 2001 Remaster (Vietnamese / English).")
    parser.add_argument("--lang", choices=["vi", "en", "all"], default="all", help="Language edition to build.")
    parser.add_argument("--source", required=True, help="Path to original 'K Race.zip' archive.")
    parser.add_argument("--build-dir", default="build", help="Intermediate build directory.")
    parser.add_argument("--out-dir", default="dist", help="Output directory for release ZIPs.")
    args = parser.parse_args()

    src_dir = os.path.dirname(os.path.abspath(__file__))
    langs = ["vi", "en"] if args.lang == "all" else [args.lang]
    for lang in langs:
        build_edition(lang, args.source, src_dir, args.build_dir, args.out_dir)


if __name__ == "__main__":
    main()
