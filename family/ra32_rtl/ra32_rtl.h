/* SPDX-License-Identifier: Apache-2.0
 *
 * RA32-rtl (v0.9.0-rc) — Zero-DSP, Zero-BRAM FPGA/ASIC 2D Random-Access PRNG
 * 0-DSP, 0-BRAM FPGA/ASIC core: 5-round SPN coordinate initializer + 64-bit odd-Weyl + 31-AND datapath.
 */

#ifndef RA32_RTL_H
#define RA32_RTL_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RA32_RTL_VERSION_STR "0.9.0-rc"

static inline uint32_t ra32_rtl_rot32(uint32_t n, uint32_t s) {
    uint32_t r = s & 31u;
    return (n << r) | (n >> ((-r) & 31u));
}

static inline uint64_t ra32_rtl_spn64_eval(uint32_t key, uint32_t addr) {
    static const uint8_t sbox4[16] = {
        0xCu, 0x5u, 0x6u, 0xBu, 0x9u, 0x0u, 0xAu, 0xDu,
        0x3u, 0xEu, 0xFu, 0x8u, 0x4u, 0x7u, 0x1u, 0x2u
    };
    static const uint64_t rc64[6] = {
        0x9E3779B97F4A7C15ULL, 0xBF58476D1CE4E5B9ULL, 0x94D049BB133111EBULL,
        0xD1B54A32D192ED03ULL, 0x243F6A8885A308D3ULL, 0x13198A2E03707344ULL
    };
    uint64_t st = (((uint64_t)addr << 32) | (uint64_t)key) ^ rc64[0];
    for (int r = 0; r < 5; ++r) {
        uint64_t sb = 0ULL;
        for (int i = 0; i < 16; ++i) {
            uint64_t nib = (uint64_t)sbox4[(st >> (4 * i)) & 0xFULL];
            sb |= (nib << (4 * i));
        }
        uint64_t wp = 0ULL;
        for (int i = 0; i < 64; ++i) {
            uint64_t bit = (sb >> ((17 * i + 5) & 63)) & 1ULL;
            wp |= (bit << i);
        }
        uint32_t lo  = (uint32_t)wp;
        uint32_t hi  = (uint32_t)(wp >> 32);
        uint32_t lo1 = lo ^ ra32_rtl_rot32(lo, 11u) ^ ra32_rtl_rot32(lo, 22u);
        uint32_t hi1 = hi ^ ra32_rtl_rot32(hi,  7u) ^ ra32_rtl_rot32(hi, 19u);
        uint32_t lo2 = lo1 ^ ra32_rtl_rot32(hi1,  5u);
        uint32_t hi2 = hi1 ^ ra32_rtl_rot32(lo2, 13u);
        st = (((uint64_t)hi2 << 32) | (uint64_t)lo2) ^ rc64[r + 1];
    }
    return st;
}

typedef struct {
    uint32_t s_rtl;
    uint32_t m0;
    uint32_t cons;
    uint64_t wc64;
    uint64_t sc64;
    uint32_t step_l2;
} ra32_rtl_t;

static inline void ra32_rtl_init(ra32_rtl_t *st, uint32_t key, uint32_t addr) {
    uint64_t h0    = ra32_rtl_spn64_eval(key, addr);
    uint32_t k_rtl = (uint32_t)h0;
    st->s_rtl   = ((uint32_t)(h0 >> 32)) | 1u;
    st->m0      = ra32_rtl_rot32(st->s_rtl, 7u) ^ k_rtl;
    st->cons    = k_rtl;
    st->wc64    = ((uint64_t)(k_rtl ^ 0x9e3779b9u) << 32) | (uint64_t)st->s_rtl;
    st->sc64    = ((uint64_t)(ra32_rtl_rot32(k_rtl, 17u) ^ 0x85ebca6bu) << 32) | (uint64_t)st->s_rtl;
    st->step_l2 = st->s_rtl << 1;
}

static inline void ra32_rtl_init_seed64(ra32_rtl_t *st, uint64_t seed) {
    uint32_t key  = ((uint32_t)seed) ^ 0xdeadbeefu;
    uint32_t addr = ((uint32_t)(seed >> 32)) ^ 0x01234567u;
    ra32_rtl_init(st, key, addr);
}

static inline uint32_t ra32_rtl_next_u32(ra32_rtl_t *st) {
    uint32_t s  = st->cons << 1;
    uint32_t a  = st->m0 ^ s;
    s           = st->cons + a;
    uint32_t wl = (uint32_t)st->wc64 ^ ra32_rtl_rot32((uint32_t)(st->wc64 >> 32), 11u);
    uint32_t b  = s ^ st->m0;
    uint32_t u  = a ^ (a >> 13);
    uint32_t c0 = ra32_rtl_rot32(u, 11u) ^ b;
    uint32_t c  = c0 ^ (c0 >> 17);
    uint32_t li = ra32_rtl_rot32((wl + st->s_rtl) ^ st->cons, 13u);
    uint32_t l0 = wl + st->step_l2;
    st->wc64 += st->sc64;
    st->m0   += li + l0;
    st->cons ^= (c + s + l0);
    return c;
}

static inline uint64_t ra32_rtl_next_u64(ra32_rtl_t *st) {
    uint64_t lo = (uint64_t)ra32_rtl_next_u32(st);
    uint64_t hi = (uint64_t)ra32_rtl_next_u32(st);
    return (hi << 32) | lo;
}

static inline double ra32_rtl_next_double(ra32_rtl_t *st) {
    return (double)(ra32_rtl_next_u64(st) >> 11) * (1.0 / 9007199254740992.0);
}

/* Golden KAT self-test (seed64 = 0 -> key=0xdeadbeef, addr=0x01234567, Verilog-verified). */
static inline int ra32_rtl_self_test(void) {
    static const uint32_t expected[8] = {
        0x6c20749eu, 0xb5531998u, 0x5d7c888bu, 0x9847a5edu,
        0xff60c578u, 0x79a0d383u, 0xabf0ac3bu, 0x52b01bc6u
    };
    ra32_rtl_t st;
    ra32_rtl_init_seed64(&st, 0ULL);
    for (int i = 0; i < 8; ++i) {
        if (ra32_rtl_next_u32(&st) != expected[i]) return i + 1;
    }
    return 0;
}

#ifdef __cplusplus
}
#endif

#ifdef RA_LEGACY_ALIASES
typedef ra32_rtl_t ra_rtl_t;
#define ra_rtl_init        ra32_rtl_init
#define ra_rtl_init_seed64 ra32_rtl_init_seed64
#define ra_rtl_next_u32    ra32_rtl_next_u32
#define ra_rtl_next_u64    ra32_rtl_next_u64
#define ra_rtl_next_double ra32_rtl_next_double
#define ra_rtl_self_test   ra32_rtl_self_test
#endif

#endif /* RA32_RTL_H */
