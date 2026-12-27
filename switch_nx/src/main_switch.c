/*
 * K-Race 2001 Remaster — Nintendo Switch Edition (NX)
 * True 3x Z80 + AY-3-8910 (1000Hz Sound IRQ, Native 48kHz) Arcade Emulator
 * Pure libnx (Framebuffer + Audout), Zero External Portlibs
 * Remastered by Bonano
 */

#include <switch.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <malloc.h>
#include <sys/stat.h>

#include "krace_hw.h"

#define WIN_W 1280
#define WIN_H 720
#define GAME_SCALE 3
#define GAME_X 268
#define GAME_Y 88
#define GAME_W (KRACE_SCREEN_W * GAME_SCALE) /* 744 */
#define GAME_H (KRACE_SCREEN_H * GAME_SCALE) /* 624 */

#define SAVE_DIR  "sdmc:/switch/krace2001"
#define SAVE_FILE "sdmc:/switch/krace2001/KRACE.DAT"

/* Switch audout native 48000 Hz stereo = 800 samples per 60Hz frame */
#define AUDOUT_SAMPLES_PER_FRAME KRACE_AUDIO_SAMPLES_PER_FRAME
#define AUDOUT_CHANNELS 2
#define AUDOUT_DATA_SIZE (AUDOUT_SAMPLES_PER_FRAME * AUDOUT_CHANNELS * sizeof(int16_t))
#define AUDOUT_BUF_SIZE  ((AUDOUT_DATA_SIZE + 0xFFF) & ~0xFFF)
#define AUDOUT_NUM_BUFS  4

typedef struct {
    int row;
    int col;
    int x, y, w, h;
    int bet_id;
} BetCell;

static const BetCell kBetCells[BET_COUNT] = {
    /* Row 0 (Horse 1): 5 cells */
    {0, 0,  16,  87, 32, 16, BET_1_6},
    {0, 1,  48,  87, 32, 16, BET_1_5},
    {0, 2,  80,  87, 32, 16, BET_1_4},
    {0, 3, 112,  87, 32, 16, BET_1_3},
    {0, 4, 144,  87, 32, 16, BET_1_2},
    /* Row 1 (Horse 2): 4 cells */
    {1, 0,  16, 103, 32, 16, BET_2_6},
    {1, 1,  48, 103, 32, 16, BET_2_5},
    {1, 2,  80, 103, 32, 16, BET_2_4},
    {1, 3, 112, 103, 32, 16, BET_2_3},
    /* Row 2 (Horse 3): 3 cells */
    {2, 0,  16, 119, 32, 16, BET_3_6},
    {2, 1,  48, 119, 32, 16, BET_3_5},
    {2, 2,  80, 119, 32, 16, BET_3_4},
    /* Row 3 (Horse 4): 2 cells */
    {3, 0,  16, 135, 32, 16, BET_4_6},
    {3, 1,  48, 135, 32, 16, BET_4_5},
    /* Row 4 (Horse 5): 1 cell */
    {4, 0,  16, 151, 32, 16, BET_5_6},
};

static const int kRowCols[5] = { 5, 4, 3, 2, 1 };

static int find_cell_by_rc(int r, int c) {
    if (r < 0) r = 0;
    if (r > 4) r = 4;
    if (c < 0) c = 0;
    if (c >= kRowCols[r]) c = kRowCols[r] - 1;
    for (int i = 0; i < BET_COUNT; i++) {
        if (kBetCells[i].row == r && kBetCells[i].col == c) return i;
    }
    return 0;
}

static void ensure_save_dir(void) {
    mkdir("sdmc:/switch", 0777);
    mkdir(SAVE_DIR, 0777);
}

static uint32_t *load_bezel_rgba_buf(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    size_t sz = (size_t)WIN_W * WIN_H * 4;
    uint32_t *buf = (uint32_t *)malloc(sz);
    if (!buf) {
        fclose(f);
        return NULL;
    }
    size_t rd = fread(buf, 1, sz, f);
    fclose(f);
    if (rd != sz) {
        free(buf);
        return NULL;
    }
    return buf;
}

static bool is_betting_grid_visible(const KRaceHW *hw) {
    uint32_t p1 = hw->fb_rgba[87 * KRACE_SCREEN_W + 16];
    uint32_t p2 = hw->fb_rgba[87 * KRACE_SCREEN_W + 48];
    uint32_t p3 = hw->fb_rgba[103 * KRACE_SCREEN_W + 16];
    bool b1 = ((p1 & 0xFF) < 32) && (((p1 >> 8) & 0xFF) < 32) && (((p1 >> 16) & 0xFF) > 200);
    bool b2 = ((p2 & 0xFF) < 32) && (((p2 >> 8) & 0xFF) < 32) && (((p2 >> 16) & 0xFF) > 200);
    bool b3 = ((p3 & 0xFF) < 32) && (((p3 >> 8) & 0xFF) < 32) && (((p3 >> 16) & 0xFF) > 200);
    return (b1 && b2 && b3);
}

static void fb_blend_rect(uint32_t *fb, u32 stride_px, int x0, int y0, int w, int h,
                          uint8_t r, uint8_t g, uint8_t b, uint8_t alpha) {
    int inv = 255 - alpha;
    for (int y = y0; y < y0 + h; y++) {
        if (y < 0 || y >= WIN_H) continue;
        uint32_t *row = fb + (size_t)y * stride_px;
        for (int x = x0; x < x0 + w; x++) {
            if (x < 0 || x >= WIN_W) continue;
            uint32_t dst = row[x];
            uint32_t dr = dst & 0xFF;
            uint32_t dg = (dst >> 8) & 0xFF;
            uint32_t db = (dst >> 16) & 0xFF;
            uint32_t nr = (r * alpha + dr * inv) >> 8;
            uint32_t ng = (g * alpha + dg * inv) >> 8;
            uint32_t nb = (b * alpha + db * inv) >> 8;
            row[x] = 0xFF000000u | (nb << 16) | (ng << 8) | nr;
        }
    }
}

static void fb_draw_border(uint32_t *fb, u32 stride_px, int x0, int y0, int w, int h,
                           int thickness, uint32_t rgba) {
    for (int t = 0; t < thickness; t++) {
        int lx = x0 + t, rx = x0 + w - 1 - t;
        int ty = y0 + t, by = y0 + h - 1 - t;
        if (lx > rx || ty > by) break;
        uint32_t *top_row = fb + (size_t)ty * stride_px;
        uint32_t *bot_row = fb + (size_t)by * stride_px;
        for (int x = lx; x <= rx; x++) {
            top_row[x] = rgba;
            bot_row[x] = rgba;
        }
        for (int y = ty; y <= by; y++) {
            fb[(size_t)y * stride_px + lx] = rgba;
            fb[(size_t)y * stride_px + rx] = rgba;
        }
    }
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;

    Result rc = romfsInit();
    if (R_FAILED(rc)) {
        return 1;
    }
    ensure_save_dir();

    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);
    hidInitializeTouchScreen();

    NWindow *win = nwindowGetDefault();
    Framebuffer fb;
    if (R_FAILED(framebufferCreate(&fb, win, WIN_W, WIN_H, PIXEL_FORMAT_RGBA_8888, 2))) {
        romfsExit();
        return 1;
    }
    framebufferMakeLinear(&fb);

    /* Initialize native Switch Audio Out (48000 Hz stereo, zero resampling!) */
    bool audio_ok = false;
    AudioOutBuffer aud_bufs[AUDOUT_NUM_BUFS];
    void *aud_mem[AUDOUT_NUM_BUFS] = {0};
    bool aud_queued[AUDOUT_NUM_BUFS] = {false};

    if (R_SUCCEEDED(audoutInitialize()) && R_SUCCEEDED(audoutStartAudioOut())) {
        audio_ok = true;
        for (int i = 0; i < AUDOUT_NUM_BUFS; i++) {
            aud_mem[i] = memalign(0x1000, AUDOUT_BUF_SIZE);
            if (!aud_mem[i]) {
                audio_ok = false;
                break;
            }
            memset(aud_mem[i], 0, AUDOUT_BUF_SIZE);
            aud_bufs[i].next = NULL;
            aud_bufs[i].buffer = aud_mem[i];
            aud_bufs[i].buffer_size = AUDOUT_BUF_SIZE;
            aud_bufs[i].data_size = AUDOUT_DATA_SIZE;
            aud_bufs[i].data_offset = 0;
        }
    }

    uint32_t *bezel = load_bezel_rgba_buf("romfs:/bezel.rgba");

    KRaceHW *hw = (KRaceHW *)calloc(1, sizeof(KRaceHW));
    if (!hw || !krace_load_exp_file(hw, "romfs:/krace.exp")) {
        if (hw) free(hw);
        if (bezel) free(bezel);
        framebufferClose(&fb);
        if (audio_ok) { audoutStopAudioOut(); audoutExit(); }
        romfsExit();
        return 1;
    }
    if (!krace_load_nvram(hw, SAVE_FILE)) {
        krace_load_nvram(hw, "romfs:/KRACE.DAT");
    }
    krace_reset(hw);
    {
        KRaceInput empty_inp;
        int16_t dummy_aud[AUDOUT_SAMPLES_PER_FRAME * AUDOUT_CHANNELS];
        memset(&empty_inp, 0, sizeof(empty_inp));
        for (int w = 0; w < 250; w++) { /* Skip 3.6s arcade power-on empty boot screen */
            krace_run_frame(hw, &empty_inp, dummy_aud);
        }
    }

    int cur_row = 0;
    int cur_col = 0;
    int cur_cell = 0;

    int touch_bet_timer[BET_COUNT] = {0};
    int touch_coin_timer = 0;
    int touch_start_timer = 0;
    int touch_keyout_timer = 0;

    bool prev_touch_active = false;
    uint32_t frame_count = 0;
    uint32_t nvram_crc_prev = 0;
    int16_t audio_48k[AUDOUT_SAMPLES_PER_FRAME * AUDOUT_CHANNELS];
    int dir_hold_frames[4] = {0, 0, 0, 0};

    while (appletMainLoop()) {
        padUpdate(&pad);
        u64 kDown = padGetButtonsDown(&pad);
        u64 kHeld = padGetButtons(&pad);

        if (kDown & HidNpadButton_Minus) {
            break;
        }

        /* D-Pad + Left Stick navigation over the 15-cell triangular grid */
        bool dir_held[4] = {
            (kHeld & (HidNpadButton_Up    | HidNpadButton_StickLUp))    != 0,
            (kHeld & (HidNpadButton_Down  | HidNpadButton_StickLDown))  != 0,
            (kHeld & (HidNpadButton_Left  | HidNpadButton_StickLLeft))  != 0,
            (kHeld & (HidNpadButton_Right | HidNpadButton_StickLRight)) != 0,
        };
        bool dir_trig[4] = {false, false, false, false};
        for (int d = 0; d < 4; d++) {
            if (dir_held[d]) {
                if (dir_hold_frames[d] == 0 ||
                    (dir_hold_frames[d] >= 16 && (dir_hold_frames[d] % 6) == 0)) {
                    dir_trig[d] = true;
                }
                dir_hold_frames[d]++;
            } else {
                dir_hold_frames[d] = 0;
            }
        }

        if (dir_trig[0]) {
            cur_row = (cur_row + 4) % 5;
            if (cur_col >= kRowCols[cur_row]) cur_col = kRowCols[cur_row] - 1;
        }
        if (dir_trig[1]) {
            cur_row = (cur_row + 1) % 5;
            if (cur_col >= kRowCols[cur_row]) cur_col = kRowCols[cur_row] - 1;
        }
        if (dir_trig[2]) {
            cur_col = (cur_col + kRowCols[cur_row] - 1) % kRowCols[cur_row];
        }
        if (dir_trig[3]) {
            cur_col = (cur_col + 1) % kRowCols[cur_row];
        }
        cur_cell = find_cell_by_rc(cur_row, cur_col);

        /* Touchscreen direct tap handling (native 1280x720 Switch coords) */
        HidTouchScreenState touch_state = {0};
        bool touch_now = false;
        if (hidGetTouchScreenStates(&touch_state, 1) && touch_state.count > 0) {
            touch_now = true;
            if (!prev_touch_active) {
                int tx = (int)touch_state.touches[0].x;
                int ty = (int)touch_state.touches[0].y;

                /* 1. 15 betting cells inside center game viewport */
                if (tx >= GAME_X && tx < GAME_X + GAME_W &&
                    ty >= GAME_Y && ty < GAME_Y + GAME_H) {
                    int gx = (tx - GAME_X) / GAME_SCALE;
                    int gy = (ty - GAME_Y) / GAME_SCALE;
                    for (int i = 0; i < BET_COUNT; i++) {
                        const BetCell *c = &kBetCells[i];
                        if (gx >= c->x && gx < c->x + c->w &&
                            gy >= c->y && gy < c->y + c->h) {
                            cur_row = c->row;
                            cur_col = c->col;
                            cur_cell = i;
                            touch_bet_timer[c->bet_id] = 4;
                            break;
                        }
                    }
                }
                /* 2. Bottom-left Coin Slot box */
                else if (tx >= 14 && tx <= 252 && ty >= 552 && ty <= 711) {
                    touch_coin_timer = 4;
                }
                /* 3. Left sidebar Start/Odds button */
                else if (tx >= 28 && tx <= 238 && ty >= 210 && ty <= 258) {
                    touch_start_timer = 4;
                }
                /* 4. Left sidebar Key Out button */
                else if (tx >= 28 && tx <= 238 && ty >= 342 && ty <= 390) {
                    touch_keyout_timer = 4;
                }
                /* 5. Left sidebar Exit button */
                else if (tx >= 28 && tx <= 238 && ty >= 472 && ty <= 520) {
                    break;
                }
            }
        }
        prev_touch_active = touch_now;

        /* Build arcade input state */
        KRaceInput inp;
        memset(&inp, 0, sizeof(inp));

        if (kHeld & HidNpadButton_A) {
            inp.bet[kBetCells[cur_cell].bet_id] = true;
        }
        for (int i = 0; i < BET_COUNT; i++) {
            if (touch_bet_timer[i] > 0) {
                inp.bet[i] = true;
                touch_bet_timer[i]--;
            }
        }

        if ((kHeld & HidNpadButton_X) || touch_start_timer > 0) {
            inp.start = true;
            if (touch_start_timer > 0) touch_start_timer--;
        }
        if ((kHeld & HidNpadButton_Plus) || touch_coin_timer > 0) {
            inp.coin_in = true;
            if (touch_coin_timer > 0) touch_coin_timer--;
        }
        if ((kHeld & HidNpadButton_Y) || touch_keyout_timer > 0) {
            inp.key_out = true;
            if (touch_keyout_timer > 0) touch_keyout_timer--;
        }
        if ((kHeld & HidNpadButton_ZL) && (kHeld & HidNpadButton_ZR)) {
            inp.service = true;
        }

        /* Run 1 arcade frame (3x Z80 + 1000Hz Sound IRQ + Native 48kHz AY-3-8910) */
        krace_run_frame(hw, &inp, audio_48k);

        /* Output native 48kHz stereo audio directly to Switch audout */
        if (audio_ok) {
            AudioOutBuffer *released = NULL;
            u32 released_count = 0;
            if (R_SUCCEEDED(audoutGetReleasedAudioOutBuffer(&released, &released_count)) && released) {
                for (u32 r = 0; r < released_count; r++) {
                    for (int i = 0; i < AUDOUT_NUM_BUFS; i++) {
                        if (aud_bufs[i].buffer == released[r].buffer) {
                            aud_queued[i] = false;
                        }
                    }
                }
            }
            int free_idx = -1;
            for (int i = 0; i < AUDOUT_NUM_BUFS; i++) {
                if (!aud_queued[i]) {
                    free_idx = i;
                    break;
                }
            }
            if (free_idx >= 0) {
                memcpy(aud_bufs[free_idx].buffer, audio_48k, AUDOUT_DATA_SIZE);
                if (R_SUCCEEDED(audoutAppendAudioOutBuffer(&aud_bufs[free_idx]))) {
                    aud_queued[free_idx] = true;
                }
            }
        }

        /* Render directly into 1280x720 linear RGBA8888 Switch framebuffer */
        u32 stride_bytes = 0;
        uint32_t *dst_fb = (uint32_t *)framebufferBegin(&fb, &stride_bytes);
        u32 stride_px = stride_bytes / 4;

        if (bezel) {
            if (stride_px == WIN_W) {
                memcpy(dst_fb, bezel, (size_t)WIN_W * WIN_H * 4);
            } else {
                for (int y = 0; y < WIN_H; y++) {
                    memcpy(dst_fb + (size_t)y * stride_px, bezel + (size_t)y * WIN_W, WIN_W * 4);
                }
            }
        } else {
            memset(dst_fb, 0, (size_t)stride_bytes * WIN_H);
        }

        /* Fast 3x integer blit of 248x208 -> 744x624 at (GAME_X, GAME_Y) */
        for (int sy = 0; sy < KRACE_SCREEN_H; sy++) {
            const uint32_t *src_row = hw->fb_rgba + sy * KRACE_SCREEN_W;
            uint32_t *d0 = dst_fb + (size_t)(GAME_Y + sy * 3) * stride_px + GAME_X;
            uint32_t *d1 = d0 + stride_px;
            uint32_t *d2 = d1 + stride_px;
            for (int sx = 0; sx < KRACE_SCREEN_W; sx++) {
                uint32_t px = src_row[sx];
                int dx = sx * 3;
                d0[dx] = px; d0[dx + 1] = px; d0[dx + 2] = px;
                d1[dx] = px; d1[dx + 1] = px; d1[dx + 2] = px;
                d2[dx] = px; d2[dx + 1] = px; d2[dx + 2] = px;
            }
        }

        /* Pulsing golden selection highlight when betting grid is visible */
        if (is_betting_grid_visible(hw)) {
            const BetCell *c = &kBetCells[cur_cell];
            int rx = GAME_X + c->x * GAME_SCALE;
            int ry = GAME_Y + c->y * GAME_SCALE;
            int rw = c->w * GAME_SCALE;
            int rh = c->h * GAME_SCALE;
            bool bright = ((frame_count / 12) & 1) == 0;
            fb_blend_rect(dst_fb, stride_px, rx, ry, rw, rh, 255, 215, 40, bright ? 48 : 26);
            uint32_t border_col = bright ? 0xFF50EBFFu : 0xFF14B4FFu;
            fb_draw_border(dst_fb, stride_px, rx, ry, rw, rh, 3, border_col);
        }

        framebufferEnd(&fb);

        /* Auto-save NVRAM every 5 seconds if changed */
        frame_count++;
        if ((frame_count % 300) == 0) {
            uint32_t crc = 2166136261u;
            for (int i = 0; i < 0x800; i++) {
                crc ^= hw->mem1[0x4000 + i];
                crc *= 16777619u;
            }
            if (crc != nvram_crc_prev) {
                krace_save_nvram(hw, SAVE_FILE);
                nvram_crc_prev = crc;
            }
        }
    }

    krace_save_nvram(hw, SAVE_FILE);
    free(hw);
    if (bezel) free(bezel);

    if (audio_ok) {
        audoutStopAudioOut();
        audoutExit();
    }
    for (int i = 0; i < AUDOUT_NUM_BUFS; i++) {
        if (aud_mem[i]) free(aud_mem[i]);
    }
    framebufferClose(&fb);
    romfsExit();
    return 0;
}
