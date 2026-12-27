#ifndef Z80_H
#define Z80_H

#include <stdint.h>
#include <stdbool.h>

typedef struct Z80 Z80;

typedef uint8_t (*z80_read_fn)(void *ctx, uint16_t addr);
typedef void    (*z80_write_fn)(void *ctx, uint16_t addr, uint8_t val);
typedef uint8_t (*z80_in_fn)(void *ctx, uint16_t port);
typedef void    (*z80_out_fn)(void *ctx, uint16_t port, uint8_t val);

struct Z80 {
    uint8_t  a, f, b, c, d, e, h, l;
    uint8_t  a2, f2, b2, c2, d2, e2, h2, l2;
    uint16_t ix, iy, sp, pc;
    uint8_t  i, r;
    uint8_t  iff1, iff2, im;
    bool     halted;
    bool     ei_delay;
    bool     nmi_pending;
    bool     irq_pending;
    uint8_t  irq_vec;

    void        *ctx;
    z80_read_fn  mem_read;
    z80_write_fn mem_write;
    z80_in_fn    io_in;
    z80_out_fn   io_out;
};

void z80_init(Z80 *cpu, void *ctx, z80_read_fn mr, z80_write_fn mw, z80_in_fn ioi, z80_out_fn ioo);
void z80_reset(Z80 *cpu);
void z80_nmi(Z80 *cpu);
void z80_irq(Z80 *cpu, uint8_t vec);
int  z80_step(Z80 *cpu);

#endif
