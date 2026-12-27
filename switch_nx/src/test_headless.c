#include "krace_hw.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void save_ppm(const char *path, const uint32_t *rgba, int w, int h) {
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int i = 0; i < w * h; i++) {
        uint32_t c = rgba[i];
        uint8_t rgb[3] = { (uint8_t)(c & 0xFF), (uint8_t)((c >> 8) & 0xFF), (uint8_t)((c >> 16) & 0xFF) };
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

int main(int argc, char **argv) {
    if (argc < 4) {
        printf("Usage: %s <krace.exp> <KRACE.DAT> <out_prefix>\n", argv[0]);
        return 1;
    }
    static KRaceHW hw;
    if (!krace_load_exp_file(&hw, argv[1])) {
        printf("FAILED to load %s\n", argv[1]);
        return 1;
    }
    krace_load_nvram(&hw, argv[2]);
    printf("Loaded %s + %s OK! fg_threshold=%u\n", argv[1], argv[2], hw.fg_threshold);

    KRaceInput inp;
    int16_t audio[KRACE_AUDIO_SAMPLES_PER_FRAME * 2];
    char path[256];

    // Run 180 frames to boot past RAM check onto betting screen
    memset(&inp, 0, sizeof(inp));
    for (int f = 0; f < 180; f++) {
        krace_run_frame(&hw, &inp, audio);
    }
    printf("After 180 frames: CPU1 PC=%04x, CPU2 PC=%04x, CPU3 PC=%04x, rtc_regs[1]=%02x\n",
           hw.cpu1.pc, hw.cpu2.pc, hw.cpu3.pc, hw.rtc_regs[1]);
    snprintf(path, sizeof(path), "%s_boot.ppm", argv[3]);
    save_ppm(path, hw.fb_rgba, KRACE_SCREEN_W, KRACE_SCREEN_H);

    // Insert 5 coins
    for (int c = 0; c < 5; c++) {
        inp.coin_in = true;
        for (int f = 0; f < 10; f++) krace_run_frame(&hw, &inp, audio);
        inp.coin_in = false;
        for (int f = 0; f < 15; f++) krace_run_frame(&hw, &inp, audio);
    }

    // Place bets on pair 1-6 and 2-5
    inp.bet[BET_1_6] = true;
    for (int f = 0; f < 10; f++) krace_run_frame(&hw, &inp, audio);
    inp.bet[BET_1_6] = false;
    for (int f = 0; f < 10; f++) krace_run_frame(&hw, &inp, audio);

    inp.bet[BET_2_5] = true;
    for (int f = 0; f < 10; f++) krace_run_frame(&hw, &inp, audio);
    inp.bet[BET_2_5] = false;
    for (int f = 0; f < 15; f++) krace_run_frame(&hw, &inp, audio);

    snprintf(path, sizeof(path), "%s_bet.ppm", argv[3]);
    save_ppm(path, hw.fb_rgba, KRACE_SCREEN_W, KRACE_SCREEN_H);

    // Press START to launch race!
    inp.start = true;
    for (int f = 0; f < 10; f++) krace_run_frame(&hw, &inp, audio);
    inp.start = false;
    for (int f = 0; f < 180; f++) krace_run_frame(&hw, &inp, audio);

    snprintf(path, sizeof(path), "%s_race.ppm", argv[3]);
    save_ppm(path, hw.fb_rgba, KRACE_SCREEN_W, KRACE_SCREEN_H);
    printf("Saved %s_boot.ppm, _bet.ppm, _race.ppm!\n", argv[3]);
    return 0;
}
