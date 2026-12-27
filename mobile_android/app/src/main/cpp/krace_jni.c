/*
 * K-Race 2001 Remaster — Android NDK JNI Bridge
 * Remaster by Bonano
 */
#include <jni.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "krace_hw.h"
#include "krace_tables.h"

static KRaceHW *g_hw = NULL;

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

JNIEXPORT jboolean JNICALL
Java_com_bonano_krace2001_MainActivity_nativeInit(
    JNIEnv *env, jobject thiz, jbyteArray expArr, jbyteArray nvramArr) {
    (void)thiz;
    if (g_hw) {
        free(g_hw);
        g_hw = NULL;
    }
    if (!expArr) return JNI_FALSE;

    jsize expLen = (*env)->GetArrayLength(env, expArr);
    jbyte *expBytes = (*env)->GetByteArrayElements(env, expArr, NULL);
    if (!expBytes) return JNI_FALSE;

    g_hw = (KRaceHW *)calloc(1, sizeof(KRaceHW));
    bool ok = g_hw && krace_load_exp(g_hw, (const uint8_t *)expBytes, (size_t)expLen);
    (*env)->ReleaseByteArrayElements(env, expArr, expBytes, JNI_ABORT);

    if (!ok) {
        if (g_hw) { free(g_hw); g_hw = NULL; }
        return JNI_FALSE;
    }

    if (nvramArr && (*env)->GetArrayLength(env, nvramArr) == 0x800) {
        jbyte *nv = (*env)->GetByteArrayElements(env, nvramArr, NULL);
        if (nv) {
            for (int i = 0; i < 0x800; i++) {
                g_hw->mem1[0x4000 + i] = NVRAM_DEC_TBL[(uint8_t)nv[i]];
            }
            (*env)->ReleaseByteArrayElements(env, nvramArr, nv, JNI_ABORT);
        }
    }

    krace_reset(g_hw);

    /* Skip 3.6s arcade power-on empty boot screen immediately */
    KRaceInput empty;
    int16_t dummy_aud[KRACE_AUDIO_SAMPLES_PER_FRAME * 2];
    memset(&empty, 0, sizeof(empty));
    for (int w = 0; w < 250; w++) {
        krace_run_frame(g_hw, &empty, dummy_aud);
    }
    return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL
Java_com_bonano_krace2001_MainActivity_nativeStep(
    JNIEnv *env, jobject thiz,
    jbooleanArray betsArr, jboolean start, jboolean coin, jboolean keyout,
    jintArray outArgbArr, jshortArray outPcmArr) {
    (void)thiz;
    if (!g_hw) return JNI_FALSE;

    KRaceInput inp;
    memset(&inp, 0, sizeof(inp));
    if (betsArr && (*env)->GetArrayLength(env, betsArr) >= BET_COUNT) {
        jboolean *b = (*env)->GetBooleanArrayElements(env, betsArr, NULL);
        if (b) {
            for (int i = 0; i < BET_COUNT; i++) inp.bet[i] = (b[i] != JNI_FALSE);
            (*env)->ReleaseBooleanArrayElements(env, betsArr, b, JNI_ABORT);
        }
    }
    inp.start = (start != JNI_FALSE);
    inp.coin_in = (coin != JNI_FALSE);
    inp.key_out = (keyout != JNI_FALSE);

    int16_t pcm[KRACE_AUDIO_SAMPLES_PER_FRAME * 2];
    krace_run_frame(g_hw, &inp, pcm);

    if (outArgbArr && (*env)->GetArrayLength(env, outArgbArr) >= KRACE_SCREEN_W * KRACE_SCREEN_H) {
        jint *dst = (*env)->GetIntArrayElements(env, outArgbArr, NULL);
        if (dst) {
            for (int i = 0; i < KRACE_SCREEN_W * KRACE_SCREEN_H; i++) {
                uint32_t c = g_hw->fb_rgba[i];
                uint32_t r = c & 0xFF;
                uint32_t g = (c >> 8) & 0xFF;
                uint32_t b = (c >> 16) & 0xFF;
                dst[i] = (jint)(0xFF000000u | (r << 16) | (g << 8) | b);
            }
            (*env)->ReleaseIntArrayElements(env, outArgbArr, dst, 0);
        }
    }

    if (outPcmArr && (*env)->GetArrayLength(env, outPcmArr) >= KRACE_AUDIO_SAMPLES_PER_FRAME * 2) {
        (*env)->SetShortArrayRegion(env, outPcmArr, 0, KRACE_AUDIO_SAMPLES_PER_FRAME * 2, pcm);
    }

    return is_betting_grid_visible(g_hw) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jbyteArray JNICALL
Java_com_bonano_krace2001_MainActivity_nativeGetNvram(JNIEnv *env, jobject thiz) {
    (void)thiz;
    if (!g_hw) return NULL;
    jbyteArray arr = (*env)->NewByteArray(env, 0x800);
    if (!arr) return NULL;
    uint8_t raw[0x800];
    for (int i = 0; i < 0x800; i++) {
        raw[i] = NVRAM_ENC_TBL[g_hw->mem1[0x4000 + i]];
    }
    (*env)->SetByteArrayRegion(env, arr, 0, 0x800, (const jbyte *)raw);
    return arr;
}

JNIEXPORT void JNICALL
Java_com_bonano_krace2001_MainActivity_nativeDestroy(JNIEnv *env, jobject thiz) {
    (void)env; (void)thiz;
    if (g_hw) {
        free(g_hw);
        g_hw = NULL;
    }
}
