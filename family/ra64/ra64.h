/* SPDX-License-Identifier: Apache-2.0
 *
 * RA64 (C6_L2_R9_64) — Standalone Zero-Dependency C99 Reference Header (v0.9.0-rc)
 * Native 64-bit addressable 2D (key, addr) PRNG with lazy OTF N=4 slot init.
 *
 * Note (v0.9.0-rc): Preserves bit-exact parity with the 2026-12-24 VPS statistical
 * evaluation binary. See family/ra64/README.md for the gjrand slicerda diagnostic.
 */

#ifndef RA64_H
#define RA64_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RA64_VERSION_STR "0.9.0-rc"

static inline uint64_t ra64_rotl64(uint64_t x, int r) {
    return (x << r) | (x >> (64 - r));
}

static inline uint64_t ra64_nasam64(uint64_t x) {
    x ^= ra64_rotl64(x, 25) ^ ra64_rotl64(x, 47);
    x *= 0x9E6C63D0676A9A9BULL;
    x ^= (x >> 23) ^ (x >> 51);
    x *= 0x9E6D62D06F6A9A9BULL;
    x ^= (x >> 23) ^ (x >> 51);
    return x;
}

static inline uint64_t ra64_splitmix64(uint64_t x) {
    uint64_t z = x + 0x9E3779B97F4A7C15ULL;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

typedef struct {
    uint64_t s;
    uint64_t step_l;
    uint64_t base_h;
    uint64_t t;
    uint64_t M[4];
    uint64_t L[4];
} ra64_t;

static inline void ra64_init_from_h(ra64_t *st, uint64_t h) {
    st->base_h = h;
    st->s      = h ^ 0x243F6A8885A308D3ULL;
    st->step_l = (h ^ 0x9E3779B97F4A7C15ULL) | 1ULL;
    st->t      = 0ULL;
}

static inline void ra64_init_seed64(ra64_t *st, uint64_t seed) {
    ra64_init_from_h(st, ra64_nasam64(seed ^ 0xCAFEBABEULL));
}

static inline void ra64_init_2d(ra64_t *st, uint64_t key, uint64_t addr) {
    uint64_t h = ra64_nasam64(
        key ^ ra64_rotl64(addr, 32) ^ (addr * 0xBF58476D1CE4E5B9ULL));
    ra64_init_from_h(st, h);
}

/* Direct K=1 draw bit-exact with first output of ra64_init_2d(st, key, addr). */
static inline uint64_t ra64_eval_2d_k1(uint64_t key, uint64_t addr) {
    uint64_t h = ra64_nasam64(
        key ^ ra64_rotl64(addr, 32) ^ (addr * 0xBF58476D1CE4E5B9ULL));
    uint64_t s = h ^ 0x243F6A8885A308D3ULL;
    uint64_t a = h ^ s;
    uint64_t s_next = 0x94D049BB133111EBULL + a;
    uint64_t b = s_next ^ h;
    uint64_t u = a ^ (a >> 26);
    uint64_t c = ra64_rotl64(u, 21) ^ b;
    return c ^ (c >> 31);
}

static inline uint64_t ra64_next_u64(ra64_t *st) {
    uint64_t t = st->t++;
    uint32_t i = (uint32_t)(t & 3ULL);
    uint64_t mv;
    /* Lazy OTF materialization for t < 4 avoids unused SplitMix64 work at K=1..3. */
    if (t < 4ULL) {
        mv = (i == 0u) ? st->base_h
                       : ra64_splitmix64(st->base_h + (uint64_t)i * 0x9E3779B97F4A7C15ULL);
        uint64_t lv = ra64_rotl64(mv, 29) + st->step_l;
        st->M[i] = ra64_rotl64(mv, 37) + lv;
        st->L[i] = lv + st->step_l;
    } else {
        mv = st->M[i];
        uint64_t lv = st->L[i];
        st->M[i] = ra64_rotl64(mv, 37) + lv;
        st->L[i] = lv + st->step_l;
    }
    uint64_t a = mv ^ st->s;
    uint64_t s_next = 0x94D049BB133111EBULL + a;
    st->s = s_next;
    uint64_t b = s_next ^ mv;
    uint64_t u = a ^ (a >> 26);
    uint64_t c = ra64_rotl64(u, 21) ^ b;
    return c ^ (c >> 31);
}

static inline double ra64_next_double(ra64_t *st) {
    return (double)(ra64_next_u64(st) >> 11) * (1.0 / 9007199254740992.0);
}

/* Golden KAT self-test (seed64 = 0, first 8 u64 outputs). Returns 0 on pass. */
static inline int ra64_self_test(void) {
    static const uint64_t expected[8] = {
        0x27d6b8e6f45ddd8fULL, 0xda29104d1ee56ac1ULL,
        0x100447e1124659d8ULL, 0x95599f646b32e0e3ULL,
        0xf8947f90eac43397ULL, 0xe2106c431fb20f61ULL,
        0x5f5c135fcd6d3a1cULL, 0x58a73476b4eee437ULL
    };
    ra64_t st;
    ra64_init_seed64(&st, 0ULL);
    for (int i = 0; i < 8; ++i) {
        if (ra64_next_u64(&st) != expected[i]) return i + 1;
    }
    return 0;
}

#ifdef __cplusplus
}
#endif

#endif /* RA64_H */
