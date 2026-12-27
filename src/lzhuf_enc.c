#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

#define N 4096
#define F 60
#define THRESHOLD 2
#define NIL N
#define N_CHAR (256 - THRESHOLD + F)
#define T (N_CHAR * 2 - 1)
#define R (T - 1)
#define MAX_FREQ 0x8000

static const uint8_t p_len[64] = {
    0x03,0x04,0x04,0x04,0x05,0x05,0x05,0x05,
    0x05,0x05,0x05,0x05,0x06,0x06,0x06,0x06,
    0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,
    0x07,0x07,0x07,0x07,0x07,0x07,0x07,0x07,
    0x07,0x07,0x07,0x07,0x07,0x07,0x07,0x07,
    0x07,0x07,0x07,0x07,0x07,0x07,0x07,0x07,
    0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,
    0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08
};
static const uint8_t p_code[64] = {
    0x00,0x20,0x30,0x40,0x50,0x58,0x60,0x68,
    0x70,0x78,0x80,0x88,0x90,0x94,0x98,0x9C,
    0xA0,0xA4,0xA8,0xAC,0xB0,0xB4,0xB8,0xBC,
    0xC0,0xC2,0xC4,0xC6,0xC8,0xCA,0xCC,0xCE,
    0xD0,0xD2,0xD4,0xD6,0xD8,0xDA,0xDC,0xDE,
    0xE0,0xE2,0xE4,0xE6,0xE8,0xEA,0xEC,0xEE,
    0xF0,0xF1,0xF2,0xF3,0xF4,0xF5,0xF6,0xF7,
    0xF8,0xF9,0xFA,0xFB,0xFC,0xFD,0xFE,0xFF
};

static uint8_t text_buf[N + F - 1];
static int match_position, match_length;
static int lson[N + 1], rson[N + 257], dad[N + 1];
static uint16_t freq[T + 1];
static int prnt[T + N_CHAR], son[T];

static uint8_t *outbuf;
static size_t outpos;
static uint16_t putbuf = 0;
static int putlen = 0;

static void Putcode(int l, uint16_t c) {
    putbuf |= c >> putlen;
    if ((putlen += l) >= 8) {
        outbuf[outpos++] = (uint8_t)(putbuf >> 8);
        if ((putlen -= 8) >= 8) {
            outbuf[outpos++] = (uint8_t)(putbuf & 0xFF);
            putlen -= 8;
            putbuf = c << (l - putlen);
        } else {
            putbuf <<= 8;
        }
    }
}

static void InitTree(void) {
    int i;
    for (i = N + 1; i <= N + 256; i++) rson[i] = NIL;
    for (i = 0; i < N; i++) dad[i] = NIL;
}

static void InsertNode(int r) {
    int i, p, cmp;
    uint8_t *key = &text_buf[r];
    cmp = 1;
    p = N + 1 + key[0];
    rson[r] = lson[r] = NIL;
    match_length = 0;
    for (;;) {
        if (cmp >= 0) {
            if (rson[p] != NIL) p = rson[p];
            else { rson[p] = r; dad[r] = p; return; }
        } else {
            if (lson[p] != NIL) p = lson[p];
            else { lson[p] = r; dad[r] = p; return; }
        }
        for (i = 1; i < F; i++)
            if ((cmp = key[i] - text_buf[p + i]) != 0) break;
        if (i > THRESHOLD) {
            if (i > match_length) {
                match_position = ((r - p) & (N - 1)) - 1;
                if ((match_length = i) >= F) break;
            }
            if (i == match_length) {
                int c = ((r - p) & (N - 1)) - 1;
                if (c < match_position) match_position = c;
            }
        }
    }
    dad[r] = dad[p]; lson[r] = lson[p]; rson[r] = rson[p];
    dad[lson[p]] = r; dad[rson[p]] = r;
    if (rson[dad[p]] == p) rson[dad[p]] = r;
    else lson[dad[p]] = r;
    dad[p] = NIL;
}

static void DeleteNode(int p) {
    int q;
    if (dad[p] == NIL) return;
    if (rson[p] == NIL) q = lson[p];
    else if (lson[p] == NIL) q = rson[p];
    else {
        q = lson[p];
        if (rson[q] != NIL) {
            do { q = rson[q]; } while (rson[q] != NIL);
            rson[dad[q]] = lson[q]; dad[lson[q]] = dad[q];
            lson[q] = lson[p]; dad[lson[p]] = q;
        }
        rson[q] = rson[p]; dad[rson[p]] = q;
    }
    dad[q] = dad[p];
    if (rson[dad[p]] == p) rson[dad[p]] = q;
    else lson[dad[p]] = q;
    dad[p] = NIL;
}

static void StartHuff(void) {
    int i, j;
    for (i = 0; i < N_CHAR; i++) {
        freq[i] = 1; son[i] = i + T; prnt[i + T] = i;
    }
    i = 0; j = N_CHAR;
    while (j <= R) {
        freq[j] = freq[i] + freq[i + 1];
        son[j] = i;
        prnt[i] = prnt[i + 1] = j;
        i += 2; j++;
    }
    freq[T] = 0xFFFF;
    prnt[R] = 0;
}

static void reconst(void) {
    int i, j, k;
    uint16_t f, l;
    j = 0;
    for (i = 0; i < T; i++) {
        if (son[i] >= T) {
            freq[j] = (freq[i] + 1) / 2;
            son[j] = son[i];
            j++;
        }
    }
    for (i = 0, j = N_CHAR; j < T; i += 2, j++) {
        k = i + 1;
        f = freq[j] = freq[i] + freq[k];
        for (k = j - 1; f < freq[k]; k--);
        k++;
        l = (j - k) * 2;
        memmove(&freq[k + 1], &freq[k], l);
        freq[k] = f;
        memmove(&son[k + 1], &son[k], (j - k) * sizeof(int));
        son[k] = i;
    }
    for (i = 0; i < T; i++) {
        if ((k = son[i]) >= T) prnt[k] = i;
        else prnt[k] = prnt[k + 1] = i;
    }
}

static void update(int c) {
    int i, j, k, l;
    if (freq[R] == MAX_FREQ) reconst();
    c = prnt[c + T];
    do {
        k = ++freq[c];
        if (k > freq[l = c + 1]) {
            while (k > freq[++l]);
            l--;
            freq[c] = freq[l]; freq[l] = k;
            i = son[c]; prnt[i] = l;
            if (i < T) prnt[i + 1] = l;
            j = son[l]; son[l] = i; prnt[j] = c;
            if (j < T) prnt[j + 1] = c;
            son[c] = j; c = l;
        }
    } while ((c = prnt[c]) != 0);
}

static void EncodeChar(uint16_t c) {
    uint16_t i = 0;
    int j = 0, k = prnt[c + T];
    do {
        i >>= 1;
        if (k & 1) i += 0x8000;
        j++;
    } while ((k = prnt[k]) != R);
    Putcode(j, i);
    update(c);
}

static void EncodePosition(uint16_t c) {
    uint16_t i = c >> 6;
    Putcode(p_len[i], (uint16_t)p_code[i] << 8);
    Putcode(6, (c & 0x3F) << 10);
}

int main(int argc, char **argv) {
    if (argc != 3) return 1;
    FILE *fi = fopen(argv[1], "rb");
    if (!fi) return 2;
    fseek(fi, 0, SEEK_END);
    uint32_t textsize = (uint32_t)ftell(fi);
    fseek(fi, 0, SEEK_SET);
    uint8_t *inbuf = malloc(textsize);
    fread(inbuf, 1, textsize, fi);
    fclose(fi);

    outbuf = calloc(textsize * 2 + 1024, 1);
    memcpy(outbuf, &textsize, 4);
    outpos = 4;
    putbuf = 0; putlen = 0;

    StartHuff();
    InitTree();
    int s = 0, r = N - F;
    for (int i = s; i < r; i++) text_buf[i] = ' ';
    size_t inpos = 0;
    int len;
    for (len = 0; len < F && inpos < textsize; len++)
        text_buf[r + len] = inbuf[inpos++];
    for (int i = 1; i <= F; i++) InsertNode(r - i);
    InsertNode(r);
    do {
        if (match_length > len) match_length = len;
        if (match_length <= THRESHOLD) {
            match_length = 1;
            EncodeChar(text_buf[r]);
        } else {
            EncodeChar(255 - THRESHOLD + match_length);
            EncodePosition((uint16_t)match_position);
        }
        int last_match_length = match_length;
        int i;
        for (i = 0; i < last_match_length && inpos < textsize; i++) {
            DeleteNode(s);
            uint8_t c = inbuf[inpos++];
            text_buf[s] = c;
            if (s < F - 1) text_buf[s + N] = c;
            s = (s + 1) & (N - 1);
            r = (r + 1) & (N - 1);
            InsertNode(r);
        }
        while (i++ < last_match_length) {
            DeleteNode(s);
            s = (s + 1) & (N - 1);
            r = (r + 1) & (N - 1);
            if (--len) InsertNode(r);
        }
    } while (len > 0);
    if (putlen) outbuf[outpos++] = (uint8_t)(putbuf >> 8);
    // Align to 4 bytes matching KRACE.EXE 0x401970
    while (outpos & 3) outbuf[outpos++] = 0;
    // Append 32-bit byte-sum checksum matching KRACE.EXE 0x401dc0
    uint32_t chk = 0;
    for (uint32_t i = 0; i < textsize; i++) chk += inbuf[i];
    memcpy(outbuf + outpos, &chk, 4);
    outpos += 4;

    FILE *fo = fopen(argv[2], "wb");
    fwrite(outbuf, 1, outpos, fo);
    fclose(fo);
    free(inbuf); free(outbuf);
    return 0;
}
