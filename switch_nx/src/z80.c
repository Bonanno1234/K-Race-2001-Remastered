#include "z80.h"
#include <string.h>

#define F_C  0x01
#define F_N  0x02
#define F_PV 0x04
#define F_3  0x08
#define F_H  0x10
#define F_5  0x20
#define F_Z  0x40
#define F_S  0x80

static uint8_t szp_tbl[256];
static bool tables_init = false;

static void init_tables(void) {
    if (tables_init) return;
    for (int i = 0; i < 256; i++) {
        uint8_t p = 0;
        for (int b = 0; b < 8; b++) if (i & (1 << b)) p++;
        uint8_t f = (i & (F_S | F_5 | F_3));
        if (i == 0) f |= F_Z;
        if ((p & 1) == 0) f |= F_PV;
        szp_tbl[i] = f;
    }
    tables_init = true;
}

static inline uint8_t sz_flags(uint8_t v) {
    return (v & (F_S | F_5 | F_3)) | (v == 0 ? F_Z : 0);
}

static inline uint8_t rb(Z80 *z, uint16_t a) { return z->mem_read(z->ctx, a); }
static inline void    wb(Z80 *z, uint16_t a, uint8_t v) { z->mem_write(z->ctx, a, v); }
static inline uint16_t rw(Z80 *z, uint16_t a) { return (uint16_t)(rb(z, a) | ((uint16_t)rb(z, a + 1) << 8)); }
static inline void    ww(Z80 *z, uint16_t a, uint16_t v) { wb(z, a, v & 0xFF); wb(z, a + 1, v >> 8); }
static inline uint8_t fetch(Z80 *z) { return rb(z, z->pc++); }
static inline uint16_t fetch16(Z80 *z) { uint16_t lo = fetch(z); return lo | ((uint16_t)fetch(z) << 8); }
static inline void    push16(Z80 *z, uint16_t v) { z->sp -= 2; ww(z, z->sp, v); }
static inline uint16_t pop16(Z80 *z) { uint16_t v = rw(z, z->sp); z->sp += 2; return v; }

static inline uint16_t get_bc(Z80 *z) { return ((uint16_t)z->b << 8) | z->c; }
static inline uint16_t get_de(Z80 *z) { return ((uint16_t)z->d << 8) | z->e; }
static inline uint16_t get_hl(Z80 *z) { return ((uint16_t)z->h << 8) | z->l; }
static inline uint16_t get_af(Z80 *z) { return ((uint16_t)z->a << 8) | z->f; }
static inline void set_bc(Z80 *z, uint16_t v) { z->b = v >> 8; z->c = v & 0xFF; }
static inline void set_de(Z80 *z, uint16_t v) { z->d = v >> 8; z->e = v & 0xFF; }
static inline void set_hl(Z80 *z, uint16_t v) { z->h = v >> 8; z->l = v & 0xFF; }
static inline void set_af(Z80 *z, uint16_t v) { z->a = v >> 8; z->f = v & 0xFF; }

static inline void inc_r(Z80 *z) { z->r = (z->r & 0x80) | ((z->r + 1) & 0x7F); }

void z80_init(Z80 *cpu, void *ctx, z80_read_fn mr, z80_write_fn mw, z80_in_fn ioi, z80_out_fn ioo) {
    init_tables();
    memset(cpu, 0, sizeof(*cpu));
    cpu->ctx = ctx;
    cpu->mem_read = mr;
    cpu->mem_write = mw;
    cpu->io_in = ioi;
    cpu->io_out = ioo;
    z80_reset(cpu);
}

void z80_reset(Z80 *cpu) {
    cpu->a = cpu->f = cpu->b = cpu->c = cpu->d = cpu->e = cpu->h = cpu->l = 0;
    cpu->a2 = cpu->f2 = cpu->b2 = cpu->c2 = cpu->d2 = cpu->e2 = cpu->h2 = cpu->l2 = 0;
    cpu->ix = cpu->iy = 0;
    cpu->sp = 0xFFFF;
    cpu->pc = 0x0000;
    cpu->i = cpu->r = 0;
    cpu->iff1 = cpu->iff2 = 0;
    cpu->im = 0;
    cpu->halted = false;
    cpu->ei_delay = false;
    cpu->nmi_pending = false;
    cpu->irq_pending = false;
    cpu->irq_vec = 0xFF;
}

void z80_nmi(Z80 *cpu) { cpu->nmi_pending = true; }
void z80_irq(Z80 *cpu, uint8_t vec) { cpu->irq_pending = true; cpu->irq_vec = vec; }

static inline uint8_t alu_add(Z80 *z, uint8_t a, uint8_t b, uint8_t c) {
    int res = a + b + c;
    uint8_t r = (uint8_t)res;
    uint8_t f = sz_flags(r);
    if (res > 0xFF) f |= F_C;
    if (((a ^ b ^ r) & 0x10)) f |= F_H;
    if ((~(a ^ b) & (a ^ r) & 0x80)) f |= F_PV;
    z->f = f;
    return r;
}

static inline uint8_t alu_sub(Z80 *z, uint8_t a, uint8_t b, uint8_t c) {
    int res = a - b - c;
    uint8_t r = (uint8_t)res;
    uint8_t f = sz_flags(r) | F_N;
    if (res < 0) f |= F_C;
    if (((a ^ b ^ r) & 0x10)) f |= F_H;
    if (((a ^ b) & (a ^ r) & 0x80)) f |= F_PV;
    z->f = f;
    return r;
}

static inline void alu_cp(Z80 *z, uint8_t a, uint8_t b) {
    int res = a - b;
    uint8_t r = (uint8_t)res;
    uint8_t f = (r & F_S) | (r == 0 ? F_Z : 0) | (b & (F_5 | F_3)) | F_N;
    if (res < 0) f |= F_C;
    if (((a ^ b ^ r) & 0x10)) f |= F_H;
    if (((a ^ b) & (a ^ r) & 0x80)) f |= F_PV;
    z->f = f;
}

static inline uint8_t alu_inc(Z80 *z, uint8_t v) {
    uint8_t r = v + 1;
    uint8_t f = (z->f & F_C) | sz_flags(r);
    if ((r & 0x0F) == 0) f |= F_H;
    if (v == 0x7F) f |= F_PV;
    z->f = f;
    return r;
}

static inline uint8_t alu_dec(Z80 *z, uint8_t v) {
    uint8_t r = v - 1;
    uint8_t f = (z->f & F_C) | sz_flags(r) | F_N;
    if ((v & 0x0F) == 0) f |= F_H;
    if (v == 0x80) f |= F_PV;
    z->f = f;
    return r;
}

static inline uint16_t alu_add16(Z80 *z, uint16_t a, uint16_t b) {
    uint32_t res = (uint32_t)a + b;
    uint16_t r = (uint16_t)res;
    uint8_t f = (z->f & (F_S | F_Z | F_PV)) | ((r >> 8) & (F_5 | F_3));
    if (res > 0xFFFF) f |= F_C;
    if (((a ^ b ^ r) & 0x1000)) f |= F_H;
    z->f = f;
    return r;
}

static inline uint16_t alu_adc16(Z80 *z, uint16_t a, uint16_t b) {
    uint32_t c = (z->f & F_C) ? 1 : 0;
    uint32_t res = (uint32_t)a + b + c;
    uint16_t r = (uint16_t)res;
    uint8_t f = ((r >> 8) & (F_S | F_5 | F_3)) | (r == 0 ? F_Z : 0);
    if (res > 0xFFFF) f |= F_C;
    if (((a ^ b ^ r) & 0x1000)) f |= F_H;
    if ((~(a ^ b) & (a ^ r) & 0x8000)) f |= F_PV;
    z->f = f;
    return r;
}

static inline uint16_t alu_sbc16(Z80 *z, uint16_t a, uint16_t b) {
    int c = (z->f & F_C) ? 1 : 0;
    int res = (int)a - (int)b - c;
    uint16_t r = (uint16_t)res;
    uint8_t f = ((r >> 8) & (F_S | F_5 | F_3)) | (r == 0 ? F_Z : 0) | F_N;
    if (res < 0) f |= F_C;
    if (((a ^ b ^ r) & 0x1000)) f |= F_H;
    if (((a ^ b) & (a ^ r) & 0x8000)) f |= F_PV;
    z->f = f;
    return r;
}

static inline void alu_op(Z80 *z, int op, uint8_t v) {
    switch (op) {
        case 0: z->a = alu_add(z, z->a, v, 0); break;
        case 1: z->a = alu_add(z, z->a, v, (z->f & F_C) ? 1 : 0); break;
        case 2: z->a = alu_sub(z, z->a, v, 0); break;
        case 3: z->a = alu_sub(z, z->a, v, (z->f & F_C) ? 1 : 0); break;
        case 4: z->a &= v; z->f = szp_tbl[z->a] | F_H; break;
        case 5: z->a ^= v; z->f = szp_tbl[z->a]; break;
        case 6: z->a |= v; z->f = szp_tbl[z->a]; break;
        case 7: alu_cp(z, z->a, v); break;
    }
}

static inline bool cond(Z80 *z, int cc) {
    switch (cc) {
        case 0: return !(z->f & F_Z);
        case 1: return  (z->f & F_Z) != 0;
        case 2: return !(z->f & F_C);
        case 3: return  (z->f & F_C) != 0;
        case 4: return !(z->f & F_PV);
        case 5: return  (z->f & F_PV) != 0;
        case 6: return !(z->f & F_S);
        case 7: return  (z->f & F_S) != 0;
    }
    return false;
}

static uint8_t cb_shift(Z80 *z, int op, uint8_t v) {
    uint8_t c_in = (z->f & F_C) ? 1 : 0;
    uint8_t c_out = 0;
    switch (op) {
        case 0: c_out = v >> 7; v = (v << 1) | c_out; break;                // RLC
        case 1: c_out = v & 1;  v = (v >> 1) | (c_out << 7); break;         // RRC
        case 2: c_out = v >> 7; v = (v << 1) | c_in; break;                 // RL
        case 3: c_out = v & 1;  v = (v >> 1) | (c_in << 7); break;          // RR
        case 4: c_out = v >> 7; v = (v << 1); break;                        // SLA
        case 5: c_out = v & 1;  v = (v >> 1) | (v & 0x80); break;           // SRA
        case 6: c_out = v >> 7; v = (v << 1) | 1; break;                    // SLL
        case 7: c_out = v & 1;  v = (v >> 1); break;                        // SRL
    }
    z->f = szp_tbl[v] | (c_out ? F_C : 0);
    return v;
}

static uint8_t get_r8(Z80 *z, int r, uint16_t hl_addr) {
    switch (r) {
        case 0: return z->b; case 1: return z->c;
        case 2: return z->d; case 3: return z->e;
        case 4: return z->h; case 5: return z->l;
        case 6: return rb(z, hl_addr);
        case 7: return z->a;
    }
    return 0;
}

static void set_r8(Z80 *z, int r, uint8_t v, uint16_t hl_addr) {
    switch (r) {
        case 0: z->b = v; break; case 1: z->c = v; break;
        case 2: z->d = v; break; case 3: z->e = v; break;
        case 4: z->h = v; break; case 5: z->l = v; break;
        case 6: wb(z, hl_addr, v); break;
        case 7: z->a = v; break;
    }
}

static int exec_cb(Z80 *z, int idx_mode, uint16_t idx_addr) {
    uint8_t op = fetch(z);
    if (!idx_mode) inc_r(z);
    int r = op & 7;
    int bit = (op >> 3) & 7;
    int grp = op >> 6;
    uint16_t addr = idx_mode ? idx_addr : get_hl(z);
    uint8_t v = idx_mode ? rb(z, addr) : get_r8(z, r, addr);

    if (grp == 0) {
        v = cb_shift(z, bit, v);
        if (idx_mode) { wb(z, addr, v); if (r != 6) set_r8(z, r, v, addr); }
        else set_r8(z, r, v, addr);
        return (r == 6 || idx_mode) ? 15 : 8;
    } else if (grp == 1) {
        uint8_t mask = (uint8_t)(1 << bit);
        uint8_t res = v & mask;
        uint8_t f = (z->f & F_C) | F_H;
        if (res == 0) f |= F_Z | F_PV;
        if (bit == 7 && res) f |= F_S;
        if (!idx_mode && r != 6) f |= (v & (F_5 | F_3));
        z->f = f;
        return (r == 6 || idx_mode) ? 12 : 8;
    } else if (grp == 2) {
        v &= ~(1 << bit);
        if (idx_mode) { wb(z, addr, v); if (r != 6) set_r8(z, r, v, addr); }
        else set_r8(z, r, v, addr);
        return (r == 6 || idx_mode) ? 15 : 8;
    } else {
        v |= (1 << bit);
        if (idx_mode) { wb(z, addr, v); if (r != 6) set_r8(z, r, v, addr); }
        else set_r8(z, r, v, addr);
        return (r == 6 || idx_mode) ? 15 : 8;
    }
}

static int exec_ed(Z80 *z) {
    uint8_t op = fetch(z);
    inc_r(z);
    switch (op) {
        case 0x40: case 0x48: case 0x50: case 0x58:
        case 0x60: case 0x68: case 0x70: case 0x78: {
            uint8_t v = z->io_in(z->ctx, get_bc(z));
            int r = (op >> 3) & 7;
            if (r != 6) set_r8(z, r, v, 0);
            z->f = (z->f & F_C) | szp_tbl[v];
            return 12;
        }
        case 0x41: case 0x49: case 0x51: case 0x59:
        case 0x61: case 0x69: case 0x71: case 0x79: {
            int r = (op >> 3) & 7;
            uint8_t v = (r == 6) ? 0 : get_r8(z, r, 0);
            z->io_out(z->ctx, get_bc(z), v);
            return 12;
        }
        case 0x42: set_hl(z, alu_sbc16(z, get_hl(z), get_bc(z))); return 15;
        case 0x52: set_hl(z, alu_sbc16(z, get_hl(z), get_de(z))); return 15;
        case 0x62: set_hl(z, alu_sbc16(z, get_hl(z), get_hl(z))); return 15;
        case 0x72: set_hl(z, alu_sbc16(z, get_hl(z), z->sp)); return 15;
        case 0x4A: set_hl(z, alu_adc16(z, get_hl(z), get_bc(z))); return 15;
        case 0x5A: set_hl(z, alu_adc16(z, get_hl(z), get_de(z))); return 15;
        case 0x6A: set_hl(z, alu_adc16(z, get_hl(z), get_hl(z))); return 15;
        case 0x7A: set_hl(z, alu_adc16(z, get_hl(z), z->sp)); return 15;

        case 0x43: ww(z, fetch16(z), get_bc(z)); return 20;
        case 0x53: ww(z, fetch16(z), get_de(z)); return 20;
        case 0x63: ww(z, fetch16(z), get_hl(z)); return 20;
        case 0x73: ww(z, fetch16(z), z->sp); return 20;
        case 0x4B: set_bc(z, rw(z, fetch16(z))); return 20;
        case 0x5B: set_de(z, rw(z, fetch16(z))); return 20;
        case 0x6B: set_hl(z, rw(z, fetch16(z))); return 20;
        case 0x7B: z->sp = rw(z, fetch16(z)); return 20;

        case 0x44: case 0x4C: case 0x54: case 0x5C:
        case 0x64: case 0x6C: case 0x74: case 0x7C:
            z->a = alu_sub(z, 0, z->a, 0); return 8;

        case 0x45: case 0x55: case 0x5D: case 0x65: case 0x6D: case 0x75: case 0x7D:
            z->iff1 = z->iff2; z->pc = pop16(z); return 14;
        case 0x4D:
            z->iff1 = z->iff2; z->pc = pop16(z); return 14;

        case 0x46: case 0x4E: case 0x66: case 0x6E: z->im = 0; return 8;
        case 0x56: case 0x76: z->im = 1; return 8;
        case 0x5E: case 0x7E: z->im = 2; return 8;

        case 0x47: z->i = z->a; return 9;
        case 0x4F: z->r = z->a; return 9;
        case 0x57: z->a = z->i; z->f = (z->f & F_C) | sz_flags(z->a) | (z->iff2 ? F_PV : 0); return 9;
        case 0x5F: z->a = z->r; z->f = (z->f & F_C) | sz_flags(z->a) | (z->iff2 ? F_PV : 0); return 9;

        case 0x67: { // RRD
            uint16_t hl = get_hl(z);
            uint8_t v = rb(z, hl);
            wb(z, hl, (uint8_t)((z->a << 4) | (v >> 4)));
            z->a = (z->a & 0xF0) | (v & 0x0F);
            z->f = (z->f & F_C) | szp_tbl[z->a];
            return 18;
        }
        case 0x6F: { // RLD
            uint16_t hl = get_hl(z);
            uint8_t v = rb(z, hl);
            wb(z, hl, (uint8_t)((v << 4) | (z->a & 0x0F)));
            z->a = (z->a & 0xF0) | (v >> 4);
            z->f = (z->f & F_C) | szp_tbl[z->a];
            return 18;
        }

        case 0xA0: case 0xA8: case 0xB0: case 0xB8: { // LDI, LDD, LDIR, LDDR
            int step = (op & 8) ? -1 : 1;
            uint16_t hl = get_hl(z), de = get_de(z), bc = get_bc(z);
            uint8_t v = rb(z, hl);
            wb(z, de, v);
            set_hl(z, hl + step);
            set_de(z, de + step);
            bc--;
            set_bc(z, bc);
            uint8_t n = v + z->a;
            z->f = (z->f & (F_S | F_Z | F_C)) | (bc ? F_PV : 0) | (n & F_3) | ((n & 2) ? F_5 : 0);
            if ((op & 0x10) && bc != 0) { z->pc -= 2; return 21; }
            return 16;
        }
        case 0xA1: case 0xA9: case 0xB1: case 0xB9: { // CPI, CPD, CPIR, CPDR
            int step = (op & 8) ? -1 : 1;
            uint16_t hl = get_hl(z), bc = get_bc(z);
            uint8_t v = rb(z, hl);
            uint8_t r = z->a - v;
            set_hl(z, hl + step);
            bc--;
            set_bc(z, bc);
            uint8_t hf = ((z->a ^ v ^ r) & 0x10) ? F_H : 0;
            uint8_t n = r - (hf ? 1 : 0);
            z->f = (z->f & F_C) | F_N | hf | (r & F_S) | (r == 0 ? F_Z : 0) | (bc ? F_PV : 0) | (n & F_3) | ((n & 2) ? F_5 : 0);
            if ((op & 0x10) && bc != 0 && r != 0) { z->pc -= 2; return 21; }
            return 16;
        }
        case 0xA2: case 0xAA: case 0xB2: case 0xBA: { // INI, IND, INIR, INDR
            int step = (op & 8) ? -1 : 1;
            uint8_t v = z->io_in(z->ctx, get_bc(z));
            wb(z, get_hl(z), v);
            z->b--;
            set_hl(z, get_hl(z) + step);
            z->f = sz_flags(z->b) | F_N;
            if ((op & 0x10) && z->b != 0) { z->pc -= 2; return 21; }
            return 16;
        }
        case 0xA3: case 0xAB: case 0xB3: case 0xBB: { // OUTI, OUTD, OTIR, OTDR
            int step = (op & 8) ? -1 : 1;
            uint8_t v = rb(z, get_hl(z));
            z->b--;
            z->io_out(z->ctx, get_bc(z), v);
            set_hl(z, get_hl(z) + step);
            z->f = sz_flags(z->b) | F_N;
            if ((op & 0x10) && z->b != 0) { z->pc -= 2; return 21; }
            return 16;
        }
        default:
            return 8;
    }
}

static int exec_main(Z80 *z, int idx_mode) {
    uint8_t op = fetch(z);
    inc_r(z);

    if (op == 0xDD) return exec_main(z, 1) + 4;
    if (op == 0xFD) return exec_main(z, 2) + 4;
    if (op == 0xED) return exec_ed(z);
    if (op == 0xCB) {
        if (idx_mode) {
            int8_t d = (int8_t)fetch(z);
            uint16_t base = (idx_mode == 1) ? z->ix : z->iy;
            return exec_cb(z, idx_mode, (uint16_t)(base + d));
        }
        return exec_cb(z, 0, 0);
    }

    uint16_t *idx_reg = (idx_mode == 1) ? &z->ix : (idx_mode == 2 ? &z->iy : NULL);
    uint8_t *reg_h = (idx_mode == 1) ? ((uint8_t *)&z->ix + 1) : (idx_mode == 2 ? ((uint8_t *)&z->iy + 1) : &z->h);
    uint8_t *reg_l = (idx_mode == 1) ? ((uint8_t *)&z->ix)     : (idx_mode == 2 ? ((uint8_t *)&z->iy)     : &z->l);
    #define GET_IXY() (idx_reg ? *idx_reg : get_hl(z))
    #define SET_IXY(val) do { if (idx_reg) *idx_reg = (val); else set_hl(z, (val)); } while(0)

    // Helper for (HL) / (IX+d) / (IY+d)
    #define GET_M_ADDR() (idx_reg ? (uint16_t)(*idx_reg + (int8_t)fetch(z)) : get_hl(z))

    // LD r, r' (0x40..0x7F)
    if (op >= 0x40 && op <= 0x7F) {
        if (op == 0x76) { z->halted = true; return 4; }
        int dst = (op >> 3) & 7;
        int src = op & 7;
        if (idx_reg && (dst == 6 || src == 6)) {
            uint16_t addr = GET_M_ADDR();
            uint8_t v = get_r8(z, src, addr);
            set_r8(z, dst, v, addr);
            return 19;
        }
        uint8_t v;
        if (src == 4) v = *reg_h;
        else if (src == 5) v = *reg_l;
        else v = get_r8(z, src, get_hl(z));
        if (dst == 4) *reg_h = v;
        else if (dst == 5) *reg_l = v;
        else set_r8(z, dst, v, get_hl(z));
        return (dst == 6 || src == 6) ? 7 : 4;
    }

    // ALU A, r (0x80..0xBF)
    if (op >= 0x80 && op <= 0xBF) {
        int aop = (op >> 3) & 7;
        int src = op & 7;
        uint8_t v;
        if (src == 6) v = rb(z, GET_M_ADDR());
        else if (src == 4) v = *reg_h;
        else if (src == 5) v = *reg_l;
        else v = get_r8(z, src, 0);
        alu_op(z, aop, v);
        return (src == 6) ? (idx_reg ? 19 : 7) : 4;
    }

    switch (op) {
        case 0x00: return 4; // NOP
        case 0x01: set_bc(z, fetch16(z)); return 10;
        case 0x11: set_de(z, fetch16(z)); return 10;
        case 0x21: SET_IXY(fetch16(z)); return 10;
        case 0x31: z->sp = fetch16(z); return 10;

        case 0x02: wb(z, get_bc(z), z->a); return 7;
        case 0x12: wb(z, get_de(z), z->a); return 7;
        case 0x22: ww(z, fetch16(z), GET_IXY()); return 16;
        case 0x32: wb(z, fetch16(z), z->a); return 13;

        case 0x0A: z->a = rb(z, get_bc(z)); return 7;
        case 0x1A: z->a = rb(z, get_de(z)); return 7;
        case 0x2A: SET_IXY(rw(z, fetch16(z))); return 16;
        case 0x3A: z->a = rb(z, fetch16(z)); return 13;

        case 0x03: set_bc(z, get_bc(z) + 1); return 6;
        case 0x13: set_de(z, get_de(z) + 1); return 6;
        case 0x23: SET_IXY(GET_IXY() + 1); return 6;
        case 0x33: z->sp++; return 6;

        case 0x0B: set_bc(z, get_bc(z) - 1); return 6;
        case 0x1B: set_de(z, get_de(z) - 1); return 6;
        case 0x2B: SET_IXY(GET_IXY() - 1); return 6;
        case 0x3B: z->sp--; return 6;

        case 0x09: SET_IXY(alu_add16(z, GET_IXY(), get_bc(z))); return 11;
        case 0x19: SET_IXY(alu_add16(z, GET_IXY(), get_de(z))); return 11;
        case 0x29: SET_IXY(alu_add16(z, GET_IXY(), GET_IXY())); return 11;
        case 0x39: SET_IXY(alu_add16(z, GET_IXY(), z->sp)); return 11;

        case 0x04: z->b = alu_inc(z, z->b); return 4;
        case 0x0C: z->c = alu_inc(z, z->c); return 4;
        case 0x14: z->d = alu_inc(z, z->d); return 4;
        case 0x1C: z->e = alu_inc(z, z->e); return 4;
        case 0x24: *reg_h = alu_inc(z, *reg_h); return 4;
        case 0x2C: *reg_l = alu_inc(z, *reg_l); return 4;
        case 0x34: { uint16_t a = GET_M_ADDR(); wb(z, a, alu_inc(z, rb(z, a))); return 11; }
        case 0x3C: z->a = alu_inc(z, z->a); return 4;

        case 0x05: z->b = alu_dec(z, z->b); return 4;
        case 0x0D: z->c = alu_dec(z, z->c); return 4;
        case 0x15: z->d = alu_dec(z, z->d); return 4;
        case 0x1D: z->e = alu_dec(z, z->e); return 4;
        case 0x25: *reg_h = alu_dec(z, *reg_h); return 4;
        case 0x2D: *reg_l = alu_dec(z, *reg_l); return 4;
        case 0x35: { uint16_t a = GET_M_ADDR(); wb(z, a, alu_dec(z, rb(z, a))); return 11; }
        case 0x3D: z->a = alu_dec(z, z->a); return 4;

        case 0x06: z->b = fetch(z); return 7;
        case 0x0E: z->c = fetch(z); return 7;
        case 0x16: z->d = fetch(z); return 7;
        case 0x1E: z->e = fetch(z); return 7;
        case 0x26: *reg_h = fetch(z); return 7;
        case 0x2E: *reg_l = fetch(z); return 7;
        case 0x36: { uint16_t a = GET_M_ADDR(); uint8_t v = fetch(z); wb(z, a, v); return 10; }
        case 0x3E: z->a = fetch(z); return 7;

        case 0x07: { uint8_t c = z->a >> 7; z->a = (z->a << 1) | c; z->f = (z->f & (F_S|F_Z|F_PV)) | (z->a & (F_5|F_3)) | c; return 4; }
        case 0x0F: { uint8_t c = z->a & 1; z->a = (z->a >> 1) | (c << 7); z->f = (z->f & (F_S|F_Z|F_PV)) | (z->a & (F_5|F_3)) | c; return 4; }
        case 0x17: { uint8_t c = z->a >> 7; z->a = (z->a << 1) | (z->f & F_C); z->f = (z->f & (F_S|F_Z|F_PV)) | (z->a & (F_5|F_3)) | c; return 4; }
        case 0x1F: { uint8_t c = z->a & 1; z->a = (z->a >> 1) | ((z->f & F_C) << 7); z->f = (z->f & (F_S|F_Z|F_PV)) | (z->a & (F_5|F_3)) | c; return 4; }

        case 0x08: { uint8_t t = z->a; z->a = z->a2; z->a2 = t; t = z->f; z->f = z->f2; z->f2 = t; return 4; }
        case 0x10: { int8_t d = (int8_t)fetch(z); if (--z->b) { z->pc += d; return 13; } return 8; }
        case 0x18: { int8_t d = (int8_t)fetch(z); z->pc += d; return 12; }
        case 0x20: case 0x28: case 0x30: case 0x38: {
            int8_t d = (int8_t)fetch(z);
            if (cond(z, (op >> 3) & 3)) { z->pc += d; return 12; }
            return 7;
        }
        case 0x27: { // DAA
            uint8_t corr = 0;
            uint8_t c = (z->f & F_C) ? F_C : 0;
            if ((z->f & F_H) || (z->a & 0x0F) > 9) corr |= 0x06;
            if (c || z->a > 0x99) { corr |= 0x60; c = F_C; }
            uint8_t old_a = z->a;
            if (z->f & F_N) z->a -= corr; else z->a += corr;
            z->f = szp_tbl[z->a] | c | (z->f & F_N) | ((old_a ^ z->a) & F_H);
            return 4;
        }
        case 0x2F: z->a = ~z->a; z->f = (z->f & (F_S|F_Z|F_PV|F_C)) | F_H | F_N | (z->a & (F_5|F_3)); return 4;
        case 0x37: z->f = (z->f & (F_S|F_Z|F_PV)) | F_C | (z->a & (F_5|F_3)); return 4;
        case 0x3F: z->f = (z->f & (F_S|F_Z|F_PV)) | ((z->f & F_C) ? F_H : F_C) | (z->a & (F_5|F_3)); return 4;

        case 0xC0: case 0xC8: case 0xD0: case 0xD8:
        case 0xE0: case 0xE8: case 0xF0: case 0xF8:
            if (cond(z, (op >> 3) & 7)) { z->pc = pop16(z); return 11; }
            return 5;
        case 0xC9: z->pc = pop16(z); return 10;

        case 0xC1: set_bc(z, pop16(z)); return 10;
        case 0xD1: set_de(z, pop16(z)); return 10;
        case 0xE1: SET_IXY(pop16(z)); return 10;
        case 0xF1: set_af(z, pop16(z)); return 10;

        case 0xC5: push16(z, get_bc(z)); return 11;
        case 0xD5: push16(z, get_de(z)); return 11;
        case 0xE5: push16(z, GET_IXY()); return 11;
        case 0xF5: push16(z, get_af(z)); return 11;

        case 0xC2: case 0xCA: case 0xD2: case 0xDA:
        case 0xE2: case 0xEA: case 0xF2: case 0xFA: {
            uint16_t a = fetch16(z);
            if (cond(z, (op >> 3) & 7)) z->pc = a;
            return 10;
        }
        case 0xC3: z->pc = fetch16(z); return 10;
        case 0xE9: z->pc = GET_IXY(); return 4;

        case 0xC4: case 0xCC: case 0xD4: case 0xDC:
        case 0xE4: case 0xEC: case 0xF4: case 0xFC: {
            uint16_t a = fetch16(z);
            if (cond(z, (op >> 3) & 7)) { push16(z, z->pc); z->pc = a; return 17; }
            return 10;
        }
        case 0xCD: { uint16_t a = fetch16(z); push16(z, z->pc); z->pc = a; return 17; }

        case 0xC6: case 0xCE: case 0xD6: case 0xDE:
        case 0xE6: case 0xEE: case 0xF6: case 0xFE:
            alu_op(z, (op >> 3) & 7, fetch(z)); return 7;

        case 0xC7: case 0xCF: case 0xD7: case 0xDF:
        case 0xE7: case 0xEF: case 0xF7: case 0xFF:
            push16(z, z->pc); z->pc = op & 0x38; return 11;

        case 0xD3: { uint8_t p = fetch(z); z->io_out(z->ctx, ((uint16_t)z->a << 8) | p, z->a); return 11; }
        case 0xDB: { uint8_t p = fetch(z); z->a = z->io_in(z->ctx, ((uint16_t)z->a << 8) | p); return 11; }

        case 0xD9: {
            uint8_t t;
            t=z->b; z->b=z->b2; z->b2=t; t=z->c; z->c=z->c2; z->c2=t;
            t=z->d; z->d=z->d2; z->d2=t; t=z->e; z->e=z->e2; z->e2=t;
            t=z->h; z->h=z->h2; z->h2=t; t=z->l; z->l=z->l2; z->l2=t;
            return 4;
        }
        case 0xE3: {
            uint16_t v = rw(z, z->sp);
            ww(z, z->sp, GET_IXY());
            SET_IXY(v);
            return 19;
        }
        case 0xEB: {
            uint16_t d = get_de(z); set_de(z, get_hl(z)); set_hl(z, d);
            return 4;
        }
        case 0xF3: z->iff1 = z->iff2 = 0; return 4;
        case 0xFB: z->iff1 = z->iff2 = 1; z->ei_delay = true; return 4;
        case 0xF9: z->sp = GET_IXY(); return 6;
    }
    return 4;
}

int z80_step(Z80 *z) {
    if (z->nmi_pending) {
        z->nmi_pending = false;
        z->halted = false;
        z->iff2 = z->iff1;
        z->iff1 = 0;
        push16(z, z->pc);
        z->pc = 0x0066;
        return 11;
    }
    if (z->irq_pending && z->iff1 && !z->ei_delay) {
        z->irq_pending = false;
        z->halted = false;
        z->iff1 = z->iff2 = 0;
        if (z->im == 2) {
            push16(z, z->pc);
            uint16_t vec_addr = ((uint16_t)z->i << 8) | z->irq_vec;
            z->pc = rw(z, vec_addr);
            return 19;
        } else {
            // IM 0 / IM 1: RST 38h (standard for Z80 arcade boards)
            push16(z, z->pc);
            z->pc = 0x0038;
            return 13;
        }
    }
    bool was_ei = z->ei_delay;
    z->ei_delay = false;
    if (z->halted) {
        inc_r(z);
        return 4;
    }
    int cyc = exec_main(z, 0);
    if (was_ei && z->ei_delay) { /* kept */ }
    return cyc;
}
