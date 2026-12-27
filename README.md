# K-Race 2001 Remaster (PC & Nintendo Switch)

**Remastered by Bonano** — Complete Vietnamese & English remaster of the classic arcade horse-racing game **K-Race 2001**, featuring native **Windows PC (64-bit HD)** and **Nintendo Switch (`.nro`)** editions built on the same accurate C11 arcade hardware core.

<img width="1280" height="720" alt="2026122709534200" src="https://github.com/user-attachments/assets/085f344e-016c-41b4-822c-4a56cb975343" />

> Tiếng Việt: Xem hướng dẫn chi tiết bằng tiếng Việt tại [README_VI.md](README_VI.md)

---

## Releases (`releases/`)

| Platform | Edition | File | Version |
| :--- | :--- | :--- | :--- |
| **Windows PC (64-bit)** | Vietnamese | `releases/K-Race_2001_VietHoa_v2.6.2_PC.zip` | v2.6.2 |
| **Windows PC (64-bit)** | English | `releases/K-Race_2001_English_v2.6.2_PC.zip` | v2.6.2 |
| **Nintendo Switch (NX)** | Vietnamese | `releases/K-Race_2001_VietHoa_NX.nro` | v1.1.2 |
| **Nintendo Switch (NX)** | English | `releases/K-Race_2001_English_NX.nro` | v1.1.2 |

---
<img width="1280" height="720" alt="2026122711274300" src="https://github.com/user-attachments/assets/0ddece42-ab30-473a-b522-a5d289eb00f9" />

## Key Features
- **Authentic Arcade Hardware Core**: Custom C11 emulator running the real localized `krace.exp` ROM (3× Z80 CPUs, 1000 Hz CPU3 sound timer IRQ, MAME-accurate 32-level logarithmic AY-3-8910 PSG at native 48 kHz stereo, and pixel-perfect tilemap + 18-sprite renderer).
- **Two Completely Independent Editions (Vietnamese & English)**: Dedicated ROMs (`krace.exp`), localized 1280×720 HD arcade bezels, and custom Switch icons (no runtime language toggle).
- **Instant Boot**: Skips the original 3.6-second arcade power-on self-test screen so the live betting board appears immediately on launch (both PC and Switch).
- **Windows PC 64-bit HD Edition (`v2.6.2`)**:
  - Pure Win32 GDI + `waveOut` borderless HD fullscreen — **zero DirectDraw, zero Alt+Tab black screen**, and full DPI awareness on Windows 10/11 (100%–200% scaling).
  - Embedded 1280×720 HD arcade cabinet bezel with 3× integer (`744×624`) game viewport.
  - Full interactive mouse UI with golden hover highlights on all 15 Quinella cells and sidebar controls (**START / ODDS**, **COIN IN**, **Coin Slot**, **KEY OUT**, **NEW ODDS**, **EXIT GAME**), plus full keyboard support.
  - Auto-saves credits and race history to `KRACE.DAT`.
- **Nintendo Switch Edition (`v1.1.2`)**:
  - Pure `libnx` (Framebuffer + `audout`), **zero external portlibs required**.
  - Full Joy-Con / Pro Controller support + **direct Touchscreen** tapping on all 15 betting cells, Coin Slot, and sidebar buttons.
  - Auto-saves NVRAM to `sdmc:/switch/krace2001/KRACE.DAT`.

---

## Installation & Controls

### Windows PC
1. Extract `K-Race_2001_VietHoa_v2.6.2_PC.zip` (Vietnamese) or `K-Race_2001_English_v2.6.2_PC.zip` (English).
2. Double-click `KRACE.EXE` to play immediately (no installation required).

| Input | Action |
| :--- | :--- |
| **Left-Click 15 Cells** / `Q–T`, `A–F`, `Z–C`, `V–B`, `N` | Place Bet |
| **Click `COIN IN` or Coin Slot** / `5`, `F3`, `Insert` | Insert Coin |
| **Click `START / ODDS`** / **Right-Click** / `Space`, `Enter` | Start Race / Change Odds |
| **Click `KEY OUT`** / `F4`, `Backspace` | Key Out (Payout) |
| **Click `EXIT GAME`** / `ESC`, `Alt+F4` | Save & Exit |

### Nintendo Switch (CFW / Homebrew)
1. Copy `K-Race_2001_VietHoa_NX.nro` or `K-Race_2001_English_NX.nro` into `sdmc:/switch/`.
2. Launch from the Homebrew Menu (Atmosphère).

| Input | Action |
| :--- | :--- |
| **D-Pad / Left Stick** | Move golden selector across the 15 betting cells |
| **`A` Button** | Place Bet on selected cell |
| **`X` Button** | Start Race / Change Odds |
| **`+` Button** | Insert Coin |
| **`Y` Button** | Key Out (Payout) |
| **`-` Button** | Save & Exit |
| **Touchscreen (Handheld)** | Tap directly on any of the 15 cells, Coin Slot, or sidebar buttons |

---

## Preview
| Nintendo Switch (English) | Nintendo Switch (Vietnamese) |
| :---: | :---: |
| ![Switch EN](docs/preview_switch_en.png) | ![Switch VI](docs/preview_switch_vi.png) |

---

## Building from Source

### Nintendo Switch (`.nro`)
Requires **devkitPro** (`devkitA64` + `libnx`, no extra portlibs needed):
- Windows: double-click `switch_nx/build_switch.bat`
- Linux / MSYS2: `cd switch_nx && make all_editions`

### Windows PC 64-bit (`KRACE.EXE`)
Requires `x86_64-w64-mingw32-gcc`:
```bash
cd switch_nx
# Vietnamese Edition
x86_64-w64-mingw32-gcc -std=c11 -O2 -Wall -Wextra -DKRACE_PC_LANG=0 \
  src/main_win32.c src/krace_hw.c src/z80.c src/ay8910.c src/lzhuf.c \
  -o KRACE_VI.EXE -mwindows -static -lgdi32 -lwinmm -luser32

# English Edition
x86_64-w64-mingw32-gcc -std=c11 -O2 -Wall -Wextra -DKRACE_PC_LANG=1 \
  src/main_win32.c src/krace_hw.c src/z80.c src/ay8910.c src/lzhuf.c \
  -o KRACE_EN.EXE -mwindows -static -lgdi32 -lwinmm -luser32
```

### Android (`.apk`) & iPhone / iPad (`.ipa`) — Automatic via GitHub Actions
Both native mobile projects (`mobile_android/` for Android NDK + Java, `mobile_ios/` for iPhone Objective-C + CoreAudio) include an automated workflow at `.github/workflows/build-mobile.yml`:
1. Push this repository to GitHub.
2. Open the **Actions** tab -> select **Build Android APK & iPhone IPA** -> click **Run workflow**.
3. Download the ready-to-install artifacts:
   - `K-Race_2001_VietHoa_Android.apk` & `K-Race_2001_English_Android.apk` (Android 7.0+)
   - `K-Race_2001_VietHoa_iOS.ipa` & `K-Race_2001_English_iOS.ipa` (iOS 14+ via **TrollStore**, **AltStore**, **SideStore**, or **Sideloadly**)

### PC ROM Patcher (`src/`)
```bash
cd src
pip install -r requirements.txt
python build_all.py
```

## License
See [LICENSE](LICENSE). Original K-Race 2001 hardware & assets belong to their respective owners.
