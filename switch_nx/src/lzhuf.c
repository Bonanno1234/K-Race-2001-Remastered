#include "lzhuf.h"
#include "krace_tables.h"
#include <string.h>

#define LZH_N         4096
#define LZH_F         60
#define LZH_THRESHOLD 2
#define LZH_N_CHAR    (256 - LZH_THRESHOLD + LZH_F)
#define LZH_T         (LZH_N_CHAR * 2 - 1)
#define LZH_R         (LZH_T - 1)
#define LZH_MAX_FREQ  0x8000

typedef struct {
    const uint8_t *src;
    size_t src_len;
    size_t pos;
    uint16_t getbuf;
    int getlen;
    uint16_t freq[LZH_T + 1];
    int16_t  prnt[LZH_T + LZH_N_CHAR];
    int16_t  son[LZH_T];
} LzhState;

static inline uint8_t getbit(LzhState *s) {
    while (s->getlen <= 8) {
        uint8_t b = (s->pos < s->src_len) ? s->src[s->pos] : 0;
        s->pos++;
        s->getbuf |= (uint16_t)((uint32_t)b << (8 - s->getlen));
        s->getlen += 8;
    }
    uint8_t bit = (s->getbuf & 0x8000) ? 1 : 0;
    s->getbuf <<= 1;
    s->getlen -= 1;
    return bit;
}

static inline uint8_t getbyte(LzhState *s) {
    while (s->getlen <= 8) {
        uint8_t b = (s->pos < s->src_len) ? s->src[s->pos] : 0;
        s->pos++;
        s->getbuf |= (uint16_t)((uint32_t)b << (8 - s->getlen));
        s->getlen += 8;
    }
    uint8_t val = (uint8_t)(s->getbuf >> 8);
    s->getbuf <<= 8;
    s->getlen -= 8;
    return val;
}

static void reconst(LzhState *s) {
    int i, j, k;
    j = 0;
    for (i = 0; i < LZH_T; i++) {
        if (s->son[i] >= LZH_T) {
            s->freq[j] = (s->freq[i] + 1) >> 1;
            s->son[j] = s->son[i];
            j++;
        }
    }
    for (i = 0, j = LZH_N_CHAR; j < LZH_T; i += 2, j++) {
        k = i + 1;
        uint16_t f = s->freq[j] = s->freq[i] + s->freq[k];
        for (k = j - 1; f < s->freq[k]; k--) {}
        k++;
        int l = j - k;
        memmove(&s->freq[k + 1], &s->freq[k], l * sizeof(uint16_t));
        s->freq[k] = f;
        memmove(&s->son[k + 1], &s->son[k], l * sizeof(int16_t));
        s->son[k] = i;
    }
    for (i = 0; i < LZH_T; i++) {
        k = s->son[i];
        if (k >= LZH_T) s->prnt[k] = i;
        else s->prnt[k] = s->prnt[k + 1] = i;
    }
}

static void update_tree(LzhState *s, int c) {
    if (s->freq[LZH_R] == LZH_MAX_FREQ) reconst(s);
    c = s->prnt[c + LZH_T];
    do {
        uint16_t k = ++s->freq[c];
        int l = c + 1;
        if (k > s->freq[l]) {
            while (k > s->freq[l + 1]) l++;
            s->freq[c] = s->freq[l];
            s->freq[l] = k;
            int i = s->son[c];
            s->prnt[i] = l;
            if (i < LZH_T) s->prnt[i + 1] = l;
            int j = s->son[l];
            s->son[l] = i;
            s->prnt[j] = c;
            if (j < LZH_T) s->prnt[j + 1] = c;
            s->son[c] = j;
            c = l;
        }
    } while ((c = s->prnt[c]) != 0);
}

size_t lzhuf_decompress_block(const uint8_t *src, size_t src_len, size_t offset,
                              uint8_t *dst, size_t dst_cap, size_t *out_size) {
    if (offset + 4 > src_len) return 0;
    uint32_t textsize = (uint32_t)src[offset] | ((uint32_t)src[offset+1] << 8) |
                        ((uint32_t)src[offset+2] << 16) | ((uint32_t)src[offset+3] << 24);
    if (textsize > dst_cap) return 0;

    LzhState s;
    memset(&s, 0, sizeof(s));
    s.src = src;
    s.src_len = src_len;
    s.pos = offset + 4;

    for (int i = 0; i < LZH_N_CHAR; i++) {
        s.freq[i] = 1;
        s.son[i] = i + LZH_T;
        s.prnt[i + LZH_T] = i;
    }
    int i = 0, j = LZH_N_CHAR;
    while (j <= LZH_R) {
        s.freq[j] = s.freq[i] + s.freq[i + 1];
        s.son[j] = i;
        s.prnt[i] = s.prnt[i + 1] = j;
        i += 2; j++;
    }
    s.freq[LZH_T] = 0xFFFF;
    s.prnt[LZH_R] = 0;

    uint8_t text_buf[LZH_N];
    memset(text_buf, 0x20, sizeof(text_buf));
    int r = LZH_N - LZH_F;
    uint32_t count = 0;
    uint32_t act_chk = 0;

    while (count < textsize) {
        int c = s.son[LZH_R];
        while (c < LZH_T) c = s.son[c + getbit(&s)];
        c -= LZH_T;
        update_tree(&s, c);
        if (c < 256) {
            dst[count++] = (uint8_t)c;
            act_chk += (uint8_t)c;
            text_buf[r] = (uint8_t)c;
            r = (r + 1) & (LZH_N - 1);
        } else {
            uint8_t b = getbyte(&s);
            int hi = (int)LZHUF_D_CODE[b] << 6;
            int jj = (int)LZHUF_D_LEN[b] - 2;
            while (jj-- > 0) b = (uint8_t)((b << 1) | getbit(&s));
            int dist = hi | (b & 0x3F);
            int src_i = (r - dist - 1) & (LZH_N - 1);
            int len = c - 255 + LZH_THRESHOLD;
            for (int k = 0; k < len && count < textsize; k++) {
                uint8_t ch = text_buf[(src_i + k) & (LZH_N - 1)];
                dst[count++] = ch;
                act_chk += ch;
                text_buf[r] = ch;
                r = (r + 1) & (LZH_N - 1);
            }
        }
    }

    size_t consumed = ((s.pos - offset) - (size_t)(s.getlen >> 3) + 3) & ~(size_t)3;
    size_t chk_off = offset + consumed;
    if (chk_off + 4 > src_len) return 0;
    uint32_t exp_chk = (uint32_t)src[chk_off] | ((uint32_t)src[chk_off+1] << 8) |
                       ((uint32_t)src[chk_off+2] << 16) | ((uint32_t)src[chk_off+3] << 24);
    if (exp_chk != act_chk) return 0;
    if (out_size) *out_size = textsize;
    return consumed + 4;
}
