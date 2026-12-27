/*
 * K-Race 2001 Remaster — Native Windows 64-bit Edition (v2.6)
 * True 3x Z80 + AY-3-8910 (1000Hz Sound IRQ, 48kHz waveOut) Arcade Emulator
 * Pure Win32 GDI Borderless Fullscreen with 1280x720 HD Arcade Cabinet Bezel
 * Zero DirectDraw, Zero Alt+Tab Black Screen, Full DPI-Aware Mouse + Keyboard UI!
 * Remastered by Bonano
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#include "krace_hw.h"

#if defined(KRACE_PC_LANG) && (KRACE_PC_LANG == 1)
#include "bezel_pc_en.h"
#define WINDOW_TITLE "K-Race 2001 Remaster (English) - by Bonano"
#else
#include "bezel_pc_vi.h"
#define WINDOW_TITLE "K-Race 2001 Remaster (Viet Hoa) - by Bonano"
#endif

#define BEZEL_W 1280
#define BEZEL_H 720
#define GAME_SCALE 3
#define GAME_X 268
#define GAME_Y 88
#define GAME_W (KRACE_SCREEN_W * GAME_SCALE) /* 744 */
#define GAME_H (KRACE_SCREEN_H * GAME_SCALE) /* 624 */

#define AUDIO_BUFS 4
#define AUDIO_SAMPLES KRACE_AUDIO_SAMPLES_PER_FRAME /* 800 @ 48kHz */
#define AUDIO_BYTES (AUDIO_SAMPLES * 2 * sizeof(int16_t))

typedef struct {
    int x, y, w, h;
    int bet_id;
} BetRect;

/* Exact native 248x208 coordinates for the 15 Quinella cells */
static const BetRect kBetRects[BET_COUNT] = {
    { 16,  87, 32, 16, BET_1_6 },
    { 48,  87, 32, 16, BET_1_5 },
    { 80,  87, 32, 16, BET_1_4 },
    {112,  87, 32, 16, BET_1_3 },
    {144,  87, 32, 16, BET_1_2 },
    { 16, 103, 32, 16, BET_2_6 },
    { 48, 103, 32, 16, BET_2_5 },
    { 80, 103, 32, 16, BET_2_4 },
    {112, 103, 32, 16, BET_2_3 },
    { 16, 119, 32, 16, BET_3_6 },
    { 48, 119, 32, 16, BET_3_5 },
    { 80, 119, 32, 16, BET_3_4 },
    { 16, 135, 32, 16, BET_4_6 },
    { 48, 135, 32, 16, BET_4_5 },
    { 16, 151, 32, 16, BET_5_6 },
};

enum {
    UI_BTN_START = 0,
    UI_BTN_COIN,
    UI_BTN_KEYOUT,
    UI_BTN_ODDS,
    UI_BTN_EXIT,
    UI_BTN_COINSLOT,
    UI_BTN_COUNT
};

typedef struct {
    int x, y, w, h;
} UIRect;

/* Clickable sidebar & coin-slot hitboxes in 1280x720 bezel coordinates */
static const UIRect kUIBtns[UI_BTN_COUNT] = {
    { 32, 219, 202,  32 }, /* START / ODDS */
    { 32, 284, 202,  32 }, /* COIN IN */
    { 32, 349, 202,  32 }, /* KEY OUT */
    { 32, 414, 202,  32 }, /* NEW ODDS */
    { 32, 479, 202,  32 }, /* EXIT GAME */
    { 14, 552, 238, 159 }, /* Bottom-left Coin Slot box */
};

static KRaceHW *g_hw = NULL;
static bool g_running = true;
static bool g_active = true;
static HWND g_hwnd = NULL;
static HCURSOR g_cur_arrow = NULL;
static HCURSOR g_cur_hand = NULL;

/* Aspect-fitted destination rectangle for the 1280x720 bezel canvas */
static RECT g_vp = {0, 0, BEZEL_W, BEZEL_H};

/* 32-bit Windows DIB (0x00RRGGBB, top-down) buffers */
static uint32_t g_bezel[BEZEL_W * BEZEL_H];
static uint32_t g_canvas[BEZEL_W * BEZEL_H];

/* Hover & click feedback state */
static int g_hover_bet = -1;
static int g_hover_ui = -1;
static int g_flash_ui_btn = -1;
static int g_flash_ui_timer = 0;

/* Input state */
static int g_mouse_bet_timer[BET_COUNT] = {0};
static int g_mouse_start_timer = 0;
static int g_mouse_keyout_timer = 0;
static int g_mouse_coin_queue = 0;

static bool g_key_bet[BET_COUNT] = {false};
static bool g_key_start = false;
static bool g_key_coin = false;
static bool g_key_keyout = false;
static bool g_key_service = false;

/* waveOut audio */
static HWAVEOUT g_hwo = NULL;
static WAVEHDR g_whdr[AUDIO_BUFS];
static int16_t g_abuf[AUDIO_BUFS][AUDIO_SAMPLES * 2];
static bool g_audio_ok = false;

static void decode_bezel_rle(void) {
    size_t pos = 0;
    const size_t total = (size_t)BEZEL_W * BEZEL_H;
    for (uint32_t i = 0; i < BEZEL_RLE_COUNT && pos < total; i++) {
        uint32_t count = BEZEL_RLE_DATA[i][0];
        uint32_t color = BEZEL_RLE_DATA[i][1];
        for (uint32_t k = 0; k < count && pos < total; k++) {
            g_bezel[pos++] = color;
        }
    }
    while (pos < total) {
        g_bezel[pos++] = 0x0C0E16u;
    }
}

static void update_viewport(int win_w, int win_h) {
    if (win_w <= 0 || win_h <= 0) return;
    double target_aspect = (double)BEZEL_W / (double)BEZEL_H; /* 16:9 */
    double win_aspect = (double)win_w / (double)win_h;
    int vw, vh;
    if (win_aspect > target_aspect) {
        vh = win_h;
        vw = (int)(vh * target_aspect + 0.5);
    } else {
        vw = win_w;
        vh = (int)(vw / target_aspect + 0.5);
    }
    int vx = (win_w - vw) / 2;
    int vy = (win_h - vh) / 2;
    g_vp.left = vx;
    g_vp.top = vy;
    g_vp.right = vx + vw;
    g_vp.bottom = vy + vh;
}

static bool client_to_bezel(int mx, int my, int *bx, int *by) {
    int vw = g_vp.right - g_vp.left;
    int vh = g_vp.bottom - g_vp.top;
    if (vw <= 0 || vh <= 0) return false;
    if (mx < g_vp.left || mx >= g_vp.right || my < g_vp.top || my >= g_vp.bottom) return false;
    *bx = ((mx - g_vp.left) * BEZEL_W) / vw;
    *by = ((my - g_vp.top) * BEZEL_H) / vh;
    return true;
}

static bool is_betting_grid_visible(const KRaceHW *hw) {
    if (!hw) return false;
    uint32_t p1 = hw->fb_rgba[87 * KRACE_SCREEN_W + 16];
    uint32_t p2 = hw->fb_rgba[87 * KRACE_SCREEN_W + 48];
    uint32_t p3 = hw->fb_rgba[103 * KRACE_SCREEN_W + 16];
    bool b1 = ((p1 & 0xFF) < 32) && (((p1 >> 8) & 0xFF) < 32) && (((p1 >> 16) & 0xFF) > 200);
    bool b2 = ((p2 & 0xFF) < 32) && (((p2 >> 8) & 0xFF) < 32) && (((p2 >> 16) & 0xFF) > 200);
    bool b3 = ((p3 & 0xFF) < 32) && (((p3 >> 8) & 0xFF) < 32) && (((p3 >> 16) & 0xFF) > 200);
    return (b1 && b2 && b3);
}

static void update_hover(int mx, int my) {
    g_hover_bet = -1;
    g_hover_ui = -1;

    int bx, by;
    if (!client_to_bezel(mx, my, &bx, &by)) return;

    /* Check left sidebar buttons + coin slot */
    for (int i = 0; i < UI_BTN_COUNT; i++) {
        const UIRect *r = &kUIBtns[i];
        if (bx >= r->x && bx < r->x + r->w && by >= r->y && by < r->y + r->h) {
            g_hover_ui = i;
            return;
        }
    }

    /* Check 15 betting cells inside the 3x game viewport */
    if (bx >= GAME_X && bx < GAME_X + GAME_W && by >= GAME_Y && by < GAME_Y + GAME_H) {
        int gx = (bx - GAME_X) / GAME_SCALE;
        int gy = (by - GAME_Y) / GAME_SCALE;
        for (int i = 0; i < BET_COUNT; i++) {
            const BetRect *r = &kBetRects[i];
            if (gx >= r->x && gx < r->x + r->w && gy >= r->y && gy < r->y + r->h) {
                g_hover_bet = i;
                return;
            }
        }
    }
}

static void handle_mouse_click(int mx, int my) {
    update_hover(mx, my);

    if (g_hover_ui >= 0) {
        g_flash_ui_btn = g_hover_ui;
        g_flash_ui_timer = 8;
        switch (g_hover_ui) {
            case UI_BTN_START:
            case UI_BTN_ODDS:
                g_mouse_start_timer = 5;
                break;
            case UI_BTN_COIN:
            case UI_BTN_COINSLOT:
                if (g_mouse_coin_queue < 20) g_mouse_coin_queue++;
                break;
            case UI_BTN_KEYOUT:
                g_mouse_keyout_timer = 6;
                break;
            case UI_BTN_EXIT:
                g_running = false;
                break;
            default:
                break;
        }
        return;
    }

    if (g_hover_bet >= 0) {
        g_mouse_bet_timer[kBetRects[g_hover_bet].bet_id] = 5;
        return;
    }
}

static void set_key_state(WPARAM vk, bool down) {
    switch (vk) {
        case VK_ESCAPE: if (down) g_running = false; break;
        case VK_SPACE:
        case VK_RETURN: g_key_start = down; break;
        case '5':
        case VK_F3:
        case VK_INSERT: g_key_coin = down; break;
        case VK_F4:
        case VK_BACK:   g_key_keyout = down; break;
        case VK_F9:     g_key_service = down; break;

        /* Keyboard shortcuts for all 15 bet cells */
        case 'Q': g_key_bet[BET_1_6] = down; break;
        case 'W': g_key_bet[BET_1_5] = down; break;
        case 'E': g_key_bet[BET_1_4] = down; break;
        case 'R': g_key_bet[BET_1_3] = down; break;
        case 'T': g_key_bet[BET_1_2] = down; break;

        case 'A': g_key_bet[BET_2_6] = down; break;
        case 'S': g_key_bet[BET_2_5] = down; break;
        case 'D': g_key_bet[BET_2_4] = down; break;
        case 'F': g_key_bet[BET_2_3] = down; break;

        case 'Z': g_key_bet[BET_3_6] = down; break;
        case 'X': g_key_bet[BET_3_5] = down; break;
        case 'C': g_key_bet[BET_3_4] = down; break;

        case 'V': g_key_bet[BET_4_6] = down; break;
        case 'B': g_key_bet[BET_4_5] = down; break;
        case 'N': g_key_bet[BET_5_6] = down; break;
        default: break;
    }
}

static void canvas_blend_rect(int x0, int y0, int w, int h,
                              uint8_t r, uint8_t g, uint8_t b, uint8_t alpha) {
    int inv = 255 - alpha;
    for (int y = y0; y < y0 + h; y++) {
        if (y < 0 || y >= BEZEL_H) continue;
        uint32_t *row = g_canvas + (size_t)y * BEZEL_W;
        for (int x = x0; x < x0 + w; x++) {
            if (x < 0 || x >= BEZEL_W) continue;
            uint32_t dst = row[x];
            uint32_t dr = (dst >> 16) & 0xFF;
            uint32_t dg = (dst >> 8) & 0xFF;
            uint32_t db = dst & 0xFF;
            uint32_t nr = (r * alpha + dr * inv) >> 8;
            uint32_t ng = (g * alpha + dg * inv) >> 8;
            uint32_t nb = (b * alpha + db * inv) >> 8;
            row[x] = (nr << 16) | (ng << 8) | nb;
        }
    }
}

static void canvas_draw_border(int x0, int y0, int w, int h, int thickness, uint32_t xrgb) {
    for (int t = 0; t < thickness; t++) {
        int lx = x0 + t, rx = x0 + w - 1 - t;
        int ty = y0 + t, by = y0 + h - 1 - t;
        if (lx > rx || ty > by) break;
        for (int x = lx; x <= rx; x++) {
            if (ty >= 0 && ty < BEZEL_H && x >= 0 && x < BEZEL_W)
                g_canvas[(size_t)ty * BEZEL_W + x] = xrgb;
            if (by >= 0 && by < BEZEL_H && x >= 0 && x < BEZEL_W)
                g_canvas[(size_t)by * BEZEL_W + x] = xrgb;
        }
        for (int y = ty; y <= by; y++) {
            if (y >= 0 && y < BEZEL_H) {
                if (lx >= 0 && lx < BEZEL_W) g_canvas[(size_t)y * BEZEL_W + lx] = xrgb;
                if (rx >= 0 && rx < BEZEL_W) g_canvas[(size_t)y * BEZEL_W + rx] = xrgb;
            }
        }
    }
}

static void present_frame(HDC hdc) {
    if (!g_hw) return;
    RECT rc;
    GetClientRect(g_hwnd, &rc);
    int cw = rc.right - rc.left;
    int ch = rc.bottom - rc.top;
    update_viewport(cw, ch);

    /* 1. Copy 1280x720 HD arcade bezel background */
    memcpy(g_canvas, g_bezel, sizeof(g_canvas));

    /* 2. Blit 248x208 game screen at 3x integer scale into (GAME_X, GAME_Y) */
    for (int gy = 0; gy < KRACE_SCREEN_H; gy++) {
        const uint32_t *src = g_hw->fb_rgba + gy * KRACE_SCREEN_W;
        int dy = GAME_Y + gy * GAME_SCALE;
        uint32_t *dst0 = g_canvas + (size_t)(dy + 0) * BEZEL_W + GAME_X;
        uint32_t *dst1 = g_canvas + (size_t)(dy + 1) * BEZEL_W + GAME_X;
        uint32_t *dst2 = g_canvas + (size_t)(dy + 2) * BEZEL_W + GAME_X;
        for (int gx = 0; gx < KRACE_SCREEN_W; gx++) {
            uint32_t c = src[gx];
            uint32_t r = c & 0xFF;
            uint32_t g = (c >> 8) & 0xFF;
            uint32_t b = (c >> 16) & 0xFF;
            uint32_t xrgb = (r << 16) | (g << 8) | b;
            int dx = gx * GAME_SCALE;
            dst0[dx] = dst0[dx + 1] = dst0[dx + 2] = xrgb;
            dst1[dx] = dst1[dx + 1] = dst1[dx + 2] = xrgb;
            dst2[dx] = dst2[dx + 1] = dst2[dx + 2] = xrgb;
        }
    }

    /* 3. Hover / click highlight on betting cell when grid is visible */
    if (g_hover_bet >= 0 && is_betting_grid_visible(g_hw)) {
        const BetRect *br = &kBetRects[g_hover_bet];
        int rx = GAME_X + br->x * GAME_SCALE;
        int ry = GAME_Y + br->y * GAME_SCALE;
        int rw = br->w * GAME_SCALE;
        int rh = br->h * GAME_SCALE;
        bool clicked = (g_mouse_bet_timer[br->bet_id] > 0);
        if (clicked) {
            canvas_blend_rect(rx, ry, rw, rh, 255, 250, 180, 110);
            canvas_draw_border(rx, ry, rw, rh, 3, 0xFFFFFFu);
        } else {
            canvas_blend_rect(rx, ry, rw, rh, 255, 215, 0, 70);
            canvas_draw_border(rx, ry, rw, rh, 3, 0xFFD700u);
        }
    }

    /* 4. Hover / click highlight on clickable sidebar buttons */
    if (g_hover_ui >= 0) {
        const UIRect *ur = &kUIBtns[g_hover_ui];
        canvas_blend_rect(ur->x, ur->y, ur->w, ur->h, 255, 215, 0, 55);
        canvas_draw_border(ur->x, ur->y, ur->w, ur->h, 2, 0xFFD700u);
    }
    if (g_flash_ui_timer > 0 && g_flash_ui_btn >= 0) {
        const UIRect *ur = &kUIBtns[g_flash_ui_btn];
        canvas_blend_rect(ur->x, ur->y, ur->w, ur->h, 255, 255, 200, 100);
        canvas_draw_border(ur->x, ur->y, ur->w, ur->h, 3, 0xFFFFFFu);
        g_flash_ui_timer--;
    }

    /* 5. Fill letterbox bars black if monitor is not 16:9 */
    HBRUSH black = (HBRUSH)GetStockObject(BLACK_BRUSH);
    if (g_vp.left > 0) {
        RECT lbar = {0, 0, g_vp.left, ch};
        RECT rbar = {g_vp.right, 0, cw, ch};
        FillRect(hdc, &lbar, black);
        FillRect(hdc, &rbar, black);
    }
    if (g_vp.top > 0) {
        RECT tbar = {0, 0, cw, g_vp.top};
        RECT bbar = {0, g_vp.bottom, cw, ch};
        FillRect(hdc, &tbar, black);
        FillRect(hdc, &bbar, black);
    }

    BITMAPINFO bmi;
    memset(&bmi, 0, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = BEZEL_W;
    bmi.bmiHeader.biHeight = -BEZEL_H; /* Top-down */
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    SetStretchBltMode(hdc, HALFTONE);
    SetBrushOrgEx(hdc, 0, 0, NULL);
    StretchDIBits(
        hdc,
        g_vp.left, g_vp.top, g_vp.right - g_vp.left, g_vp.bottom - g_vp.top,
        0, 0, BEZEL_W, BEZEL_H,
        g_canvas, &bmi, DIB_RGB_COLORS, SRCCOPY
    );
}

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CLOSE:
        case WM_DESTROY:
            g_running = false;
            PostQuitMessage(0);
            return 0;
        case WM_ACTIVATEAPP:
            g_active = (wp != 0);
            if (g_active) {
                InvalidateRect(hwnd, NULL, FALSE);
            }
            return 0;
        case WM_SIZE:
            update_viewport(LOWORD(lp), HIWORD(lp));
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            present_frame(hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_MOUSEMOVE:
            update_hover((int)(short)LOWORD(lp), (int)(short)HIWORD(lp));
            return 0;
        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT) {
                bool interactive = (g_hover_ui >= 0) ||
                                   (g_hover_bet >= 0 && is_betting_grid_visible(g_hw));
                SetCursor(interactive ? g_cur_hand : g_cur_arrow);
                return TRUE;
            }
            return DefWindowProcA(hwnd, msg, wp, lp);
        case WM_SETFOCUS:
            g_active = true;
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        case WM_LBUTTONDOWN:
            g_active = true;
            SetFocus(hwnd);
            handle_mouse_click((int)(short)LOWORD(lp), (int)(short)HIWORD(lp));
            return 0;
        case WM_RBUTTONDOWN:
            g_active = true;
            SetFocus(hwnd);
            g_mouse_start_timer = 5;
            return 0;
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
            set_key_state(wp, true);
            if (wp == VK_F4 && (lp & (1 << 29))) {
                g_running = false;
            }
            return 0;
        case WM_KEYUP:
        case WM_SYSKEYUP:
            set_key_state(wp, false);
            return 0;
        default:
            return DefWindowProcA(hwnd, msg, wp, lp);
    }
}

static void init_audio(void) {
    WAVEFORMATEX wfx;
    memset(&wfx, 0, sizeof(wfx));
    wfx.wFormatTag = WAVE_FORMAT_PCM;
    wfx.nChannels = 2;
    wfx.nSamplesPerSec = KRACE_AUDIO_RATE;
    wfx.wBitsPerSample = 16;
    wfx.nBlockAlign = wfx.nChannels * (wfx.wBitsPerSample / 8);
    wfx.nAvgBytesPerSec = wfx.nSamplesPerSec * wfx.nBlockAlign;

    if (waveOutOpen(&g_hwo, WAVE_MAPPER, &wfx, 0, 0, CALLBACK_NULL) == MMSYSERR_NOERROR) {
        g_audio_ok = true;
        for (int i = 0; i < AUDIO_BUFS; i++) {
            memset(&g_whdr[i], 0, sizeof(WAVEHDR));
            g_whdr[i].lpData = (LPSTR)g_abuf[i];
            g_whdr[i].dwBufferLength = AUDIO_BYTES;
            waveOutPrepareHeader(g_hwo, &g_whdr[i], sizeof(WAVEHDR));
            g_whdr[i].dwFlags |= WHDR_DONE;
        }
    }
}

static void shutdown_audio(void) {
    if (!g_audio_ok || !g_hwo) return;
    waveOutReset(g_hwo);
    for (int i = 0; i < AUDIO_BUFS; i++) {
        waveOutUnprepareHeader(g_hwo, &g_whdr[i], sizeof(WAVEHDR));
    }
    waveOutClose(g_hwo);
    g_hwo = NULL;
    g_audio_ok = false;
}

static void push_audio(const int16_t *pcm) {
    if (!g_audio_ok || !g_hwo) return;
    for (int i = 0; i < AUDIO_BUFS; i++) {
        if (g_whdr[i].dwFlags & WHDR_DONE) {
            memcpy(g_abuf[i], pcm, AUDIO_BYTES);
            g_whdr[i].dwFlags &= ~WHDR_DONE;
            waveOutWrite(g_hwo, &g_whdr[i], sizeof(WAVEHDR));
            return;
        }
    }
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmd, int nShow) {
    (void)hPrev; (void)lpCmd; (void)nShow;

    /* Prevent Windows 10/11 DPI scaling from offsetting mouse clicks or blurring */
    SetProcessDPIAware();

    /* Set working directory to EXE folder so krace.exp / KRACE.DAT always load */
    char exe_dir[MAX_PATH];
    if (GetModuleFileNameA(NULL, exe_dir, MAX_PATH) > 0) {
        char *slash = strrchr(exe_dir, '\\');
        if (slash) {
            *slash = '\0';
            SetCurrentDirectoryA(exe_dir);
        }
    }

    decode_bezel_rle();

    g_hw = (KRaceHW *)calloc(1, sizeof(KRaceHW));
    if (!g_hw || !krace_load_exp_file(g_hw, "krace.exp")) {
        MessageBoxA(NULL, "Khong tim thay file krace.exp!\nCould not load krace.exp!",
                    WINDOW_TITLE, MB_ICONERROR);
        if (g_hw) free(g_hw);
        return 1;
    }
    krace_load_nvram(g_hw, "KRACE.DAT");
    krace_reset(g_hw);
    {
        KRaceInput empty_inp;
        int16_t dummy_aud[AUDIO_SAMPLES * 2];
        memset(&empty_inp, 0, sizeof(empty_inp));
        for (int w = 0; w < 250; w++) { /* Skip 3.6s arcade power-on empty boot screen */
            krace_run_frame(g_hw, &empty_inp, dummy_aud);
        }
    }

    g_cur_arrow = LoadCursorA(NULL, IDC_ARROW);
    g_cur_hand  = LoadCursorA(NULL, IDC_HAND);

    WNDCLASSA wc;
    memset(&wc, 0, sizeof(wc));
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_OWNDC;
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = hInst;
    wc.hCursor = g_cur_arrow;
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = "KRace2001RemasterWnd";
    RegisterClassA(&wc);

    int sw = GetSystemMetrics(SM_CXSCREEN);
    int sh = GetSystemMetrics(SM_CYSCREEN);
    g_hwnd = CreateWindowExA(
        0, wc.lpszClassName, WINDOW_TITLE,
        WS_POPUP | WS_VISIBLE,
        0, 0, sw, sh,
        NULL, NULL, hInst, NULL
    );
    if (!g_hwnd) {
        free(g_hw);
        return 1;
    }
    update_viewport(sw, sh);
    ShowWindow(g_hwnd, SW_SHOW);
    SetForegroundWindow(g_hwnd);
    SetFocus(g_hwnd);
    UpdateWindow(g_hwnd);

    timeBeginPeriod(1);
    init_audio();

    LARGE_INTEGER freq, t_prev, t_now;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&t_prev);
    const double frame_ticks = (double)freq.QuadPart / 60.0;
    double accum = 0.0;

    int16_t audio_48k[AUDIO_SAMPLES * 2];
    uint32_t frame_count = 0;
    uint32_t nvram_crc_prev = 0;
    HDC hdc = GetDC(g_hwnd);

    MSG msg;
    while (g_running) {
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                g_running = false;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        if (!g_running) break;

        QueryPerformanceCounter(&t_now);
        accum += (double)(t_now.QuadPart - t_prev.QuadPart);
        t_prev = t_now;
        if (accum > frame_ticks * 4.0) accum = frame_ticks;

        if (accum >= frame_ticks) {
            accum -= frame_ticks;

            if (!IsIconic(g_hwnd)) {
                KRaceInput inp;
                memset(&inp, 0, sizeof(inp));
                for (int i = 0; i < BET_COUNT; i++) {
                    if (g_key_bet[i] || g_mouse_bet_timer[i] > 0) {
                        inp.bet[i] = true;
                        if (g_mouse_bet_timer[i] > 0) g_mouse_bet_timer[i]--;
                    }
                }
                if (g_key_start || g_mouse_start_timer > 0) {
                    inp.start = true;
                    if (g_mouse_start_timer > 0) g_mouse_start_timer--;
                }
                if (g_key_coin) {
                    inp.coin_in = true;
                } else if (g_mouse_coin_queue > 0 && g_hw->coin_pulse_frames == 0 && !g_hw->prev_coin_in) {
                    inp.coin_in = true;
                    g_mouse_coin_queue--;
                }
                if (g_key_keyout || g_mouse_keyout_timer > 0) {
                    inp.key_out = true;
                    if (g_mouse_keyout_timer > 0) g_mouse_keyout_timer--;
                }
                inp.service = g_key_service;

                krace_run_frame(g_hw, &inp, audio_48k);
                if (g_active) {
                    push_audio(audio_48k);
                }
                present_frame(hdc);

                frame_count++;
                if ((frame_count % 300) == 0) {
                    uint32_t crc = 2166136261u;
                    for (int i = 0; i < 0x800; i++) {
                        crc ^= g_hw->mem1[0x4000 + i];
                        crc *= 16777619u;
                    }
                    if (crc != nvram_crc_prev) {
                        krace_save_nvram(g_hw, "KRACE.DAT");
                        nvram_crc_prev = crc;
                    }
                }
            } else {
                Sleep(15);
            }
        } else {
            Sleep(1);
        }
    }

    krace_save_nvram(g_hw, "KRACE.DAT");
    ReleaseDC(g_hwnd, hdc);
    shutdown_audio();
    timeEndPeriod(1);
    free(g_hw);
    return 0;
}
