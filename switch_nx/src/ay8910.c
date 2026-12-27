#include "ay8910.h"
#include <string.h>

void ay8910_init(AY8910 *ay, uint32_t clock, uint32_t sample_rate,
                 uint8_t (*port_a_read)(void *), void *ctx) {
    memset(ay, 0, sizeof(*ay));
    ay->clock = clock;
    ay->sample_rate = sample_rate;
    ay->step_per_sample = ((double)clock / 8.0) / (double)sample_rate;
    ay->port_a_read = port_a_read;
    ay->ctx = ctx;

    // Exact MAME / KRACE.EXE 32-level logarithmic volume table
    // (0x423b30 = 16383.0, 0x423b20 = 0.8413951419545804 = 10^(-1.5/20))
    // Scaled to 10500 max per channel so 3 channels never clip 16-bit signed PCM
    double out = 10500.0;
    for (int i = 31; i > 0; i--) {
        ay->vol_tbl32[i] = (int32_t)(out + 0.5);
        out *= 0.8413951419545804;
    }
    ay->vol_tbl32[0] = 0;

    ay8910_reset(ay);
}

void ay8910_reset(AY8910 *ay) {
    memset(ay->regs, 0, sizeof(ay->regs));
    ay->latch = 0;
    for (int i = 0; i < 3; i++) { ay->cnt[i] = 0.0; ay->out[i] = 0; }
    ay->noise_cnt = 0.0;
    ay->noise_lfsr = 1;
    ay->noise_out = 1;
    ay->env_cnt = 0.0;
    ay->env_step = 31;
    ay->env_vol = 0;
    ay->env_holding = true;
    ay->dc_prev_in = 0.0;
    ay->dc_prev_out = 0.0;
}

void ay8910_write_addr(AY8910 *ay, uint8_t addr) {
    ay->latch = addr & 0x0F;
}

void ay8910_write_data(AY8910 *ay, uint8_t val) {
    uint8_t r = ay->latch & 0x0F;
    switch (r) {
        case 1: case 3: case 5: val &= 0x0F; break;
        case 6: case 8: case 9: case 10: val &= 0x1F; break;
        case 13:
            val &= 0x0F;
            ay->env_cnt = 0.0;
            ay->env_step = 31;
            ay->env_holding = false;
            ay->env_cont   = (val & 8) != 0;
            ay->env_attack = (val & 4) != 0;
            ay->env_alt    = (val & 2) != 0;
            ay->env_hold   = (val & 1) != 0;
            if (!ay->env_cont) {
                ay->env_hold = true;
                ay->env_alt = ay->env_attack;
            }
            ay->env_vol = ay->env_attack ? 0 : 31;
            break;
    }
    ay->regs[r] = val;
}

uint8_t ay8910_read_data(AY8910 *ay) {
    uint8_t r = ay->latch & 0x0F;
    if (r == 14) return ay->port_a_read ? ay->port_a_read(ay->ctx) : 0xFF;
    if (r == 15) return 0xFF;
    return ay->regs[r];
}

void ay8910_render(AY8910 *ay, int16_t *out_stereo, int num_samples) {
    uint32_t tp[3];
    for (int ch = 0; ch < 3; ch++) {
        tp[ch] = (uint32_t)ay->regs[ch * 2] | ((uint32_t)(ay->regs[ch * 2 + 1] & 0x0F) << 8);
        if (tp[ch] == 0) tp[ch] = 1;
    }
    uint32_t np = ay->regs[6] & 0x1F;
    if (np == 0) np = 1;
    uint32_t ep = (uint32_t)ay->regs[11] | ((uint32_t)ay->regs[12] << 8);
    if (ep == 0) ep = 1;
    uint8_t mixer = ay->regs[7];

    for (int s = 0; s < num_samples; s++) {
        for (int ch = 0; ch < 3; ch++) {
            ay->cnt[ch] += ay->step_per_sample;
            while (ay->cnt[ch] >= (double)tp[ch]) {
                ay->cnt[ch] -= (double)tp[ch];
                ay->out[ch] ^= 1;
            }
        }
        ay->noise_cnt += ay->step_per_sample;
        while (ay->noise_cnt >= (double)(np * 2)) {
            ay->noise_cnt -= (double)(np * 2);
            uint32_t bit = ((ay->noise_lfsr >> 0) ^ (ay->noise_lfsr >> 3)) & 1;
            ay->noise_lfsr = (ay->noise_lfsr >> 1) | (bit << 16);
            ay->noise_out = (uint8_t)(ay->noise_lfsr & 1);
        }
        // Envelope ticks at clock / (8 * ep) -> matches KRACE.EXE 0x402e28 (32 steps per period)
        if (!ay->env_holding) {
            ay->env_cnt += ay->step_per_sample;
            while (ay->env_cnt >= (double)ep) {
                ay->env_cnt -= (double)ep;
                ay->env_step--;
                if (ay->env_step < 0) {
                    if (ay->env_hold) {
                        ay->env_holding = true;
                        ay->env_vol = (ay->env_attack ^ ay->env_alt) ? 31 : 0;
                        break;
                    } else {
                        if (ay->env_alt) ay->env_attack = !ay->env_attack;
                        ay->env_step = 31;
                    }
                }
                ay->env_vol = ay->env_attack ? (uint8_t)(31 - ay->env_step) : (uint8_t)ay->env_step;
            }
        }

        int32_t raw_mix = 0;
        for (int ch = 0; ch < 3; ch++) {
            uint8_t tone_en  = ((mixer >> ch) & 1) == 0;
            uint8_t noise_en = ((mixer >> (ch + 3)) & 1) == 0;
            uint8_t gate = (!tone_en || ay->out[ch]) && (!noise_en || ay->noise_out);
            uint8_t vreg = ay->regs[8 + ch];
            int32_t vol;
            if (vreg & 0x10) {
                vol = ay->vol_tbl32[ay->env_vol & 31];
            } else {
                uint8_t v4 = vreg & 0x0F;
                vol = v4 ? ay->vol_tbl32[v4 * 2 + 1] : 0;
            }
            if (gate) raw_mix += vol;
        }

        // Clean 1st-order DC-blocking high-pass filter (removes unipolar DC offset cleanly)
        double x = (double)raw_mix;
        double y = x - ay->dc_prev_in + 0.996 * ay->dc_prev_out;
        ay->dc_prev_in = x;
        ay->dc_prev_out = y;

        int32_t sample = (int32_t)y;
        if (sample > 32767) sample = 32767;
        if (sample < -32768) sample = -32768;
        out_stereo[s * 2 + 0] = (int16_t)sample;
        out_stereo[s * 2 + 1] = (int16_t)sample;
    }
}
