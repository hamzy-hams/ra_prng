/* SPDX-License-Identifier: Apache-2.0
 *
 * RA64 (v1.0.1) — Register-Resident 64-bit 2D Addressable PRNG
 * Two-Stage Register-Resident Architecture: seed_2d(key, addr) + 0-MUL next()
 *
 * Properties:
 *   - 256-bit state in 4 scalar 64-bit GPRs (32 B, 0 array, 0 hot-loop branches)
 *   - 0-MUL closed-loop nonlinear carry-ADD state transition
 *   - Decoupled off-path 0-MUL ARX output mixer
 *   - Exact O(1) Odd-Weyl counter seek (provable period >= 2^64)
 *   - Bit-exact OTF shortcut: ra64_eval_2d_k1(k, a) == init_2d(k, a) + next_u64()
 */

#ifndef RA64_H
#define RA64_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RA64_VERSION_STRING "1.0.1"
#define RA64_WEYL_STEP      UINT64_C(0x9E3779B97F4A7C15)

typedef struct {
    uint64_t w;
    uint64_t a;
    uint64_t b;
    uint64_t c;
} ra64_t;

static inline uint64_t ra64_rotl64(uint64_t x, int r) {
    return (x << r) | (x >> (64 - r));
}

/* Bijective 128-bit 2D coordinate injector: (key, addr) -> (u, v) */
static inline void ra64_inject_2d_uv(uint64_t key, uint64_t addr,
                                     uint64_t *u_out, uint64_t *v_out) {
    uint64_t u = key + UINT64_C(0x9E3779B97F4A7C15);
    uint64_t v = addr + UINT64_C(0xBF58476D1CE4E5B9);
    u = (u ^ (u >> 30)) * UINT64_C(0xBF58476D1CE4E5B9);
    v = v + ra64_rotl64(u, 27);
    v = (v ^ (v >> 27)) * UINT64_C(0x94D049BB133111EB);
    u = u ^ ra64_rotl64(v, 31);
    u = (u ^ (u >> 30)) * UINT64_C(0xD6E8FEB86659FD93);
    u ^= (u >> 31);
    v ^= (v >> 31);
    v = v + ra64_rotl64(u, 23);
    *u_out = u;
    *v_out = v;
}

static inline void ra64_init_2d(ra64_t *st, uint64_t key, uint64_t addr) {
    uint64_t u, v;
    ra64_inject_2d_uv(key, addr, &u, &v);
    st->w = u;
    st->a = v;
    st->b = u ^ (ra64_rotl64(v, 21) + UINT64_C(0x6A09E667F3BCC909));
    st->c = ra64_rotl64(u, 37) ^ (v + UINT64_C(0xBB67AE8584CAA73B));
}

static inline void ra64_init_seed64(ra64_t *st, uint64_t seed) {
    ra64_init_2d(st, seed, RA64_WEYL_STEP);
}

/* Stateless K=1 evaluator; bit-exact with ra64_init_2d + ra64_next_u64. */
static inline uint64_t ra64_eval_2d_k1(uint64_t key, uint64_t addr) {
    uint64_t u, v;
    ra64_inject_2d_uv(key, addr, &u, &v);
    uint64_t b = u ^ (ra64_rotl64(v, 21) + UINT64_C(0x6A09E667F3BCC909));
    uint64_t c = ra64_rotl64(u, 37) ^ (v + UINT64_C(0xBB67AE8584CAA73B));
    return ra64_rotl64(v ^ c, 29) + b;
}

static inline uint64_t ra64_next_u64(ra64_t *st) {
    uint64_t w = st->w;
    uint64_t a = st->a;
    uint64_t b = st->b;
    uint64_t c = st->c;
    /* Finish all reads of a before updating st->a; GCC otherwise emits extra register copies. */
    uint64_t ra = ra64_rotl64(a, 17);
    uint64_t out = ra64_rotl64(a ^ c, 29) + b;
    st->a = b + w;
    st->w = w + RA64_WEYL_STEP;
    st->b = c + b;
    st->c = c + ra;
    return out;
}

static inline uint32_t ra64_next_u32(ra64_t *st) {
    return (uint32_t)(ra64_next_u64(st) >> 32);
}

static inline double ra64_next_double(ra64_t *st) {
    return (double)(ra64_next_u64(st) >> 11) * (1.0 / 9007199254740992.0);
}

/* Exact O(1) Weyl counter advance (distinct phase anchor). */
static inline void ra64_seek_weyl(ra64_t *st, uint64_t delta) {
    st->w += delta * RA64_WEYL_STEP;
}

static inline int ra64_self_test(void) {
    static const uint64_t expected[8] = {
        UINT64_C(0x685f1d5ad58ab1c1), UINT64_C(0x1a26ca4a4da7fcf5),
        UINT64_C(0xeba6e0e815c74bc2), UINT64_C(0x55d60b6af9528b45),
        UINT64_C(0x912b043ff58e113c), UINT64_C(0x8ae25f42d095cac3),
        UINT64_C(0x84af9eee236a0163), UINT64_C(0x18a5e0166da8fca1)
    };
    ra64_t st;
    ra64_init_seed64(&st, UINT64_C(0));
    for (int i = 0; i < 8; ++i) {
        if (ra64_next_u64(&st) != expected[i]) {
            return -(i + 1);
        }
    }
    if (ra64_eval_2d_k1(UINT64_C(0), RA64_WEYL_STEP) != expected[0]) {
        return -10;
    }
    for (uint64_t i = 0; i < 16; ++i) {
        uint64_t k = UINT64_C(0xCAFEBABE12345678) ^ (i * RA64_WEYL_STEP);
        ra64_init_2d(&st, k, i);
        if (ra64_next_u64(&st) != ra64_eval_2d_k1(k, i)) {
            return -20;
        }
    }
    return 0;
}

#ifdef __cplusplus
}
#endif

#endif /* RA64_H */
