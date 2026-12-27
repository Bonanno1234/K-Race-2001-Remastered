#ifndef AY8910_H
#define AY8910_H

#include <stdint.h>
#include <stdbool.h>

typedef struct {
    uint32_t clock;
    uint32_t sample_rate;
    double step_per_sample; // (clock / 8.0) / sample_rate

    uint8_t regs[16];
    uint8_t latch;

    double cnt[3];
    uint8_t out[3];

    double noise_cnt;
    uint32_t noise_lfsr;
    uint8_t noise_out;

    // 32-step MAME-accurate AY-3-8910 envelope (matches KRACE.EXE 0x402e6c)
    double env_cnt;
    int env_step;          // 31 down to 0
    uint8_t env_vol;       // 0..31 index into vol_tbl32
    bool env_holding;
    bool env_hold;
    bool env_alt;
    bool env_attack;
    bool env_cont;

    int32_t vol_tbl32[32]; // -1.5dB/step logarithmic table (matches KRACE.EXE 0x4be9a8)
    double dc_prev_in;
    double dc_prev_out;

    uint8_t (*port_a_read)(void *ctx);
    void *ctx;
} AY8910;

void ay8910_init(AY8910 *ay, uint32_t clock, uint32_t sample_rate,
                 uint8_t (*port_a_read)(void *), void *ctx);
void ay8910_reset(AY8910 *ay);
void ay8910_write_addr(AY8910 *ay, uint8_t addr);
void ay8910_write_data(AY8910 *ay, uint8_t val);
uint8_t ay8910_read_data(AY8910 *ay);
void ay8910_render(AY8910 *ay, int16_t *out_stereo, int num_samples);

#endif
