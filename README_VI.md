# K-Race 2001 Remaster — Đua Ngựa Xèng (PC & Nintendo Switch)

**Remastered by Bonano** — Bản Việt hóa & Tiếng Anh hoàn chỉnh của tựa game đua ngựa xèng huyền thoại **K-Race 2001**, hỗ trợ đầy đủ cho **Windows PC (64-bit HD)** và **Nintendo Switch (Homebrew Native `.nro`)** trên cùng lõi giả lập phần cứng C11 chuẩn máy thùng gốc.

> English Guide: See [README.md](README.md)

---

## Danh sách bản phát hành (`releases/`)

| Nền tảng | Phiên bản | Tệp tin | Bản cập nhật |
| :--- | :--- | :--- | :--- |
| **Windows PC (64-bit)** | Tiếng Việt | `releases/K-Race_2001_VietHoa_v2.6.2_PC.zip` | v2.6.2 |
| **Windows PC (64-bit)** | Tiếng Anh | `releases/K-Race_2001_English_v2.6.2_PC.zip` | v2.6.2 |
| **Nintendo Switch (NX)** | Tiếng Việt | `releases/K-Race_2001_VietHoa_NX.nro` | v1.1.2 |
| **Nintendo Switch (NX)** | Tiếng Anh | `releases/K-Race_2001_English_NX.nro` | v1.1.2 |

---

## Tính năng nổi bật
- **Lõi phần cứng máy thùng chuẩn gốc**: Trình giả lập viết bằng C11 chạy trực tiếp ROM gốc `krace.exp` (3 CPU Z80, ngắt âm thanh CPU3 1000 Hz chuẩn `KRACE.EXE`, chip nhạc AY-3-8910 32 mức âm lượng logarit ở tần số 48 kHz stereo và bộ dựng hình Tilemap + 18 Sprite sắc nét).
- **Hai phiên bản Tiếng Việt & Tiếng Anh độc lập hoàn toàn**: ROM riêng (font 8×8 tiếng Việt có dấu chuẩn arcade), khung máy thùng HD 1280×720 riêng và icon Switch riêng.
- **Vào game tức thì**: Tự động bỏ qua 3,6 giây màn hình trống tự kiểm tra phần cứng của ROM gốc, mở game lên là thấy thẳng bảng tỷ lệ cược đầy đủ trên cả PC lẫn Switch.
- **Bản Windows PC 64-bit HD (`v2.6.2`)**:
  - Dùng thuần Win32 GDI + `waveOut` toàn màn hình không viền — **loại bỏ hoàn toàn DirectDraw, Alt+Tab mượt mà không bao giờ bị đen màn hình**, tương thích DPI Windows 10/11 (100%–200%).
  - Khung máy thùng HD 1280×720 tích hợp sẵn, màn hình game chuẩn tỷ lệ 3× (`744×624`).
  - Hỗ trợ bấm chuột trực tiếp vào 15 ô cược (sáng viền vàng khi rê chuột) và toàn bộ nút bên trái (**ĐUA / ĐỔI**, **NẠP XU**, **Khe Xu**, **RÚT XU**, **ĐỔI TỶ LỆ**, **THOÁT GAME**), kết hợp đầy đủ phím tắt bàn phím.
  - Tự động lưu xu & lịch sử 5 ván gần nhất vào `KRACE.DAT`.
- **Bản Nintendo Switch (`v1.1.2`)**:
  - Dùng `libnx` thuần (Framebuffer + `audout`), **không cần cài thêm thư viện ngoài**.
  - Hỗ trợ đầy đủ tay cầm Joy-Con / Pro Controller và **cảm ứng trực tiếp** trên màn hình Handheld.
  - Tự động lưu NVRAM tại `sdmc:/switch/krace2001/KRACE.DAT`.

---

## Hướng dẫn cài đặt & Điều khiển

### Trên Windows PC
1. Giải nén `K-Race_2001_VietHoa_v2.6.2_PC.zip` (Tiếng Việt) hoặc `K-Race_2001_English_v2.6.2_PC.zip` (Tiếng Anh).
2. Chạy trực tiếp `KRACE.EXE` để chơi ngay (không cần cài đặt).

| Thao tác | Chức năng |
| :--- | :--- |
| **Click chuột trái 15 ô cược** / `Q–T`, `A–F`, `Z–C`, `V–B`, `N` | Đặt cược |
| **Click nút `NẠP XU` hoặc Khe Xu góc dưới trái** / `5`, `F3`, `Insert` | Nạp xu |
| **Click nút `ĐUA / ĐỔI`** / **Chuột phải** / `Space`, `Enter` | Bắt đầu đua / Đổi tỷ lệ |
| **Click nút `RÚT XU`** / `F4`, `Backspace` | Rút xu |
| **Click nút `THOÁT GAME`** / `ESC`, `Alt+F4` | Lưu xu & thoát game |

### Trên Nintendo Switch (CFW / Homebrew)
1. Chép file `K-Race_2001_VietHoa_NX.nro` hoặc `K-Race_2001_English_NX.nro` vào thư mục `sdmc:/switch/` trên thẻ nhớ.
2. Mở Homebrew Menu (Atmosphère) và chạy trực tiếp.

| Phím / Cảm ứng | Chức năng |
| :--- | :--- |
| **D-Pad / Analog trái** | Di chuyển khung chọn vàng qua 15 ô cược |
| **Phím `A`** | Đặt cược vào ô đang chọn |
| **Phím `X`** | Bắt đầu đua / Đổi tỷ lệ |
| **Phím `+`** | Nạp xu |
| **Phím `Y`** | Rút xu |
| **Phím `-`** | Lưu xu & thoát game |
| **Cảm ứng (Handheld)** | Chạm thẳng vào 15 ô cược, khe Nạp Xu và các nút chức năng |

---

## Ảnh minh họa
| Nintendo Switch (Tiếng Anh) | Nintendo Switch (Tiếng Việt) |
| :---: | :---: |
| ![Switch EN](docs/preview_switch_en.png) | ![Switch VI](docs/preview_switch_vi.png) |

---

## Hướng dẫn biên dịch từ mã nguồn

### Nintendo Switch (`.nro`)
Cần cài **devkitPro** (`devkitA64` + `libnx`, không cần portlibs):
- Windows: nhấp đúp `switch_nx/build_switch.bat`
- Linux / MSYS2: `cd switch_nx && make all_editions`

### Windows PC 64-bit (`KRACE.EXE`)
Cần `x86_64-w64-mingw32-gcc`:
```bash
cd switch_nx
# Bản Tiếng Việt
x86_64-w64-mingw32-gcc -std=c11 -O2 -Wall -Wextra -DKRACE_PC_LANG=0 \
  src/main_win32.c src/krace_hw.c src/z80.c src/ay8910.c src/lzhuf.c \
  -o KRACE_VI.EXE -mwindows -static -lgdi32 -lwinmm -luser32

# Bản Tiếng Anh
x86_64-w64-mingw32-gcc -std=c11 -O2 -Wall -Wextra -DKRACE_PC_LANG=1 \
  src/main_win32.c src/krace_hw.c src/z80.c src/ay8910.c src/lzhuf.c \
  -o KRACE_EN.EXE -mwindows -static -lgdi32 -lwinmm -luser32
```

### Android (`.apk`) & iPhone / iPad (`.ipa`) — Tự động biên dịch qua GitHub Actions
Cả 2 dự án native (`mobile_android/` dùng Android NDK + Java và `mobile_ios/` dùng Objective-C + CoreAudio) đã tích hợp sẵn workflow `.github/workflows/build-mobile.yml`:
1. Đẩy thư mục kho này lên GitHub của bạn.
2. Vào thẻ **Actions** -> chọn **Build Android APK & iPhone IPA** -> bấm **Run workflow**.
3. Đợi ~2 phút rồi tải về 4 file cài đặt hoàn chỉnh:
   - `K-Race_2001_VietHoa_Android.apk` & `K-Race_2001_English_Android.apk` (cài thẳng trên Android 7.0+)
   - `K-Race_2001_VietHoa_iOS.ipa` & `K-Race_2001_English_iOS.ipa` (cài trên iPhone/iPad iOS 14+ qua **TrollStore**, **AltStore**, **SideStore** hoặc **Sideloadly**)

### Công cụ vá ROM gốc (`src/`)
```bash
cd src
pip install -r requirements.txt
python build_all.py
```

## Bản quyền
Xem [LICENSE](LICENSE). Phần cứng và tài nguyên gốc K-Race 2001 thuộc bản quyền của chủ sở hữu tương ứng.
