#ifndef KRACE_HW_H
#define KRACE_HW_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "z80.h"
#include "ay8910.h"

#define KRACE_SCREEN_W 248
#define KRACE_SCREEN_H 208
#define KRACE_AUDIO_RATE 48000
#define KRACE_AUDIO_SAMPLES_PER_FRAME 800

// 15 Quinella bet pairs (matching original K-Race 2001 table)
enum {
    BET_1_6 = 0, BET_1_5, BET_1_4, BET_1_3, BET_1_2,
    BET_2_6,     BET_2_5, BET_2_4, BET_2_3,
    BET_3_6,     BET_3_5, BET_3_4,
    BET_4_6,     BET_4_5,
    BET_5_6,
    BET_COUNT = 15
};

typedef struct {
    bool bet[BET_COUNT];
    bool start;
    bool coin_in;
    bool key_out;
    bool service;
} KRaceInput;

typedef struct {
    Z80 cpu1;
    Z80 cpu2;
    Z80 cpu3;
    AY8910 ay;

    // Memory regions
    uint8_t mem1[0x10000];      // CPU1: 0x0000..0x3FFF ROM1, 0x4000..0x47FF NVRAM, 0x7400..0x747F Sprites/WorkRAM
    uint8_t mem2[0x10000];      // CPU2: 0x0000..0x2FFF ROM2, 0x3000..0x33FF Shared+WorkRAM, 0x4000..0x53FF VRAM+Attr
    uint8_t mem3[0x10000];      // CPU3: 0x0000..0x0FFF ROM3, 0x2000..0x21FF Sound RAM

    uint8_t gfx_sprites[131072]; // Blob 4
    uint8_t gfx_tiles[131072];   // Blob 5
    uint8_t raw_prom[2048];      // Blob 6

    // Palette & priority
    uint32_t pal_rgba[256];      // ABGR8888 (R in low byte) or ARGB8888
    uint8_t  bg_pal_base[128];   // Base palette index (already shifted <<2) for groups 0..127
    uint8_t  fg_threshold;       // Threshold above which non-zero tile pixels mask sprites

    // Hardware latches & PPI
    uint8_t  ppi_port[4];        // 0x4dfe00..02, 0x48be60
    uint32_t cpu2_shared_flag;   // 0x48c850
    uint8_t  rtc_idx;            // 0x48d1e0
    uint8_t  rtc_regs[18];       // 0x48d1e1..0x48d1f2 (rtc_regs[1] = 0x48d1e2 display/irq enable!)
    uint8_t  in_port[4];         // 0x7800..0x7803 active low
    uint8_t  sensor_reg;         // 0x48d1cb active low
    uint8_t  dipsw;              // 0x48d1ca (default 0xED)
    uint8_t  lamp_reg;           // 0x48bbc4
    bool     hopper_motor;       // 0x49d224
    int      hopper_timer;       // 0x43b81c
    int      coin_pulse_frames;  // 0x48d204
    bool     prev_coin_in;
    int      cpu3_irq_accum;

    // Video framebuffers
    uint8_t  fb_idx[256 * 216];                       // Internal indexed tile+sprite buffer
    uint32_t fb_rgba[KRACE_SCREEN_W * KRACE_SCREEN_H]; // Output 248x208 RGBA8888 (0xAABBGGRR)
} KRaceHW;

bool krace_load_exp(KRaceHW *hw, const uint8_t *exp_data, size_t exp_size);
bool krace_load_exp_file(KRaceHW *hw, const char *path);
bool krace_load_nvram(KRaceHW *hw, const char *path);
bool krace_save_nvram(const KRaceHW *hw, const char *path);
void krace_reset(KRaceHW *hw);
void krace_run_frame(KRaceHW *hw, const KRaceInput *inp, int16_t *audio_stereo_800);

#endif
