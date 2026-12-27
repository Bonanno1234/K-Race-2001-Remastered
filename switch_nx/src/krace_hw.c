#include "krace_hw.h"
#include "krace_tables.h"
#include "lzhuf.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t ay_port_a_read(void *ctx) {
    KRaceHW *hw = (KRaceHW *)ctx;
    return hw->ppi_port[0];
}

// ==================== CPU 1 (MAIN GAME Z80) ====================
static uint8_t cpu1_rd(void *ctx, uint16_t addr) {
    KRaceHW *hw = (KRaceHW *)ctx;
    if (addr < 0x4000) return hw->mem1[addr];
    if (addr < 0x4800) return hw->mem1[addr & 0xF7FF];
    if (addr <= 0x5FFF) {
        switch (addr & 3) {
            case 0: return hw->ppi_port[0];
            case 1: return hw->ppi_port[1];
            case 2: {
                uint8_t a = (~hw->ppi_port[1]) & 1;
                uint8_t c = hw->ppi_port[2] & 0xFC;
                uint8_t d = (uint8_t)(hw->cpu2_shared_flag & 2);
                return (uint8_t)(a | c | d);
            }
            default: return hw->ppi_port[3];
        }
    }
    if (addr >= 0x7000 && addr < 0x7200) {
        return hw->mem2[0x3000 + (addr & 0x1FF)];
    }
    uint16_t hi = addr & 0xFE00;
    if (hi == 0x7400) return hw->mem1[addr & 0xFE7F];
    if (hi == 0x7600) {
        if (addr & 1) {
            return (hw->rtc_idx < 18) ? hw->rtc_regs[hw->rtc_idx] : 0xFF;
        }
        return hw->rtc_idx;
    }
    if (hi == 0x7800) return hw->in_port[addr & 3];
    if (hi == 0x7A00) {
        uint8_t al = hw->sensor_reg;
        hw->lamp_reg &= 0xFC;
        if (!(al & 1)) hw->lamp_reg |= 1;
        // Hopper payout sensor pulse
        uint8_t hop = (hw->hopper_motor && hw->hopper_timer >= 5 && hw->hopper_timer < 10) ? 0xFB : 0xFF;
        if (!(hop & 4)) {
            al &= 0x7F;
            hw->lamp_reg |= 2;
        } else {
            al |= 0x80;
        }
        hw->sensor_reg = al;
        return al;
    }
    if (hi == 0x7C00) return (uint8_t)((hw->dipsw & 0xFD) | 0x01);
    return 0xFF;
}

static void cpu1_wr(void *ctx, uint16_t addr, uint8_t val) {
    KRaceHW *hw = (KRaceHW *)ctx;
    if (addr >= 0x4000 && addr < 0x4800) {
        hw->mem1[addr & 0xF7FF] = val;
        return;
    }
    if (addr <= 0x5FFF) {
        switch (addr & 3) {
            case 0:
                if (!(hw->ppi_port[0] & 0x80) && (val & 0x80)) {
                    z80_nmi(&hw->cpu3);
                }
                hw->ppi_port[0] = val;
                return;
            case 1:
                hw->ppi_port[1] = val;
                hw->lamp_reg &= 0xF3;
                if (val & 0x08) hw->lamp_reg |= 0x08;
                if (val & 0x04) hw->lamp_reg |= 0x04;
                hw->hopper_motor = (val & 0x40) != 0;
                return;
            case 2: hw->ppi_port[2] = val; return;
            case 3: hw->ppi_port[3] = val; return;
        }
    }
    if (addr >= 0x7000 && addr < 0x7200) {
        hw->mem2[0x3000 + (addr & 0x1FF)] = val;
        return;
    }
    uint16_t hi = addr & 0xFE00;
    if (hi == 0x7400) { hw->mem1[addr & 0xFE7F] = val; return; }
    if (hi == 0x7600) {
        if (addr & 1) {
            if (hw->rtc_idx < 18) hw->rtc_regs[hw->rtc_idx] = val;
        } else {
            hw->rtc_idx = val;
        }
        return;
    }
    if (hi == 0x7A00) {
        // Watchdog / IRQ trigger ack
        return;
    }
}

static uint8_t cpu1_in(void *ctx, uint16_t port) { (void)ctx; (void)port; return 0xFF; }
static void    cpu1_out(void *ctx, uint16_t port, uint8_t val) { (void)ctx; (void)port; (void)val; }

// ==================== CPU 2 (VIDEO / UI Z80) ====================
static uint8_t cpu2_rd(void *ctx, uint16_t addr) {
    KRaceHW *hw = (KRaceHW *)ctx;
    if (addr < 0x3000) return hw->mem2[addr];
    if ((addr & 0xF000) == 0x3000) return hw->mem2[addr & 0xF3FF];
    if ((addr & 0xE000) == 0x4000) return hw->mem2[addr & 0xF3FF];
    return 0xFF;
}

static void cpu2_wr(void *ctx, uint16_t addr, uint8_t val) {
    KRaceHW *hw = (KRaceHW *)ctx;
    if ((addr & 0xF000) == 0x3000) {
        hw->mem2[addr & 0xF3FF] = val;
        hw->cpu2_shared_flag = ((addr & 0x3FF) < 0x200) ? 0xFF : 0x00;
        return;
    }
    if ((addr & 0xE000) == 0x4000) {
        hw->mem2[addr & 0xF3FF] = val;
        hw->cpu2_shared_flag = 0x00;
        return;
    }
}

static uint8_t cpu2_in(void *ctx, uint16_t port) { (void)ctx; (void)port; return 0xFF; }
static void    cpu2_out(void *ctx, uint16_t port, uint8_t val) { (void)ctx; (void)port; (void)val; }

// ==================== CPU 3 (SOUND Z80) ====================
static uint8_t cpu3_rd(void *ctx, uint16_t addr) {
    KRaceHW *hw = (KRaceHW *)ctx;
    if (addr < 0x1000) return hw->mem3[addr];
    if ((addr & 0x3000) == 0x2000) return hw->mem3[addr & 0x31FF];
    return 0xFF;
}

static void cpu3_wr(void *ctx, uint16_t addr, uint8_t val) {
    KRaceHW *hw = (KRaceHW *)ctx;
    if ((addr & 0x3000) == 0x2000) {
        hw->mem3[addr & 0x31FF] = val;
    }
}

static uint8_t cpu3_in(void *ctx, uint16_t port) {
    KRaceHW *hw = (KRaceHW *)ctx;
    if ((port & 0xC1) == 0x40) return ay8910_read_data(&hw->ay);
    return 0xFF;
}

static void cpu3_out(void *ctx, uint16_t port, uint8_t val) {
    KRaceHW *hw = (KRaceHW *)ctx;
    if ((port & 0xC1) == 0x40) ay8910_write_data(&hw->ay, val);
    else if ((port & 0xC1) == 0x41) ay8910_write_addr(&hw->ay, val);
}

// ==================== PALETTE BUILDER (EXACT MATCH TO 0x40323d..0x403475) ====================
static void build_palette(KRaceHW *hw) {
    uint8_t reordered[2048];
    for (int i = 0; i < 512; i++) {
        int src = i & 0x7F;
        if (i & 0x80) src |= 0x100;
        if (i & 0x100) src |= 0x80;
        memcpy(&reordered[i * 4], &hw->raw_prom[src * 4], 4);
    }

    uint8_t pal_rgb[256][4];
    memset(pal_rgb, 0, sizeof(pal_rgb));
    // Group 0 reserved (bezel/black)
    int num_groups = 1;

    // Pass 1: groups 0..31 (0x000..0x1FF) and 64..127 (0x400..0x7FF) -> bg tiles + sprites
    for (int g = 0; g < 128; g++) {
        if (g >= 32 && g < 64) continue;
        const uint8_t *cand = &reordered[g * 16];
        int found = -1;
        for (int e = 0; e < num_groups; e++) {
            bool match = true;
            for (int c = 0; c < 4; c++) {
                if (pal_rgb[e * 4 + c][0] != cand[c * 4 + 0] ||
                    pal_rgb[e * 4 + c][1] != cand[c * 4 + 1] ||
                    pal_rgb[e * 4 + c][2] != cand[c * 4 + 2]) {
                    match = false;
                    break;
                }
            }
            if (match) { found = e; break; }
        }
        if (found < 0 && num_groups < 64) {
            found = num_groups++;
            for (int c = 0; c < 4; c++) {
                pal_rgb[found * 4 + c][0] = cand[c * 4 + 0];
                pal_rgb[found * 4 + c][1] = cand[c * 4 + 1];
                pal_rgb[found * 4 + c][2] = cand[c * 4 + 2];
            }
        }
        if (found < 0) found = 0;
        hw->bg_pal_base[g] = (uint8_t)((found & 0x3F) << 2);
    }

    int fg_start = num_groups;
    hw->fg_threshold = (uint8_t)(fg_start << 2);
    int fg_count = 0;

    // Pass 2: groups 32..63 (0x200..0x3FF) -> foreground tiles (above fg_threshold)
    for (int g = 32; g < 64; g++) {
        const uint8_t *cand = &reordered[g * 16];
        int found = -1;
        for (int e = 0; e < fg_count; e++) {
            int idx = fg_start + e;
            bool match = true;
            for (int c = 0; c < 4; c++) {
                if (pal_rgb[idx * 4 + c][0] != cand[c * 4 + 0] ||
                    pal_rgb[idx * 4 + c][1] != cand[c * 4 + 1] ||
                    pal_rgb[idx * 4 + c][2] != cand[c * 4 + 2]) {
                    match = false;
                    break;
                }
            }
            if (match) { found = e; break; }
        }
        if (found < 0 && (fg_start + fg_count) < 64) {
            found = fg_count++;
            int idx = fg_start + found;
            for (int c = 0; c < 4; c++) {
                pal_rgb[idx * 4 + c][0] = cand[c * 4 + 0];
                pal_rgb[idx * 4 + c][1] = cand[c * 4 + 1];
                pal_rgb[idx * 4 + c][2] = cand[c * 4 + 2];
            }
        }
        if (found < 0) found = 0;
        hw->bg_pal_base[g] = (uint8_t)(((fg_start + found) & 0x3F) << 2);
    }

    for (int i = 0; i < 256; i++) {
        uint32_t r = pal_rgb[i][0];
        uint32_t g = pal_rgb[i][1];
        uint32_t b = pal_rgb[i][2];
        hw->pal_rgba[i] = 0xFF000000u | (b << 16) | (g << 8) | r;
    }
}

// ==================== VIDEO RENDERER (EXACT MATCH TO 0x404b1e..0x40508d) ====================
static void render_video(KRaceHW *hw) {
    uint32_t scroll_x = (uint32_t)hw->mem2[0x4342] + 8;
    uint32_t scroll_y = (uint32_t)hw->mem2[0x4341];
    int fine_x = (int)(scroll_x & 7);
    int fine_y = (int)(scroll_y & 7);
    int tile_x0 = (int)(scroll_x >> 3);
    int row_off = (int)((scroll_y >> 3) << 5);

    // 1. Render 32x25 scrolling tilemap into 256x200 (0x48d220..0x499a20)
    for (int ty = 0; ty < 25; ty++) {
        int cur_row = row_off;
        row_off += 0x20;
        if (row_off >= 0x320) row_off = 0;

        for (int tx = 0; tx < 32; tx++) {
            int col = (tile_x0 + tx) & 0x1F;
            uint8_t lo = hw->mem2[0x4000 + cur_row + col];
            uint8_t hi = hw->mem2[0x5000 + cur_row + col];
            uint16_t word = (uint16_t)lo | ((uint16_t)hi << 8);
            int tile_num = word & 0x1FF;
            int pal_grp = (word >> 6) & 0x3F;
            uint8_t pal_base = hw->bg_pal_base[pal_grp];
            const uint8_t *tptr = &hw->gfx_tiles[tile_num * 64];
            uint8_t *dst = &hw->fb_idx[(ty * 8) * 256 + (tx * 8)];
            for (int py = 0; py < 8; py++) {
                uint8_t *drow = dst + py * 256;
                const uint8_t *srow = tptr + py * 8;
                for (int px = 0; px < 8; px++) {
                    drow[px] = srow[px] | pal_base;
                }
            }
        }
    }

    // 2. Render fixed bottom HUD rows (0x4381..0x43BF, 2 rows of 31 tiles -> y=200..215 shifted by fine scroll)
    static const int SCROLL_TBL[8] = {2048, 1792, 1536, 1280, 1024, 768, 512, 256};
    int hud_base = 200 * 256 - SCROLL_TBL[fine_y] + fine_x;
    int vram_pos = 0x4381;
    for (int hr = 0; hr < 2; hr++) {
        int dst_pos = hud_base + hr * 8 * 256;
        for (int tx = 1; tx < 32; tx++) {
            uint8_t lo = hw->mem2[vram_pos];
            uint8_t hi = hw->mem2[vram_pos + 0x1000];
            vram_pos++;
            uint16_t word = (uint16_t)lo | ((uint16_t)hi << 8);
            int tile_num = word & 0x1FF;
            int pal_grp = (word >> 6) & 0x3F;
            uint8_t pal_base = hw->bg_pal_base[pal_grp];
            const uint8_t *tptr = &hw->gfx_tiles[tile_num * 64];
            for (int py = 0; py < 8; py++) {
                int off = dst_pos + py * 256;
                for (int px = 0; px < 8; px++) {
                    int idx = off + px;
                    if (idx >= 0 && idx < 256 * 216) {
                        hw->fb_idx[idx] = tptr[py * 8 + px] | pal_base;
                    }
                }
            }
            dst_pos += 8;
        }
        vram_pos++; // skip column 0 of next row
    }

    // 3. Render 18 Sprites from CPU1 RAM 0x7400..0x7447
    for (int s = 0; s < 18; s++) {
        const uint8_t *sp = &hw->mem1[0x7400 + s * 4];
        uint8_t code = sp[0];
        uint8_t ypos_raw = sp[1];
        uint16_t xattr = (uint16_t)sp[2] | ((uint16_t)sp[3] << 8);

        int w, h;
        const uint8_t *sdata;
        int mod = s % 3;
        if (mod == 0) {
            w = 64; h = 48;
            sdata = &hw->gfx_sprites[(code & 0x7C) << 10];
        } else if (mod == 1) {
            w = 16; h = 16;
            int idx = (code & 3) + ((code & 0x7C) << 2);
            sdata = &hw->gfx_sprites[0x0C00 + (idx << 8)];
        } else {
            w = 32; h = 32;
            sdata = &hw->gfx_sprites[(code & 0x7F) << 10];
        }

        int pal_grp = 64 + ((xattr >> 12) & 0x0F);
        uint8_t pal_base = hw->bg_pal_base[pal_grp];
        int sx0 = (xattr & 0x1FF) + fine_x;
        int sy0 = (fine_y - (int)ypos_raw + 1) & 0xFF;
        bool flip_x = (code & 0x80) != 0;

        if (flip_x) {
            int start_x = (sx0 + w) & 0x1FF;
            int cur_y = sy0;
            for (int by = 0; by < h; by += 16) {
                int cur_x = start_x;
                for (int bx = 0; bx < w; bx += 8) {
                    int y = cur_y;
                    for (int py = 0; py < 16; py++) {
                        int x = cur_x;
                        int y_wrapped = y & 0xFF;
                        for (int px = 0; px < 8; px++) {
                            uint8_t p = *sdata++;
                            if (p && x < 256 && y_wrapped < 216) {
                                uint8_t bg = hw->fb_idx[y_wrapped * 256 + x];
                                if (bg < hw->fg_threshold || (bg & 3) == 0) {
                                    hw->fb_idx[y_wrapped * 256 + x] = p | pal_base;
                                }
                            }
                            x = (x - 1) & 0x1FF;
                        }
                        y++;
                    }
                    cur_x = (cur_x - 8) & 0x1FF;
                }
                cur_y = (cur_y + 16) & 0xFF;
            }
        } else {
            int cur_y = sy0;
            for (int by = 0; by < h; by += 16) {
                int cur_x = sx0;
                for (int bx = 0; bx < w; bx += 8) {
                    int y = cur_y;
                    for (int py = 0; py < 16; py++) {
                        int x = cur_x;
                        int y_wrapped = y & 0xFF;
                        for (int px = 0; px < 8; px++) {
                            uint8_t p = *sdata++;
                            if (p && x < 256 && y_wrapped < 216) {
                                uint8_t bg = hw->fb_idx[y_wrapped * 256 + x];
                                if (bg < hw->fg_threshold || (bg & 3) == 0) {
                                    hw->fb_idx[y_wrapped * 256 + x] = p | pal_base;
                                }
                            }
                            x = (x + 1) & 0x1FF;
                        }
                        y++;
                    }
                    cur_x = (cur_x + 8) & 0x1FF;
                }
                cur_y = (cur_y + 16) & 0xFF;
            }
        }
    }

    // 4. Crop visible 248x208 window (fine_x..fine_x+248, fine_y..fine_y+208) -> RGBA8888
    for (int y = 0; y < KRACE_SCREEN_H; y++) {
        int sy = fine_y + y;
        if (sy >= 216) sy = 215;
        const uint8_t *srow = &hw->fb_idx[sy * 256 + fine_x];
        uint32_t *drow = &hw->fb_rgba[y * KRACE_SCREEN_W];
        for (int x = 0; x < KRACE_SCREEN_W; x++) {
            drow[x] = hw->pal_rgba[srow[x]];
        }
    }
}

// ==================== PUBLIC API ====================
bool krace_load_exp(KRaceHW *hw, const uint8_t *exp_data, size_t exp_size) {
    if (!exp_data || exp_size < 16) return false;
    uint8_t *dec = (uint8_t *)malloc(exp_size);
    if (!dec) return false;
    for (size_t i = 0; i < exp_size; i++) {
        dec[i] = (uint8_t)(exp_data[i] ^ (i & 0xFF));
    }

    memset(hw, 0, sizeof(*hw));
    size_t off = 0, out_sz = 0, used = 0;

    // 6 LZHUF blobs: ROM1, ROM2, ROM3, Sprites, Tiles, Palette PROM
    used = lzhuf_decompress_block(dec, exp_size, off, hw->mem1, 0x4000, &out_sz);
    if (!used) { free(dec); return false; }
    off += used;

    used = lzhuf_decompress_block(dec, exp_size, off, hw->mem2, 0x4000, &out_sz);
    if (!used) { free(dec); return false; }
    off += used;

    used = lzhuf_decompress_block(dec, exp_size, off, hw->mem3, 0x2000, &out_sz);
    if (!used) { free(dec); return false; }
    off += used;

    used = lzhuf_decompress_block(dec, exp_size, off, hw->gfx_sprites, sizeof(hw->gfx_sprites), &out_sz);
    if (!used) { free(dec); return false; }
    off += used;

    used = lzhuf_decompress_block(dec, exp_size, off, hw->gfx_tiles, sizeof(hw->gfx_tiles), &out_sz);
    if (!used) { free(dec); return false; }
    off += used;

    used = lzhuf_decompress_block(dec, exp_size, off, hw->raw_prom, sizeof(hw->raw_prom), &out_sz);
    free(dec);
    if (!used) return false;

    // Default NVRAM = 0xFF
    memset(&hw->mem1[0x4000], 0xFF, 0x800);
    memset(&hw->mem2[0x3000], 0xFF, 0x400);
    memset(&hw->mem3[0x2000], 0xFF, 0x200);

    build_palette(hw);
    hw->dipsw = 0xED;

    z80_init(&hw->cpu1, hw, cpu1_rd, cpu1_wr, cpu1_in, cpu1_out);
    z80_init(&hw->cpu2, hw, cpu2_rd, cpu2_wr, cpu2_in, cpu2_out);
    z80_init(&hw->cpu3, hw, cpu3_rd, cpu3_wr, cpu3_in, cpu3_out);
    ay8910_init(&hw->ay, 1789773, KRACE_AUDIO_RATE, ay_port_a_read, hw);

    krace_reset(hw);
    return true;
}

bool krace_load_exp_file(KRaceHW *hw, const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0) { fclose(f); return false; }
    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) { fclose(f); return false; }
    bool ok = (fread(buf, 1, (size_t)sz, f) == (size_t)sz);
    fclose(f);
    if (ok) ok = krace_load_exp(hw, buf, (size_t)sz);
    free(buf);
    return ok;
}

bool krace_load_nvram(KRaceHW *hw, const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    uint8_t raw[0x800];
    bool ok = (fread(raw, 1, sizeof(raw), f) == sizeof(raw));
    fclose(f);
    if (!ok) return false;
    for (int i = 0; i < 0x800; i++) {
        hw->mem1[0x4000 + i] = NVRAM_DEC_TBL[raw[i]];
    }
    return true;
}

bool krace_save_nvram(const KRaceHW *hw, const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    uint8_t raw[0x800];
    for (int i = 0; i < 0x800; i++) {
        raw[i] = NVRAM_ENC_TBL[hw->mem1[0x4000 + i]];
    }
    bool ok = (fwrite(raw, 1, sizeof(raw), f) == sizeof(raw));
    fclose(f);
    return ok;
}

void krace_reset(KRaceHW *hw) {
    z80_reset(&hw->cpu1);
    z80_reset(&hw->cpu2);
    z80_reset(&hw->cpu3);
    ay8910_reset(&hw->ay);
    memset(hw->in_port, 0xFF, sizeof(hw->in_port));
    hw->sensor_reg = 0xFF;
    hw->ppi_port[0] = hw->ppi_port[1] = hw->ppi_port[2] = 0xFF;
    hw->ppi_port[3] = 0;
    memset(hw->rtc_regs, 0, sizeof(hw->rtc_regs));
    hw->rtc_idx = 0;
    hw->cpu2_shared_flag = 0;
    hw->hopper_motor = false;
    hw->hopper_timer = 0;
    hw->coin_pulse_frames = 0;
    hw->prev_coin_in = false;
    hw->cpu3_irq_accum = 0;
}

static void apply_inputs(KRaceHW *hw, const KRaceInput *inp) {
    hw->in_port[0] = 0xFF; // 0x49d4bd
    hw->in_port[1] = 0xFF; // 0x49d4bc
    hw->in_port[2] = 0xFF; // 0x49d4bf
    hw->in_port[3] = 0xFF; // 0x49d4be
    hw->sensor_reg = 0xFF;

    if (!inp) return;
    if (inp->bet[BET_1_6]) hw->in_port[1] &= 0xFE;
    if (inp->bet[BET_1_5]) hw->in_port[0] &= 0xF7;
    if (inp->bet[BET_1_4]) hw->in_port[0] &= 0xFB;
    if (inp->bet[BET_1_3]) hw->in_port[0] &= 0xFD;
    if (inp->bet[BET_1_2]) hw->in_port[0] &= 0xFE;

    if (inp->bet[BET_2_6]) hw->in_port[2] &= 0xFE;
    if (inp->bet[BET_2_5]) hw->in_port[1] &= 0xF7;
    if (inp->bet[BET_2_4]) hw->in_port[1] &= 0xFB;
    if (inp->bet[BET_2_3]) hw->in_port[1] &= 0xFD;

    if (inp->bet[BET_3_6]) hw->in_port[2] &= 0xF7;
    if (inp->bet[BET_3_5]) hw->in_port[2] &= 0xFB;
    if (inp->bet[BET_3_4]) hw->in_port[2] &= 0xFD;

    if (inp->bet[BET_4_6]) hw->in_port[3] &= 0xFD;
    if (inp->bet[BET_4_5]) hw->in_port[3] &= 0xFE;

    if (inp->bet[BET_5_6]) hw->in_port[3] &= 0xFB;
    if (inp->start)        hw->in_port[3] &= 0xF7;

    if (inp->coin_in && !hw->prev_coin_in) {
        hw->coin_pulse_frames = 5;
    }
    hw->prev_coin_in = inp->coin_in;
    if (hw->coin_pulse_frames > 0) {
        hw->sensor_reg &= 0xFE;
        hw->coin_pulse_frames--;
    }
    if (inp->key_out) hw->sensor_reg &= 0xFB;
    if (inp->service) hw->sensor_reg &= 0xDF;
}

void krace_run_frame(KRaceHW *hw, const KRaceInput *inp, int16_t *audio_stereo_800) {
    apply_inputs(hw, inp);

    // Exact match to KRACE.EXE (0x4051e1..0x40586a):
    // Main loop targets 1ms per sub-slice (1000 Hz = 16.667 slices per 60Hz frame),
    // firing CPU3 IRQ (0x4157d0 -> ROM3 0x0038) at the end of EVERY 1ms slice!
    hw->cpu3_irq_accum += 1000;
    int num_slices = hw->cpu3_irq_accum / 60;
    hw->cpu3_irq_accum %= 60;

    const int STEPS_PER_FRAME = 7500;
    int step_acc = 0;
    int sample_acc = 0;

    for (int sl = 0; sl < num_slices; sl++) {
        int next_step = ((sl + 1) * STEPS_PER_FRAME) / num_slices;
        int slice_steps = next_step - step_acc;
        step_acc = next_step;

        for (int i = 0; i < slice_steps; i++) {
            z80_step(&hw->cpu1);
            z80_step(&hw->cpu2);
            if ((i & 3) != 0) z80_step(&hw->cpu3);
        }

        // Fire 1000 Hz sound timer IRQ on CPU3
        z80_irq(&hw->cpu3, 0x00);

        // Render exact proportional 48000 Hz audio samples for this 1ms slice
        int next_sample = ((sl + 1) * KRACE_AUDIO_SAMPLES_PER_FRAME) / num_slices;
        int slice_samples = next_sample - sample_acc;
        if (audio_stereo_800 && slice_samples > 0) {
            ay8910_render(&hw->ay, &audio_stereo_800[sample_acc * 2], slice_samples);
        }
        sample_acc = next_sample;
    }

    // Hopper payout sensor timer
    if (hw->hopper_motor) {
        hw->hopper_timer++;
        if (hw->hopper_timer >= 20) hw->hopper_timer = 0;
    } else {
        hw->hopper_timer = 0;
    }

    // VBlank video render + IRQ on CPU1 & CPU2
    render_video(hw);
    if (hw->rtc_regs[1] != 0) {
        z80_irq(&hw->cpu1, 0x00);
        z80_irq(&hw->cpu2, 0x00);
    } else {
        // Bootup: still fire CPU1/CPU2 IRQ if rtc_regs[1] hasn't been enabled yet?
        // In KRACE.EXE 0x405743: only fires when 0x48d1e2 != 0!
    }
}
