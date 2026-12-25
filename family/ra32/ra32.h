/* SPDX-License-Identifier: Apache-2.0
 *
 * RA32 (v1.0.0-rc) — Register-Resident 32-bit 2D Addressable PRNG
 * Unified 4-Axiom Architecture: 2D = I32_PAR4M(key, addr) + Core32_ARX_TURBO(T, O)
 *
 * Properties:
 *   - 192-bit register-resident state (64-bit Odd-Weyl + 4x32-bit nonlinear ring = 24 B)
 *   - 0 array M[], 0 hot-loop branches, 0-MUL core step (pure 32-bit ARX)
 *   - Exact O(1) Odd-Weyl counter seek (provable period >= 2^64)
 *   - Bit-exact OTF shortcut: ra32_eval_k1(k, a) == init(k, a) + next_u32()
 *   - Optional bit-exact 8-lane AVX2 helpers when compiled with -mavx2 (non-strict ANSI)
 */

#ifndef RA32_H
#define RA32_H

#include <stddef.h>
#include <stdint.h>

#if defined(__AVX2__) && !defined(__STRICT_ANSI__)
#include <immintrin.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define RA32_VERSION_STRING "1.0.0-rc"
#define RA32_WEYL_STEP64    UINT64_C(0x7F4A7C159E3779B9)

typedef struct {
    uint64_t w;
    uint32_t a;
    uint32_t b;
    uint32_t c;
    uint32_t d;
} ra32_t;

static inline uint32_t ra32_rotl32(uint32_t x, int r) {
    return (x << r) | (x >> (32 - r));
}

/* Bijective 64-bit 2D coordinate injector I32_PAR4M: (key, addr) -> (u, v) */
static inline void ra32_inject_2d_uv(uint32_t key, uint32_t addr,
                                     uint32_t *u_out, uint32_t *v_out) {
    uint32_t u = key + 0x9E3779B9u;
    uint32_t v = addr + 0x85EBCA6Bu;
    u = (u ^ (u >> 16)) * 0x85EBCA6Bu;
    v = (v ^ (v >> 15)) * 0xC2B2AE35u;
    u += v;
    v ^= ra32_rotl32(u, 13);
    u = (u ^ (u >> 16)) * 0x27D4EB2Fu;
    v = (v ^ (v >> 13)) * 0x165667B1u;
    u ^= (u >> 16);
    v ^= (v >> 15);
    u += v;
    v ^= ra32_rotl32(u, 11);
    *u_out = u;
    *v_out = v;
}

static inline uint32_t ra32_scrambler(uint32_t a, uint32_t b,
                                      uint32_t c, uint32_t d) {
    uint32_t u = ra32_rotl32(a ^ c, 13) + b;
    uint32_t q = ra32_rotl32(u, 17) + d;
    return q ^ (q >> 15);
}

static inline void ra32_init(ra32_t *st, uint32_t key, uint32_t addr) {
    uint32_t u, v;
    ra32_inject_2d_uv(key, addr, &u, &v);
    st->w = ((uint64_t)v << 32) | (uint64_t)u;
    st->a = u + ra32_rotl32(v, 7);
    st->b = v ^ (ra32_rotl32(u, 13) + 0x6A09E667u);
    st->c = ra32_rotl32(u, 19) ^ (v + 0xBB67AE85u);
    st->d = (u ^ v) + 0x3C6EF372u;
}

static inline void ra32_init_2d(ra32_t *st, uint32_t key, uint32_t addr) {
    ra32_init(st, key, addr);
}

static inline void ra32_init_seed64(ra32_t *st, uint64_t seed) {
    uint32_t key = ((uint32_t)seed) ^ 0x12345678u;
    uint32_t addr = ((uint32_t)(seed >> 32)) ^ 0x00000001u;
    ra32_init(st, key, addr);
}

/* Stateless K=1 evaluator; bit-exact with ra32_init + ra32_next_u32. */
static inline uint32_t ra32_eval_k1(uint32_t key, uint32_t addr) {
    uint32_t u, v;
    ra32_inject_2d_uv(key, addr, &u, &v);
    uint32_t a = u + ra32_rotl32(v, 7);
    uint32_t b = v ^ (ra32_rotl32(u, 13) + 0x6A09E667u);
    uint32_t c = ra32_rotl32(u, 19) ^ (v + 0xBB67AE85u);
    uint32_t d = (u ^ v) + 0x3C6EF372u;
    return ra32_scrambler(a, b, c, d);
}

static inline uint32_t ra32_eval_2d_k1(uint32_t key, uint32_t addr) {
    return ra32_eval_k1(key, addr);
}

static inline uint32_t ra32_next_u32(ra32_t *st) {
    uint64_t w = st->w;
    uint32_t w0 = (uint32_t)w;
    uint32_t w1 = (uint32_t)(w >> 32);
    uint32_t a = st->a;
    uint32_t b = st->b;
    uint32_t c = st->c;
    uint32_t d = st->d;
    uint32_t out = ra32_scrambler(a, b, c, d);
    st->w = w + RA32_WEYL_STEP64;
    st->a = b + w0;
    st->b = c + ra32_rotl32(w1, 13);
    st->c = d + b;
    st->d = d + ra32_rotl32(a, 7);
    return out;
}

static inline uint64_t ra32_next_u64(ra32_t *st) {
    uint64_t lo = (uint64_t)ra32_next_u32(st);
    uint64_t hi = (uint64_t)ra32_next_u32(st);
    return (hi << 32) | lo;
}

static inline double ra32_next_double(ra32_t *st) {
    return (double)(ra32_next_u64(st) >> 11) * (1.0 / 9007199254740992.0);
}

static inline void ra32_singleblock(uint32_t key, uint32_t addr,
                                    size_t count, uint32_t *out) {
    ra32_t st;
    ra32_init(&st, key, addr);
    for (size_t i = 0; i < count; ++i) {
        out[i] = ra32_next_u32(&st);
    }
}

/* Exact O(1) 64-bit Weyl counter advance. */
static inline void ra32_seek_weyl(ra32_t *st, uint64_t delta) {
    st->w += delta * RA32_WEYL_STEP64;
}

#if defined(__AVX2__) && !defined(__STRICT_ANSI__)
typedef struct {
    __m256i w0;
    __m256i w1;
    __m256i a;
    __m256i b;
    __m256i c;
    __m256i d;
} ra32_x8_t;

static inline __m256i ra32_avx2_rotl32(__m256i x, int r) {
    return _mm256_or_si256(_mm256_slli_epi32(x, r), _mm256_srli_epi32(x, 32 - r));
}

static inline void ra32_x8_init_2d(ra32_x8_t *st, __m256i key, __m256i addr) {
    __m256i u = _mm256_add_epi32(key, _mm256_set1_epi32((int)0x9E3779B9u));
    __m256i v = _mm256_add_epi32(addr, _mm256_set1_epi32((int)0x85EBCA6Bu));
    u = _mm256_mullo_epi32(_mm256_xor_si256(u, _mm256_srli_epi32(u, 16)),
                           _mm256_set1_epi32((int)0x85EBCA6Bu));
    v = _mm256_mullo_epi32(_mm256_xor_si256(v, _mm256_srli_epi32(v, 15)),
                           _mm256_set1_epi32((int)0xC2B2AE35u));
    u = _mm256_add_epi32(u, v);
    v = _mm256_xor_si256(v, ra32_avx2_rotl32(u, 13));
    u = _mm256_mullo_epi32(_mm256_xor_si256(u, _mm256_srli_epi32(u, 16)),
                           _mm256_set1_epi32((int)0x27D4EB2Fu));
    v = _mm256_mullo_epi32(_mm256_xor_si256(v, _mm256_srli_epi32(v, 13)),
                           _mm256_set1_epi32((int)0x165667B1u));
    u = _mm256_xor_si256(u, _mm256_srli_epi32(u, 16));
    v = _mm256_xor_si256(v, _mm256_srli_epi32(v, 15));
    u = _mm256_add_epi32(u, v);
    v = _mm256_xor_si256(v, ra32_avx2_rotl32(u, 11));
    st->w0 = u;
    st->w1 = v;
    st->a = _mm256_add_epi32(u, ra32_avx2_rotl32(v, 7));
    st->b = _mm256_xor_si256(v, _mm256_add_epi32(ra32_avx2_rotl32(u, 13),
                             _mm256_set1_epi32((int)0x6A09E667u)));
    st->c = _mm256_xor_si256(ra32_avx2_rotl32(u, 19),
                             _mm256_add_epi32(v, _mm256_set1_epi32((int)0xBB67AE85u)));
    st->d = _mm256_add_epi32(_mm256_xor_si256(u, v),
                             _mm256_set1_epi32((int)0x3C6EF372u));
}

static inline __m256i ra32_x8_next_u32(ra32_x8_t *st) {
    const __m256i s0 = _mm256_set1_epi32((int)0x9E3779B9u);
    const __m256i s1 = _mm256_set1_epi32((int)0x7F4A7C15u);
    const __m256i sign = _mm256_set1_epi32((int)0x80000000u);
    __m256i w0 = st->w0, w1 = st->w1;
    __m256i a = st->a, b = st->b, c = st->c, d = st->d;
    __m256i u = _mm256_add_epi32(ra32_avx2_rotl32(_mm256_xor_si256(a, c), 13), b);
    __m256i q = _mm256_add_epi32(ra32_avx2_rotl32(u, 17), d);
    __m256i out = _mm256_xor_si256(q, _mm256_srli_epi32(q, 15));
    __m256i w0n = _mm256_add_epi32(w0, s0);
    __m256i carry_neg = _mm256_cmpgt_epi32(_mm256_xor_si256(w0, sign),
                                           _mm256_xor_si256(w0n, sign));
    st->w0 = w0n;
    st->w1 = _mm256_sub_epi32(_mm256_add_epi32(w1, s1), carry_neg);
    st->a = _mm256_add_epi32(b, w0);
    st->b = _mm256_add_epi32(c, ra32_avx2_rotl32(w1, 13));
    st->c = _mm256_add_epi32(d, b);
    st->d = _mm256_add_epi32(d, ra32_avx2_rotl32(a, 7));
    return out;
}

static inline __m256i ra32_x8_eval_k1(__m256i key, __m256i addr) {
    ra32_x8_t st;
    ra32_x8_init_2d(&st, key, addr);
    __m256i u = _mm256_add_epi32(ra32_avx2_rotl32(_mm256_xor_si256(st.a, st.c), 13), st.b);
    __m256i q = _mm256_add_epi32(ra32_avx2_rotl32(u, 17), st.d);
    return _mm256_xor_si256(q, _mm256_srli_epi32(q, 15));
}
#endif

static inline int ra32_self_test(void) {
    static const uint32_t expected[8] = {
        0x14c0699eu, 0x6e0ceb7du, 0x46b664c8u, 0x2a94ea1cu,
        0x147b4d0cu, 0x6ba985c7u, 0x13398cf3u, 0xa2a10270u
    };
    ra32_t st;
    ra32_init_seed64(&st, UINT64_C(0));
    for (int i = 0; i < 8; ++i) {
        if (ra32_next_u32(&st) != expected[i]) {
            return -(i + 1);
        }
    }
    if (ra32_eval_k1(0x12345678u, 0x00000001u) != expected[0]) {
        return -10;
    }
    uint32_t blk[8];
    ra32_singleblock(0x12345678u, 0x00000001u, 8u, blk);
    for (int i = 0; i < 8; ++i) {
        if (blk[i] != expected[i]) {
            return -20 - i;
        }
    }
    for (uint32_t i = 0; i < 16u; ++i) {
        uint32_t k = 0xCAFEBABEu ^ (i * 0x9E3779B9u);
        ra32_init(&st, k, i);
        if (ra32_next_u32(&st) != ra32_eval_k1(k, i)) {
            return -40;
        }
    }
    return 0;
}

#ifdef __cplusplus
}
#endif

#endif /* RA32_H */
