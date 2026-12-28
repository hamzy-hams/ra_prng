/* SPDX-License-Identifier: Apache-2.0
 *
 * RA32x32-vec (v0.9.0-rc) — 32-Lane Rotate-Free & Multiply-Free Vector 2D PRNG
 * 0-multiply, 0-rotate 32-lane vector generator (3 vector registers, 12 cycles/32-word row on AI VPUs; also GPU/SIMD bursts).
 * Bit-identical across C99, AVX2, CUDA GPUs, and Tenstorrent AI VPU generations (Wormhole, Blackhole, Quasar).
 */

#ifndef RA32X32_VEC_H
#define RA32X32_VEC_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RA32X32_VEC_VERSION_STR "0.9.0-rc"
#define RA32X32_VEC_LANES 32u

typedef struct {
    uint32_t s0[RA32X32_VEC_LANES];
    uint32_t s1[RA32X32_VEC_LANES];
    uint32_t w[RA32X32_VEC_LANES];
    uint32_t buf[RA32X32_VEC_LANES];
    uint32_t idx;
} ra32x32_vec_t;

static inline uint32_t ra32x32_vec_fmix32(uint32_t h) {
    h ^= h >> 16;
    h *= 0x85ebca6bu;
    h ^= h >> 13;
    h *= 0xc2b2ae35u;
    h ^= h >> 16;
    return h;
}

/* Exact 32-lane rotate-free coordinate initializer (WH/BH LTILEID>>1 and normalized Quasar TILEID both map to lane 0..31).
 * Invariant: k0, k1 must be pre-mixed tile/face keys (e.g. via ra32x32_vec_fmix32); raw stride-1 k1 overlaps k1 + lane. */
static inline void ra32x32_vec_init_2d(ra32x32_vec_t *st, uint32_t k0, uint32_t k1) {
    for (uint32_t l = 0u; l < RA32X32_VEC_LANES; ++l) {
        uint32_t r3 = k0;
        uint32_t r4 = k1 + l;
        uint32_t r0 = r4 << 4;
        r4 += r0;
        uint32_t r1 = r4 << 20;
        r4 += r1;
        r0 = r4 >> 12;
        r4 ^= r0;
        r4 += r3;
        r1 = r4 << 4;
        r1 += r4;
        r0 = r1 << 17;
        r1 += r0;
        r0 = r1 >> 15;
        r1 ^= r0;
        r0 = r1 << 17;
        r0 += r1;
        r1 = r0 >> 16;
        r1 ^= r0;
        st->w[l] = (r1 << 1) + 1u;
        r3 += r1;
        r1 = r3 >> 13;
        r3 ^= r1;
        r0 += r1;
        st->s0[l] = r3;
        st->s1[l] = r0;
    }
    st->idx = RA32X32_VEC_LANES;
}

static inline void ra32x32_vec_init_seed64(ra32x32_vec_t *st, uint64_t seed) {
    uint32_t k0 = ra32x32_vec_fmix32(((uint32_t)seed) ^ 0x12345678u);
    uint32_t k1 = ra32x32_vec_fmix32(((uint32_t)(seed >> 32)) ^ 0x9E3779B9u);
    ra32x32_vec_init_2d(st, k0, k1);
}

/* Exact 11-op raw32 row step (variant 11) producing 32 lane outputs in parallel. */
static inline void ra32x32_vec_row_step(ra32x32_vec_t *st, uint32_t out_row[RA32X32_VEC_LANES]) {
    for (uint32_t l = 0u; l < RA32X32_VEC_LANES; ++l) {
        uint32_t s0 = st->s0[l] + st->w[l];
        uint32_t s1 = st->s1[l] + s0;
        uint32_t r0 = s1 >> 12;
        s0 ^= r0;
        uint32_t r1 = s0 << 3;
        s1 ^= r1;
        st->s0[l] = s0;
        st->s1[l] = s1;
        r1 += s1;
        r0 = r1 << 17;
        r1 += r0;
        r0 = r1 >> 15;
        out_row[l] = r0 ^ r1;
    }
}

static inline uint32_t ra32x32_vec_next_u32(ra32x32_vec_t *st) {
    if (st->idx >= RA32X32_VEC_LANES) {
        ra32x32_vec_row_step(st, st->buf);
        st->idx = 0u;
    }
    return st->buf[st->idx++];
}

static inline uint64_t ra32x32_vec_next_u64(ra32x32_vec_t *st) {
    uint64_t lo = (uint64_t)ra32x32_vec_next_u32(st);
    uint64_t hi = (uint64_t)ra32x32_vec_next_u32(st);
    return (hi << 32) | lo;
}

static inline double ra32x32_vec_next_double(ra32x32_vec_t *st) {
    return (double)(ra32x32_vec_next_u64(st) >> 11) * (1.0 / 9007199254740992.0);
}

/* Golden KAT self-test (seed64 = 0, first 8 u32 outputs). Returns 0 on pass. */
static inline int ra32x32_vec_self_test(void) {
    static const uint32_t expected[8] = {
        0x19b28b63u, 0x5291cddfu, 0x8ff7c67au, 0x74d939d4u,
        0xd93445abu, 0x4e790702u, 0xb8af4d2fu, 0x8bf76cd3u
    };
    ra32x32_vec_t st;
    ra32x32_vec_init_seed64(&st, 0ULL);
    for (int i = 0; i < 8; ++i) {
        if (ra32x32_vec_next_u32(&st) != expected[i]) return i + 1;
    }
    return 0;
}

#ifdef __cplusplus
}
#endif

#ifdef RA_LEGACY_ALIASES
typedef ra32x32_vec_t ra_sfpu_t;
#define RA_SFPU_LANES       RA32X32_VEC_LANES
#define ra_sfpu_fmix32      ra32x32_vec_fmix32
#define ra_sfpu_init_2d     ra32x32_vec_init_2d
#define ra_sfpu_init_seed64 ra32x32_vec_init_seed64
#define ra_sfpu_row_step    ra32x32_vec_row_step
#define ra_sfpu_next_u32    ra32x32_vec_next_u32
#define ra_sfpu_next_u64    ra32x32_vec_next_u64
#define ra_sfpu_next_double ra32x32_vec_next_double
#define ra_sfpu_self_test   ra32x32_vec_self_test
#endif

#endif /* RA32X32_VEC_H */
