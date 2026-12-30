#ifndef STAGE_B2_COMPETITORS_H
#define STAGE_B2_COMPETITORS_H

/*
 * Stage B2 — KAT-verified counter-based PRNG competitors (scalar + AVX2 x8).
 *
 * Families:
 *   - Philox4x32-R (Random123; R in {10, 9, 8, 7, 6, 5, 4}, raw key={key,addr})
 *   - ChaCha-R     (RFC 8439;  R in {20, 12, 8, 6, 4, 3, 2}, raw RFC state)
 *   - Squares32-R  (Widynski arXiv:2004.06278; R in {4, 3, 2}, CTR / KEY / RAWKEY)
 *   - Squares64-R  (Widynski arXiv:2004.06278; R in {5, 4, 3}, CTR / KEY)
 *
 * Scalar paths carry __attribute__((optimize("no-tree-vectorize"))) and should
 * also be compiled with -fno-tree-vectorize for clean scalar/SIMD separation.
 */

#include <immintrin.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef uint32_t sb2_u32x8 __attribute__((vector_size(32)));

#define SB2_PHILOX_M0 0xD2511F53u
#define SB2_PHILOX_M1 0xCD9E8D57u
#define SB2_PHILOX_W0 0x9E3779B9u
#define SB2_PHILOX_W1 0xBB67AE85u

/* Verified Widynski valid key: odd, 0 zero-nibbles, 8 distinct lo & hi hex digits. */
#define SB2_WIDYNSKI_DEFAULT_KEY 0xd7b9531f8eca6421ULL

typedef enum {
    SB2_PHILOX_R10 = 0,
    SB2_PHILOX_R9,
    SB2_PHILOX_R8,
    SB2_PHILOX_R7,
    SB2_PHILOX_R6,
    SB2_PHILOX_R5,
    SB2_PHILOX_R4,

    SB2_CHACHA_R20,
    SB2_CHACHA_R12,
    SB2_CHACHA_R8,
    SB2_CHACHA_R6,
    SB2_CHACHA_R4,
    SB2_CHACHA_R3,
    SB2_CHACHA_R2,

    SB2_SQ32_CTR_R4,
    SB2_SQ32_CTR_R3,
    SB2_SQ32_CTR_R2,

    SB2_SQ32_KEY_R4,
    SB2_SQ32_KEY_R3,
    SB2_SQ32_KEY_R2,

    SB2_SQ32_RAWKEY_R4,
    SB2_SQ32_RAWKEY_R3,

    SB2_SQ64_CTR_R5,
    SB2_SQ64_CTR_R4,
    SB2_SQ64_CTR_R3,

    SB2_SQ64_KEY_R5,
    SB2_SQ64_KEY_R4,
    SB2_SQ64_KEY_R3,

    SB2_NUM_GENS
} sb2_gen_id_t;

typedef struct {
    sb2_gen_id_t id;
    const char *name;
    const char *family;
    const char *variant;
    int rounds;
} sb2_gen_meta_t;

static const sb2_gen_meta_t SB2_GEN_TABLE[SB2_NUM_GENS] = {
    { SB2_PHILOX_R10,     "PHILOX_R10",     "Philox4x32", "raw2d",  10 },
    { SB2_PHILOX_R9,      "PHILOX_R9",      "Philox4x32", "raw2d",   9 },
    { SB2_PHILOX_R8,      "PHILOX_R8",      "Philox4x32", "raw2d",   8 },
    { SB2_PHILOX_R7,      "PHILOX_R7",      "Philox4x32", "raw2d",   7 },
    { SB2_PHILOX_R6,      "PHILOX_R6",      "Philox4x32", "raw2d",   6 },
    { SB2_PHILOX_R5,      "PHILOX_R5",      "Philox4x32", "raw2d",   5 },
    { SB2_PHILOX_R4,      "PHILOX_R4",      "Philox4x32", "raw2d",   4 },

    { SB2_CHACHA_R20,     "CHACHA_R20",     "ChaCha",     "raw8439", 20 },
    { SB2_CHACHA_R12,     "CHACHA_R12",     "ChaCha",     "raw8439", 12 },
    { SB2_CHACHA_R8,      "CHACHA_R8",      "ChaCha",     "raw8439",  8 },
    { SB2_CHACHA_R6,      "CHACHA_R6",      "ChaCha",     "raw8439",  6 },
    { SB2_CHACHA_R4,      "CHACHA_R4",      "ChaCha",     "raw8439",  4 },
    { SB2_CHACHA_R3,      "CHACHA_R3",      "ChaCha",     "raw8439",  3 },
    { SB2_CHACHA_R2,      "CHACHA_R2",      "ChaCha",     "raw8439",  2 },

    { SB2_SQ32_CTR_R4,    "SQ32_CTR_R4",    "Squares32",  "ctr2d",    4 },
    { SB2_SQ32_CTR_R3,    "SQ32_CTR_R3",    "Squares32",  "ctr2d",    3 },
    { SB2_SQ32_CTR_R2,    "SQ32_CTR_R2",    "Squares32",  "ctr2d",    2 },

    { SB2_SQ32_KEY_R4,    "SQ32_KEY_R4",    "Squares32",  "fmixkey",  4 },
    { SB2_SQ32_KEY_R3,    "SQ32_KEY_R3",    "Squares32",  "fmixkey",  3 },
    { SB2_SQ32_KEY_R2,    "SQ32_KEY_R2",    "Squares32",  "fmixkey",  2 },

    { SB2_SQ32_RAWKEY_R4, "SQ32_RAWKEY_R4", "Squares32",  "rawkey",   4 },
    { SB2_SQ32_RAWKEY_R3, "SQ32_RAWKEY_R3", "Squares32",  "rawkey",   3 },

    { SB2_SQ64_CTR_R5,    "SQ64_CTR_R5",    "Squares64",  "ctr2d",    5 },
    { SB2_SQ64_CTR_R4,    "SQ64_CTR_R4",    "Squares64",  "ctr2d",    4 },
    { SB2_SQ64_CTR_R3,    "SQ64_CTR_R3",    "Squares64",  "ctr2d",    3 },

    { SB2_SQ64_KEY_R5,    "SQ64_KEY_R5",    "Squares64",  "fmixkey",  5 },
    { SB2_SQ64_KEY_R4,    "SQ64_KEY_R4",    "Squares64",  "fmixkey",  4 },
    { SB2_SQ64_KEY_R3,    "SQ64_KEY_R3",    "Squares64",  "fmixkey",  3 },
};

static inline __attribute__((always_inline)) uint32_t sb2_rot32(uint32_t x, uint32_t r) {
    return (x << r) | (x >> (32u - r));
}

static inline __attribute__((always_inline)) uint64_t sb2_rot64_32(uint64_t x) {
    return (x >> 32) | (x << 32);
}

static inline __attribute__((always_inline)) uint32_t sb2_fmix32(uint32_t h) {
    h ^= h >> 16;
    h *= 0x85ebca6bu;
    h ^= h >> 13;
    h *= 0xc2b2ae35u;
    h ^= h >> 16;
    return h;
}

static inline uint64_t sb2_splitmix64(uint64_t *x) {
    uint64_t z = (*x += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

static inline uint64_t sb2_widynski_valid_key(uint32_t seed) {
    uint64_t sm = ((uint64_t)seed << 32) ^ 0x243f6a8885a308d3ULL;
    uint8_t lo_pool[15] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };
    uint8_t hi_pool[15] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };
    static const uint8_t odd_idx[8] = { 0, 2, 4, 6, 8, 10, 12, 14 };

    uint32_t oi = odd_idx[sb2_splitmix64(&sm) & 7u];
    uint8_t tmp = lo_pool[0];
    lo_pool[0] = lo_pool[oi];
    lo_pool[oi] = tmp;

    for (int i = 1; i < 8; ++i) {
        uint32_t rem = (uint32_t)(15 - i);
        uint32_t j = (uint32_t)i + (uint32_t)(sb2_splitmix64(&sm) % rem);
        tmp = lo_pool[i];
        lo_pool[i] = lo_pool[j];
        lo_pool[j] = tmp;
    }
    for (int i = 0; i < 8; ++i) {
        uint32_t rem = (uint32_t)(15 - i);
        uint32_t j = (uint32_t)i + (uint32_t)(sb2_splitmix64(&sm) % rem);
        tmp = hi_pool[i];
        hi_pool[i] = hi_pool[j];
        hi_pool[j] = tmp;
    }

    uint64_t key = 0ULL;
    for (int i = 0; i < 8; ++i) key |= ((uint64_t)lo_pool[i]) << (i * 4);
    for (int i = 0; i < 8; ++i) key |= ((uint64_t)hi_pool[i]) << ((i + 8) * 4);
    return key;
}

static inline bool sb2_check_widynski_key(uint64_t key) {
    if ((key & 1ULL) == 0ULL) return false;
    uint32_t lo_mask = 0u, hi_mask = 0u;
    for (int i = 0; i < 8; ++i) {
        uint32_t d = (uint32_t)((key >> (i * 4)) & 0xFu);
        if (d == 0u || (lo_mask & (1u << d))) return false;
        lo_mask |= 1u << d;
    }
    for (int i = 0; i < 8; ++i) {
        uint32_t d = (uint32_t)((key >> ((i + 8) * 4)) & 0xFu);
        if (d == 0u || (hi_mask & (1u << d))) return false;
        hi_mask |= 1u << d;
    }
    return true;
}

/* =========================================================================
 * 1. Philox4x32-R (Random123)
 * ========================================================================= */

static inline __attribute__((always_inline)) void sb2_philox4x32_round(
    uint32_t ctr[4], uint32_t key[2]) {
    uint64_t p0 = (uint64_t)ctr[0] * (uint64_t)SB2_PHILOX_M0;
    uint64_t p1 = (uint64_t)ctr[2] * (uint64_t)SB2_PHILOX_M1;
    uint32_t hi0 = (uint32_t)(p0 >> 32), lo0 = (uint32_t)p0;
    uint32_t hi1 = (uint32_t)(p1 >> 32), lo1 = (uint32_t)p1;
    uint32_t c1 = ctr[1], c3 = ctr[3];
    ctr[0] = hi1 ^ c1 ^ key[0];
    ctr[1] = lo1;
    ctr[2] = hi0 ^ c3 ^ key[1];
    ctr[3] = lo0;
    key[0] += SB2_PHILOX_W0;
    key[1] += SB2_PHILOX_W1;
}

static inline __attribute__((optimize("no-tree-vectorize"))) void sb2_philox4x32_r_block(
    uint32_t out[4], const uint32_t ctr_in[4], const uint32_t key_in[2], int rounds) {
    uint32_t ctr[4] = { ctr_in[0], ctr_in[1], ctr_in[2], ctr_in[3] };
    uint32_t key[2] = { key_in[0], key_in[1] };
    for (int r = 0; r < rounds; ++r) {
        sb2_philox4x32_round(ctr, key);
    }
    out[0] = ctr[0];
    out[1] = ctr[1];
    out[2] = ctr[2];
    out[3] = ctr[3];
}

static inline __attribute__((optimize("no-tree-vectorize"))) void sb2_philox4x32_r_into(
    uint32_t key, uint32_t addr, size_t count, int rounds, uint32_t * restrict out) {
    uint32_t ctr[4] = { 0u, 0u, 0u, 0u };
    uint32_t pkey[2] = { key, addr };
    size_t produced = 0u;
    while (produced + 4u <= count) {
        sb2_philox4x32_r_block(&out[produced], ctr, pkey, rounds);
        if (++ctr[0] == 0u) ++ctr[1];
        produced += 4u;
    }
    if (produced < count) {
        uint32_t blk[4];
        sb2_philox4x32_r_block(blk, ctr, pkey, rounds);
        for (int j = 0; produced < count; ++j, ++produced) {
            out[produced] = blk[j];
        }
    }
}

static inline void sb2_philox4x32_r_x8_into(
    const uint32_t keys[8], const uint32_t addrs[8], size_t count, int rounds,
    uint32_t * restrict out_interleaved) {
    const __m256i m0 = _mm256_set1_epi64x((long long)SB2_PHILOX_M0);
    const __m256i m1 = _mm256_set1_epi64x((long long)SB2_PHILOX_M1);
    const sb2_u32x8 w0 = {
        SB2_PHILOX_W0, SB2_PHILOX_W0, SB2_PHILOX_W0, SB2_PHILOX_W0,
        SB2_PHILOX_W0, SB2_PHILOX_W0, SB2_PHILOX_W0, SB2_PHILOX_W0
    };
    const sb2_u32x8 w1 = {
        SB2_PHILOX_W1, SB2_PHILOX_W1, SB2_PHILOX_W1, SB2_PHILOX_W1,
        SB2_PHILOX_W1, SB2_PHILOX_W1, SB2_PHILOX_W1, SB2_PHILOX_W1
    };

    sb2_u32x8 k0_base, k1_base;
    memcpy(&k0_base, keys, 32);
    memcpy(&k1_base, addrs, 32);

    size_t produced = 0u;
    uint64_t block_idx = 0ULL;
    while (produced < count) {
        uint32_t blo = (uint32_t)block_idx;
        uint32_t bhi = (uint32_t)(block_idx >> 32);
        sb2_u32x8 c0 = { blo, blo, blo, blo, blo, blo, blo, blo };
        sb2_u32x8 c1 = { bhi, bhi, bhi, bhi, bhi, bhi, bhi, bhi };
        sb2_u32x8 c2 = { 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u };
        sb2_u32x8 c3 = { 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u };
        sb2_u32x8 k0 = k0_base;
        sb2_u32x8 k1 = k1_base;

        for (int r = 0; r < rounds; ++r) {
            __m256i c0_ev = (__m256i)c0;
            __m256i c0_od = _mm256_srli_epi64(c0_ev, 32);
            __m256i p0_ev = _mm256_mul_epu32(c0_ev, m0);
            __m256i p0_od = _mm256_mul_epu32(c0_od, m0);
            sb2_u32x8 lo0 = (sb2_u32x8)_mm256_blend_epi32(
                p0_ev, _mm256_slli_epi64(p0_od, 32), 0xAA);
            sb2_u32x8 hi0 = (sb2_u32x8)_mm256_blend_epi32(
                _mm256_srli_epi64(p0_ev, 32), p0_od, 0xAA);

            __m256i c2_ev = (__m256i)c2;
            __m256i c2_od = _mm256_srli_epi64(c2_ev, 32);
            __m256i p1_ev = _mm256_mul_epu32(c2_ev, m1);
            __m256i p1_od = _mm256_mul_epu32(c2_od, m1);
            sb2_u32x8 lo1 = (sb2_u32x8)_mm256_blend_epi32(
                p1_ev, _mm256_slli_epi64(p1_od, 32), 0xAA);
            sb2_u32x8 hi1 = (sb2_u32x8)_mm256_blend_epi32(
                _mm256_srli_epi64(p1_ev, 32), p1_od, 0xAA);

            sb2_u32x8 nc0 = hi1 ^ c1 ^ k0;
            sb2_u32x8 nc1 = lo1;
            sb2_u32x8 nc2 = hi0 ^ c3 ^ k1;
            sb2_u32x8 nc3 = lo0;
            c0 = nc0; c1 = nc1; c2 = nc2; c3 = nc3;
            k0 += w0;
            k1 += w1;
        }

        sb2_u32x8 outs[4] = { c0, c1, c2, c3 };
        for (int j = 0; j < 4 && produced < count; ++j, ++produced) {
            memcpy(out_interleaved + produced * 8u, &outs[j], 32);
        }
        ++block_idx;
    }
}

/* =========================================================================
 * 2. ChaCha-R (RFC 8439, raw 2D state without artificial pre-mixer)
 * ========================================================================= */

#define SB2_CHACHA_QR(a, b, c, d)                 \
    do {                                          \
        (a) += (b); (d) ^= (a); (d) = sb2_rot32((d), 16u); \
        (c) += (d); (b) ^= (c); (b) = sb2_rot32((b), 12u); \
        (a) += (b); (d) ^= (a); (d) = sb2_rot32((d),  8u); \
        (c) += (d); (b) ^= (c); (b) = sb2_rot32((b),  7u); \
    } while (0)

#define SB2_CHACHA_QR_X8(a, b, c, d)                            \
    do {                                                        \
        (a) += (b); (d) ^= (a); (d) = ((d) << 16) | ((d) >> 16); \
        (c) += (d); (b) ^= (c); (b) = ((b) << 12) | ((b) >> 20); \
        (a) += (b); (d) ^= (a); (d) = ((d) <<  8) | ((d) >> 24); \
        (c) += (d); (b) ^= (c); (b) = ((b) <<  7) | ((b) >> 25); \
    } while (0)

static inline __attribute__((optimize("no-tree-vectorize"))) void sb2_chacha_block_r(
    uint32_t out[16], const uint32_t in[16], int rounds) {
    uint32_t x[16];
    memcpy(x, in, 64);
    int r = 0;
    while (r + 2 <= rounds) {
        SB2_CHACHA_QR(x[0], x[4], x[ 8], x[12]);
        SB2_CHACHA_QR(x[1], x[5], x[ 9], x[13]);
        SB2_CHACHA_QR(x[2], x[6], x[10], x[14]);
        SB2_CHACHA_QR(x[3], x[7], x[11], x[15]);
        SB2_CHACHA_QR(x[0], x[5], x[10], x[15]);
        SB2_CHACHA_QR(x[1], x[6], x[11], x[12]);
        SB2_CHACHA_QR(x[2], x[7], x[ 8], x[13]);
        SB2_CHACHA_QR(x[3], x[4], x[ 9], x[14]);
        r += 2;
    }
    if (r < rounds) {
        SB2_CHACHA_QR(x[0], x[4], x[ 8], x[12]);
        SB2_CHACHA_QR(x[1], x[5], x[ 9], x[13]);
        SB2_CHACHA_QR(x[2], x[6], x[10], x[14]);
        SB2_CHACHA_QR(x[3], x[7], x[11], x[15]);
    }
    for (int i = 0; i < 16; ++i) {
        out[i] = x[i] + in[i];
    }
}

static inline __attribute__((optimize("no-tree-vectorize"))) void sb2_chacha_r_into(
    uint32_t key, uint32_t addr, size_t count, int rounds, uint32_t * restrict out) {
    uint32_t st[16] = {
        0x61707865u, 0x3320646eu, 0x79622d32u, 0x6b206574u,
        key, 0u, 0u, 0u,
        0u,  0u, 0u, 0u,
        0u,  0u, addr, 0u
    };
    size_t produced = 0u;
    while (produced + 16u <= count) {
        sb2_chacha_block_r(&out[produced], st, rounds);
        if (++st[12] == 0u) ++st[13];
        produced += 16u;
    }
    if (produced < count) {
        uint32_t blk[16];
        sb2_chacha_block_r(blk, st, rounds);
        for (int j = 0; produced < count; ++j, ++produced) {
            out[produced] = blk[j];
        }
    }
}

static inline void sb2_chacha_r_x8_into(
    const uint32_t keys[8], const uint32_t addrs[8], size_t count, int rounds,
    uint32_t * restrict out_interleaved) {
    sb2_u32x8 vkey, vaddr;
    memcpy(&vkey, keys, 32);
    memcpy(&vaddr, addrs, 32);
    const sb2_u32x8 zero = { 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u };
    sb2_u32x8 st[16];
    st[0]  = zero + 0x61707865u;
    st[1]  = zero + 0x3320646eu;
    st[2]  = zero + 0x79622d32u;
    st[3]  = zero + 0x6b206574u;
    st[4]  = vkey;
    st[5]  = zero;
    st[6]  = zero;
    st[7]  = zero;
    st[8]  = zero;
    st[9]  = zero;
    st[10] = zero;
    st[11] = zero;
    st[12] = zero;
    st[13] = zero;
    st[14] = vaddr;
    st[15] = zero;

    size_t produced = 0u;
    uint64_t block_idx = 0ULL;
    while (produced < count) {
        uint32_t blo = (uint32_t)block_idx;
        uint32_t bhi = (uint32_t)(block_idx >> 32);
        st[12] = zero + blo;
        st[13] = zero + bhi;
        sb2_u32x8 x[16];
        for (int i = 0; i < 16; ++i) x[i] = st[i];
        int r = 0;
        while (r + 2 <= rounds) {
            SB2_CHACHA_QR_X8(x[0], x[4], x[ 8], x[12]);
            SB2_CHACHA_QR_X8(x[1], x[5], x[ 9], x[13]);
            SB2_CHACHA_QR_X8(x[2], x[6], x[10], x[14]);
            SB2_CHACHA_QR_X8(x[3], x[7], x[11], x[15]);
            SB2_CHACHA_QR_X8(x[0], x[5], x[10], x[15]);
            SB2_CHACHA_QR_X8(x[1], x[6], x[11], x[12]);
            SB2_CHACHA_QR_X8(x[2], x[7], x[ 8], x[13]);
            SB2_CHACHA_QR_X8(x[3], x[4], x[ 9], x[14]);
            r += 2;
        }
        if (r < rounds) {
            SB2_CHACHA_QR_X8(x[0], x[4], x[ 8], x[12]);
            SB2_CHACHA_QR_X8(x[1], x[5], x[ 9], x[13]);
            SB2_CHACHA_QR_X8(x[2], x[6], x[10], x[14]);
            SB2_CHACHA_QR_X8(x[3], x[7], x[11], x[15]);
        }
        for (int j = 0; j < 16 && produced < count; ++j, ++produced) {
            sb2_u32x8 out_w = x[j] + st[j];
            memcpy(out_interleaved + produced * 8u, &out_w, 32);
        }
        ++block_idx;
    }
}

/* =========================================================================
 * 3. Squares32-R & Squares64-R (Widynski arXiv:2004.06278)
 * ========================================================================= */

static inline __attribute__((always_inline)) uint32_t sb2_squares32_r_raw(
    uint64_t ctr, uint64_t key, int rounds) {
    uint64_t x = ctr * key;
    uint64_t y = x;
    uint64_t z = y + key;
    if (rounds == 4) {
        x = x * x + y; x = sb2_rot64_32(x);
        x = x * x + z; x = sb2_rot64_32(x);
        x = x * x + y; x = sb2_rot64_32(x);
        return (uint32_t)((x * x + z) >> 32);
    }
    if (rounds == 3) {
        x = x * x + y; x = sb2_rot64_32(x);
        x = x * x + z; x = sb2_rot64_32(x);
        return (uint32_t)((x * x + y) >> 32);
    }
    if (rounds == 2) {
        x = x * x + y; x = sb2_rot64_32(x);
        return (uint32_t)((x * x + z) >> 32);
    }
    for (int r = 1; r < rounds; ++r) {
        x = x * x + ((r & 1) ? y : z);
        x = sb2_rot64_32(x);
    }
    return (uint32_t)((x * x + ((rounds & 1) ? y : z)) >> 32);
}

static inline __attribute__((always_inline)) uint64_t sb2_squares64_r_raw(
    uint64_t ctr, uint64_t key, int rounds) {
    uint64_t x = ctr * key;
    uint64_t y = x;
    uint64_t z = y + key;
    uint64_t t;
    if (rounds == 5) {
        x = x * x + y; x = sb2_rot64_32(x);
        x = x * x + z; x = sb2_rot64_32(x);
        x = x * x + y; x = sb2_rot64_32(x);
        t = x = x * x + z; x = sb2_rot64_32(x);
        return t ^ ((x * x + y) >> 32);
    }
    if (rounds == 4) {
        x = x * x + y; x = sb2_rot64_32(x);
        x = x * x + z; x = sb2_rot64_32(x);
        t = x = x * x + y; x = sb2_rot64_32(x);
        return t ^ ((x * x + z) >> 32);
    }
    if (rounds == 3) {
        x = x * x + y; x = sb2_rot64_32(x);
        t = x = x * x + z; x = sb2_rot64_32(x);
        return t ^ ((x * x + y) >> 32);
    }
    for (int r = 1; r < rounds - 1; ++r) {
        x = x * x + ((r & 1) ? y : z);
        x = sb2_rot64_32(x);
    }
    t = x = x * x + (((rounds - 1) & 1) ? y : z);
    x = sb2_rot64_32(x);
    return t ^ ((x * x + ((rounds & 1) ? y : z)) >> 32);
}

static inline __attribute__((always_inline)) uint64_t sb2_squares_derive_fmix(
    uint32_t key, uint32_t addr) {
    uint64_t lo = (uint64_t)(sb2_fmix32(key ^ 0x85EBCA6Bu) | 1u);
    uint64_t hi = (uint64_t)(sb2_fmix32(addr ^ 0x9E3779B9u) | 1u);
    return (hi << 32) | lo;
}

static inline __attribute__((always_inline)) uint64_t sb2_squares_derive_rawkey(
    uint32_t key, uint32_t addr) {
    uint64_t raw = ((uint64_t)addr << 32) | (uint64_t)key;
    return (raw ^ SB2_WIDYNSKI_DEFAULT_KEY) | 1ULL;
}

static inline __attribute__((always_inline)) __m256i sb2_mul64_avx2(__m256i a, __m256i b) {
    __m256i a_hi = _mm256_srli_epi64(a, 32);
    __m256i b_hi = _mm256_srli_epi64(b, 32);
    __m256i lo_lo = _mm256_mul_epu32(a, b);
    __m256i lo_hi = _mm256_mul_epu32(a, b_hi);
    __m256i hi_lo = _mm256_mul_epu32(a_hi, b);
    __m256i cross = _mm256_slli_epi64(_mm256_add_epi64(lo_hi, hi_lo), 32);
    return _mm256_add_epi64(lo_lo, cross);
}

static inline __attribute__((always_inline)) __m256i sb2_sqr64_avx2(__m256i x) {
    __m256i x_hi = _mm256_srli_epi64(x, 32);
    __m256i lo_lo = _mm256_mul_epu32(x, x);
    __m256i cross = _mm256_slli_epi64(_mm256_mul_epu32(x, x_hi), 33);
    return _mm256_add_epi64(lo_lo, cross);
}

static inline __attribute__((always_inline)) __m256i sb2_rot64_32_avx2(__m256i x) {
    return _mm256_shuffle_epi32(x, _MM_SHUFFLE(2, 3, 0, 1));
}

static inline __attribute__((always_inline)) __m256i sb2_pack_hi32_x8(__m256i v0, __m256i v1) {
    __m256 shuf = _mm256_shuffle_ps(
        _mm256_castsi256_ps(v0), _mm256_castsi256_ps(v1), _MM_SHUFFLE(3, 1, 3, 1));
    return _mm256_permute4x64_epi64(_mm256_castps_si256(shuf), _MM_SHUFFLE(3, 1, 2, 0));
}

static inline __attribute__((always_inline)) __m256i sb2_pack_lo32_x8(__m256i v0, __m256i v1) {
    __m256 shuf = _mm256_shuffle_ps(
        _mm256_castsi256_ps(v0), _mm256_castsi256_ps(v1), _MM_SHUFFLE(2, 0, 2, 0));
    return _mm256_permute4x64_epi64(_mm256_castps_si256(shuf), _MM_SHUFFLE(3, 1, 2, 0));
}

static inline __attribute__((always_inline)) __m256i sb2_squares32_r_v4(
    __m256i ctr, __m256i key, int rounds) {
    __m256i x = sb2_mul64_avx2(ctr, key);
    __m256i y = x;
    __m256i z = _mm256_add_epi64(y, key);
    for (int r = 1; r < rounds; ++r) {
        x = _mm256_add_epi64(sb2_sqr64_avx2(x), (r & 1) ? y : z);
        x = sb2_rot64_32_avx2(x);
    }
    return _mm256_add_epi64(sb2_sqr64_avx2(x), (rounds & 1) ? y : z);
}

static inline __attribute__((always_inline)) __m256i sb2_squares64_r_v4(
    __m256i ctr, __m256i key, int rounds) {
    __m256i x = sb2_mul64_avx2(ctr, key);
    __m256i y = x;
    __m256i z = _mm256_add_epi64(y, key);
    for (int r = 1; r < rounds - 1; ++r) {
        x = _mm256_add_epi64(sb2_sqr64_avx2(x), (r & 1) ? y : z);
        x = sb2_rot64_32_avx2(x);
    }
    __m256i t = _mm256_add_epi64(sb2_sqr64_avx2(x), ((rounds - 1) & 1) ? y : z);
    x = sb2_rot64_32_avx2(t);
    __m256i last = _mm256_srli_epi64(
        _mm256_add_epi64(sb2_sqr64_avx2(x), (rounds & 1) ? y : z), 32);
    return _mm256_xor_si256(t, last);
}

static inline __attribute__((optimize("no-tree-vectorize"))) void sb2_sq32_direct_into(
    uint64_t skey, uint64_t base_ctr, size_t count, int rounds, uint32_t * restrict out) {
    for (size_t i = 0u; i < count; ++i) {
        out[i] = sb2_squares32_r_raw(base_ctr + (uint64_t)i, skey, rounds);
    }
}

static inline __attribute__((optimize("no-tree-vectorize"))) void sb2_sq64_direct_into(
    uint64_t skey, uint64_t base_ctr, size_t count, int rounds, uint32_t * restrict out) {
    size_t produced = 0u;
    uint64_t c = base_ctr;
    while (produced + 2u <= count) {
        uint64_t v = sb2_squares64_r_raw(c++, skey, rounds);
        out[produced] = (uint32_t)v;
        out[produced + 1u] = (uint32_t)(v >> 32);
        produced += 2u;
    }
    if (produced < count) {
        uint64_t v = sb2_squares64_r_raw(c, skey, rounds);
        out[produced] = (uint32_t)v;
    }
}

static inline void sb2_sq32_direct_x8_into(
    const uint64_t skeys[8], const uint64_t base_ctrs[8], size_t count, int rounds,
    uint32_t * restrict out_interleaved) {
    __m256i k0 = _mm256_loadu_si256((const __m256i *)(const void *)&skeys[0]);
    __m256i k1 = _mm256_loadu_si256((const __m256i *)(const void *)&skeys[4]);
    __m256i c0 = _mm256_loadu_si256((const __m256i *)(const void *)&base_ctrs[0]);
    __m256i c1 = _mm256_loadu_si256((const __m256i *)(const void *)&base_ctrs[4]);
    const __m256i one = _mm256_set1_epi64x(1LL);
    for (size_t i = 0u; i < count; ++i) {
        __m256i r0 = sb2_squares32_r_v4(c0, k0, rounds);
        __m256i r1 = sb2_squares32_r_v4(c1, k1, rounds);
        __m256i packed = sb2_pack_hi32_x8(r0, r1);
        _mm256_storeu_si256((__m256i *)(void *)(out_interleaved + i * 8u), packed);
        c0 = _mm256_add_epi64(c0, one);
        c1 = _mm256_add_epi64(c1, one);
    }
}

static inline void sb2_sq64_direct_x8_into(
    const uint64_t skeys[8], const uint64_t base_ctrs[8], size_t count, int rounds,
    uint32_t * restrict out_interleaved) {
    __m256i k0 = _mm256_loadu_si256((const __m256i *)(const void *)&skeys[0]);
    __m256i k1 = _mm256_loadu_si256((const __m256i *)(const void *)&skeys[4]);
    __m256i c0 = _mm256_loadu_si256((const __m256i *)(const void *)&base_ctrs[0]);
    __m256i c1 = _mm256_loadu_si256((const __m256i *)(const void *)&base_ctrs[4]);
    const __m256i one = _mm256_set1_epi64x(1LL);
    size_t produced = 0u;
    while (produced < count) {
        __m256i r0 = sb2_squares64_r_v4(c0, k0, rounds);
        __m256i r1 = sb2_squares64_r_v4(c1, k1, rounds);
        __m256i lo = sb2_pack_lo32_x8(r0, r1);
        _mm256_storeu_si256((__m256i *)(void *)(out_interleaved + produced * 8u), lo);
        ++produced;
        if (produced < count) {
            __m256i hi = sb2_pack_hi32_x8(r0, r1);
            _mm256_storeu_si256((__m256i *)(void *)(out_interleaved + produced * 8u), hi);
            ++produced;
        }
        c0 = _mm256_add_epi64(c0, one);
        c1 = _mm256_add_epi64(c1, one);
    }
}

/* =========================================================================
 * 4. Unified 2D Dispatch: sb2_into (scalar) & sb2_x8_into (AVX2 x8)
 * ========================================================================= */

static inline __attribute__((optimize("no-tree-vectorize"))) void sb2_into(
    sb2_gen_id_t gen, uint32_t key, uint32_t addr, size_t count, uint32_t * restrict out) {
    switch (gen) {
        case SB2_PHILOX_R10: sb2_philox4x32_r_into(key, addr, count, 10, out); return;
        case SB2_PHILOX_R9:  sb2_philox4x32_r_into(key, addr, count,  9, out); return;
        case SB2_PHILOX_R8:  sb2_philox4x32_r_into(key, addr, count,  8, out); return;
        case SB2_PHILOX_R7:  sb2_philox4x32_r_into(key, addr, count,  7, out); return;
        case SB2_PHILOX_R6:  sb2_philox4x32_r_into(key, addr, count,  6, out); return;
        case SB2_PHILOX_R5:  sb2_philox4x32_r_into(key, addr, count,  5, out); return;
        case SB2_PHILOX_R4:  sb2_philox4x32_r_into(key, addr, count,  4, out); return;

        case SB2_CHACHA_R20: sb2_chacha_r_into(key, addr, count, 20, out); return;
        case SB2_CHACHA_R12: sb2_chacha_r_into(key, addr, count, 12, out); return;
        case SB2_CHACHA_R8:  sb2_chacha_r_into(key, addr, count,  8, out); return;
        case SB2_CHACHA_R6:  sb2_chacha_r_into(key, addr, count,  6, out); return;
        case SB2_CHACHA_R4:  sb2_chacha_r_into(key, addr, count,  4, out); return;
        case SB2_CHACHA_R3:  sb2_chacha_r_into(key, addr, count,  3, out); return;
        case SB2_CHACHA_R2:  sb2_chacha_r_into(key, addr, count,  2, out); return;

        case SB2_SQ32_CTR_R4:
        case SB2_SQ32_CTR_R3:
        case SB2_SQ32_CTR_R2: {
            int r = SB2_GEN_TABLE[gen].rounds;
            uint64_t base_ctr = (count == 1u)
                ? (((uint64_t)addr << 32) | (uint64_t)key)
                : (((uint64_t)addr << 32) | 1ULL);
            uint64_t skey = (count == 1u)
                ? SB2_WIDYNSKI_DEFAULT_KEY
                : sb2_widynski_valid_key(key);
            sb2_sq32_direct_into(skey, base_ctr, count, r, out);
            return;
        }

        case SB2_SQ32_KEY_R4:
        case SB2_SQ32_KEY_R3:
        case SB2_SQ32_KEY_R2:
            sb2_sq32_direct_into(
                sb2_squares_derive_fmix(key, addr), 1ULL, count, SB2_GEN_TABLE[gen].rounds, out);
            return;

        case SB2_SQ32_RAWKEY_R4:
        case SB2_SQ32_RAWKEY_R3:
            sb2_sq32_direct_into(
                sb2_squares_derive_rawkey(key, addr), 1ULL, count, SB2_GEN_TABLE[gen].rounds, out);
            return;

        case SB2_SQ64_CTR_R5:
        case SB2_SQ64_CTR_R4:
        case SB2_SQ64_CTR_R3: {
            int r = SB2_GEN_TABLE[gen].rounds;
            uint64_t base_ctr = (count == 1u)
                ? (((uint64_t)addr << 32) | (uint64_t)key)
                : (((uint64_t)addr << 32) | 1ULL);
            uint64_t skey = (count == 1u)
                ? SB2_WIDYNSKI_DEFAULT_KEY
                : sb2_widynski_valid_key(key);
            sb2_sq64_direct_into(skey, base_ctr, count, r, out);
            return;
        }

        case SB2_SQ64_KEY_R5:
        case SB2_SQ64_KEY_R4:
        case SB2_SQ64_KEY_R3:
            sb2_sq64_direct_into(
                sb2_squares_derive_fmix(key, addr), 1ULL, count, SB2_GEN_TABLE[gen].rounds, out);
            return;

        case SB2_NUM_GENS:
            return;
    }
}

static inline void sb2_x8_into(
    sb2_gen_id_t gen, const uint32_t keys[8], const uint32_t addrs[8], size_t count,
    uint32_t * restrict out_interleaved) {
    switch (gen) {
        case SB2_PHILOX_R10: sb2_philox4x32_r_x8_into(keys, addrs, count, 10, out_interleaved); return;
        case SB2_PHILOX_R9:  sb2_philox4x32_r_x8_into(keys, addrs, count,  9, out_interleaved); return;
        case SB2_PHILOX_R8:  sb2_philox4x32_r_x8_into(keys, addrs, count,  8, out_interleaved); return;
        case SB2_PHILOX_R7:  sb2_philox4x32_r_x8_into(keys, addrs, count,  7, out_interleaved); return;
        case SB2_PHILOX_R6:  sb2_philox4x32_r_x8_into(keys, addrs, count,  6, out_interleaved); return;
        case SB2_PHILOX_R5:  sb2_philox4x32_r_x8_into(keys, addrs, count,  5, out_interleaved); return;
        case SB2_PHILOX_R4:  sb2_philox4x32_r_x8_into(keys, addrs, count,  4, out_interleaved); return;

        case SB2_CHACHA_R20: sb2_chacha_r_x8_into(keys, addrs, count, 20, out_interleaved); return;
        case SB2_CHACHA_R12: sb2_chacha_r_x8_into(keys, addrs, count, 12, out_interleaved); return;
        case SB2_CHACHA_R8:  sb2_chacha_r_x8_into(keys, addrs, count,  8, out_interleaved); return;
        case SB2_CHACHA_R6:  sb2_chacha_r_x8_into(keys, addrs, count,  6, out_interleaved); return;
        case SB2_CHACHA_R4:  sb2_chacha_r_x8_into(keys, addrs, count,  4, out_interleaved); return;
        case SB2_CHACHA_R3:  sb2_chacha_r_x8_into(keys, addrs, count,  3, out_interleaved); return;
        case SB2_CHACHA_R2:  sb2_chacha_r_x8_into(keys, addrs, count,  2, out_interleaved); return;

        case SB2_SQ32_CTR_R4:
        case SB2_SQ32_CTR_R3:
        case SB2_SQ32_CTR_R2: {
            uint64_t skeys[8], ctrs[8];
            for (int l = 0; l < 8; ++l) {
                skeys[l] = (count == 1u) ? SB2_WIDYNSKI_DEFAULT_KEY : sb2_widynski_valid_key(keys[l]);
                ctrs[l] = (count == 1u)
                    ? (((uint64_t)addrs[l] << 32) | (uint64_t)keys[l])
                    : (((uint64_t)addrs[l] << 32) | 1ULL);
            }
            sb2_sq32_direct_x8_into(skeys, ctrs, count, SB2_GEN_TABLE[gen].rounds, out_interleaved);
            return;
        }

        case SB2_SQ32_KEY_R4:
        case SB2_SQ32_KEY_R3:
        case SB2_SQ32_KEY_R2: {
            uint64_t skeys[8], ctrs[8];
            for (int l = 0; l < 8; ++l) {
                skeys[l] = sb2_squares_derive_fmix(keys[l], addrs[l]);
                ctrs[l] = 1ULL;
            }
            sb2_sq32_direct_x8_into(skeys, ctrs, count, SB2_GEN_TABLE[gen].rounds, out_interleaved);
            return;
        }

        case SB2_SQ32_RAWKEY_R4:
        case SB2_SQ32_RAWKEY_R3: {
            uint64_t skeys[8], ctrs[8];
            for (int l = 0; l < 8; ++l) {
                skeys[l] = sb2_squares_derive_rawkey(keys[l], addrs[l]);
                ctrs[l] = 1ULL;
            }
            sb2_sq32_direct_x8_into(skeys, ctrs, count, SB2_GEN_TABLE[gen].rounds, out_interleaved);
            return;
        }

        case SB2_SQ64_CTR_R5:
        case SB2_SQ64_CTR_R4:
        case SB2_SQ64_CTR_R3: {
            uint64_t skeys[8], ctrs[8];
            for (int l = 0; l < 8; ++l) {
                skeys[l] = (count == 1u) ? SB2_WIDYNSKI_DEFAULT_KEY : sb2_widynski_valid_key(keys[l]);
                ctrs[l] = (count == 1u)
                    ? (((uint64_t)addrs[l] << 32) | (uint64_t)keys[l])
                    : (((uint64_t)addrs[l] << 32) | 1ULL);
            }
            sb2_sq64_direct_x8_into(skeys, ctrs, count, SB2_GEN_TABLE[gen].rounds, out_interleaved);
            return;
        }

        case SB2_SQ64_KEY_R5:
        case SB2_SQ64_KEY_R4:
        case SB2_SQ64_KEY_R3: {
            uint64_t skeys[8], ctrs[8];
            for (int l = 0; l < 8; ++l) {
                skeys[l] = sb2_squares_derive_fmix(keys[l], addrs[l]);
                ctrs[l] = 1ULL;
            }
            sb2_sq64_direct_x8_into(skeys, ctrs, count, SB2_GEN_TABLE[gen].rounds, out_interleaved);
            return;
        }

        case SB2_NUM_GENS:
            return;
    }
}

#endif /* STAGE_B2_COMPETITORS_H */
