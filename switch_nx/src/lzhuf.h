#ifndef LZHUF_H
#define LZHUF_H

#include <stdint.h>
#include <stddef.h>

// Decompresses one LZHUF+checksum block from src[offset..].
// Returns number of input bytes consumed (including 4-byte checksum), or 0 on error.
size_t lzhuf_decompress_block(const uint8_t *src, size_t src_len, size_t offset,
                              uint8_t *dst, size_t dst_cap, size_t *out_size);

#endif
