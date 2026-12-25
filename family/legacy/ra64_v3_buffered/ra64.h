/* SPDX-License-Identifier: Apache-2.0
 *
 * RA64 (C6_L2_R9_64) — Standalone Zero-Dependency C99 Reference Header (v0.9.1-rc)
 * Native 64-bit addressable 2D (key, addr) PRNG with lazy OTF N=4 closed-loop state.
 */

#ifndef RA64_H
#define RA64_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RA64_VERSION_STR "0.9.1-rc"

#if defined(__GNUC__) || defined(__clang__)
#define RA64_INLINE static inline __attribute__((always_inline))
#define RA64_UNLIKELY(x) __builtin_expect(!!(x), 0)
#else
#define RA64_INLINE static inline
#define RA64_UNLIKELY(x) (x)
#endif

RA64_INLINE uint64_t ra64_rotl64(uint64_t x, int r) {
    return (x << r) | (x >> (64 - r));
}

RA64_INLINE uint64_t ra64_nasam64(uint64_t x) {
    x ^= ra64_rotl64(x, 25) ^ ra64_rotl64(x, 47);
    x *= 0x9E6C63D0676A9A9BULL;
    x ^= (x >> 23) ^ (x >> 51);
    x *= 0x9E6D62D06F6A9A9BULL;
    x ^= (x >> 23) ^ (x >> 51);
    return x;
}

RA64_INLINE uint64_t ra64_splitmix64(uint64_t x) {
    uint64_t z = x + 0x9E3779B97F4A7C15ULL;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

typedef struct {
    uint64_t s;
    uint64_t cons;
    uint64_t step_l;
    uint64_t base_h;
    uint64_t t;
    uint64_t M[4];
    uint64_t L[4];
} ra64_t;

RA64_INLINE void ra64_init_from_h(ra64_t *st, uint64_t h) {
    st->base_h = h;
    st->s      = ra64_rotl64(h, 19) ^ 0x243F6A8885A308D3ULL;
    st->cons   = (h ^ 0x94D049BB133111EBULL) | 1ULL;
    st->step_l = (h ^ 0x9E3779B97F4A7C15ULL) | 1ULL;
    st->t      = 0ULL;
}

RA64_INLINE void ra64_init_seed64(ra64_t *st, uint64_t seed) {
    ra64_init_from_h(st, ra64_nasam64(seed ^ 0xCAFEBABEULL));
}

RA64_INLINE void ra64_init_2d(ra64_t *st, uint64_t key, uint64_t addr) {
    uint64_t h = ra64_nasam64(
        key ^ ra64_rotl64(addr, 32) ^ (addr * 0xBF58476D1CE4E5B9ULL));
    ra64_init_from_h(st, h);
}

/* Direct K=1 draw bit-exact with first output of ra64_init_2d(st, key, addr). */
RA64_INLINE uint64_t ra64_eval_2d_k1(uint64_t key, uint64_t addr) {
    uint64_t h = ra64_nasam64(
        key ^ ra64_rotl64(addr, 32) ^ (addr * 0xBF58476D1CE4E5B9ULL));
    uint64_t s = ra64_rotl64(h, 19) ^ 0x243F6A8885A308D3ULL;
    uint64_t cons = (h ^ 0x94D049BB133111EBULL) | 1ULL;
    uint64_t a = h ^ s;
    uint64_t s_next = cons + a;
    uint64_t b = s_next ^ h;
    uint64_t u = a ^ (a >> 26);
    uint64_t c = ra64_rotl64(u, 21) ^ b;
    return c ^ (c >> 31);
}

RA64_INLINE uint64_t ra64_next_u64(ra64_t *st) {
    uint64_t t = st->t++;
    uint32_t i = (uint32_t)(t & 3ULL);
    uint64_t mv, lv;
    if (RA64_UNLIKELY(t < 4ULL)) {
        mv = (i == 0u) ? st->base_h
                       : ra64_splitmix64(st->base_h + (uint64_t)i * 0x9E3779B97F4A7C15ULL);
        lv = ra64_rotl64(mv, 29) + st->step_l;
    } else {
        mv = st->M[i];
        lv = st->L[i];
    }
    uint64_t a = mv ^ st->s;
    uint64_t s_next = st->cons + a;
    st->s = s_next;
    uint64_t b = s_next ^ mv;
    uint64_t u = a ^ (a >> 26);
    uint64_t c = ra64_rotl64(u, 21) ^ b;
    st->M[i] = mv + ra64_rotl64(lv ^ s_next, 29);
    st->L[i] = lv + st->step_l;
    if (i == 3u) {
        uint64_t bm = b ^ (b >> 26);
        st->cons ^= ra64_rotl64(bm, 21) + s_next + st->L[0];
    }
    return c ^ (c >> 31);
}

RA64_INLINE double ra64_next_double(ra64_t *st) {
    return (double)(ra64_next_u64(st) >> 11) * (1.0 / 9007199254740992.0);
}

/* Golden KAT self-test (seed64 = 0, first 8 u64 outputs). Returns 0 on pass. */
static inline int ra64_self_test(void) {
    static const uint64_t expected[8] = {
        0xdaf8206c0d90d429ULL, 0x0ce65a4ba448c253ULL,
        0xf3c1c6f2d0856b4eULL, 0x61749698d5a46e43ULL,
        0xabc81e711998c1d8ULL, 0x58a9224880f5b2b5ULL,
        0x18bd9a369a375969ULL, 0xa44aeb0f27b6d52fULL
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
