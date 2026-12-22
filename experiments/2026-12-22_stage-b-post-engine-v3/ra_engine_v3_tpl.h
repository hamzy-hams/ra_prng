// ra_engine_v3_tpl.h
// Parametric XAG-Optimized 3-Stage On-The-Fly Stateful Engine Prototype for ra_core v3 (C6_L2_R9).
// Post-B2 Experiment on branch exp/v3-fundamental (src/ra_core/ untouched).
//
// Required macros before #include:
//   RA_V3_PFX    : identifier prefix (e.g., ra_v3_n256_q4)
//   RA_V3_N      : 256, 32, 4, or 1
//   RA_V3_BUF    : 0 for compact 4-word qbuf[4] Stage 2; 1 for full cycle block_buf[RA_V3_N] (valid when RA_V3_N >= 32)

#ifndef RA_ENGINE_V3_SHARED_PRIMITIVES
#define RA_ENGINE_V3_SHARED_PRIMITIVES

#include <limits.h>
#include <stdalign.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define RA_V3_GUARD_L  0x38916df4u
#define RA_V3_GUARD_M  0x6c26fc92u
#define RA_V3_GUARD_L2 0x3eb13b90u
#define RA_V3_GUARD_M2 0x392456deu
#define RA_V3_LIMBS    8

typedef uint32_t ra_v3_u32x8 __attribute__((vector_size(32)));

static inline __attribute__((always_inline)) uint32_t ra_v3_rot32(uint32_t n, uint32_t r) {
    uint32_t s = r & 31u;
    return (n << s) | (n >> ((-s) & 31u));
}

static inline __attribute__((always_inline)) uint32_t ra_v3_rot32_c(uint32_t n, uint32_t c) {
    return (n << c) | (n >> (32u - c));
}

static inline __attribute__((always_inline)) uint32_t ra_v3_fmix32(uint32_t h) {
    h ^= h >> 16;
    h *= 0x85ebca6bu;
    h ^= h >> 13;
    h *= 0xc2b2ae35u;
    h ^= h >> 16;
    return h;
}

static inline __attribute__((always_inline)) void ra_v3_derive_m_A3(
    uint32_t key, uint32_t addr_hi, uint32_t *step_m_out, uint32_t *k_mix_out) {
    uint32_t p_addr = 0x9e3779b1u * addr_hi;
    uint32_t u_m    = 0x06a0dd9bu * key + p_addr;
    uint32_t v_m    = p_addr ^ ra_v3_rot32(key, 17);
    uint32_t km_k   = ra_v3_fmix32(RA_V3_GUARD_M  ^ u_m);
    uint32_t km_p   = ra_v3_fmix32(RA_V3_GUARD_M2 ^ v_m);
    *k_mix_out  = km_k ^ ra_v3_rot32(km_p, 13);
    *step_m_out = (0x06a0dd9bu * (km_k + km_p)) | 1u;
}

static inline __attribute__((always_inline)) uint32_t ra_v3_derive_l_A3(
    uint32_t key, uint32_t addr_hi) {
    uint32_t p_addr = 0x85ebca77u * addr_hi;
    uint32_t u_l    = 0x9e3779b7u * key + p_addr;
    uint32_t v_l    = p_addr ^ ra_v3_rot32(key, 15);
    uint32_t kl_k   = ra_v3_fmix32(RA_V3_GUARD_L  ^ u_l);
    uint32_t kl_p   = ra_v3_fmix32(RA_V3_GUARD_L2 ^ v_l);
    return (0x9e3779b7u * (kl_k + kl_p)) | 1u;
}

static inline __attribute__((always_inline)) uint32_t ra_v3_scrambler_r9(uint32_t a, uint32_t b) {
    uint32_t u = a ^ (a >> 13);
    uint32_t c = ra_v3_rot32_c(u, 11u) ^ b;
    return c ^ (c >> 17);
}

static inline __attribute__((always_inline)) uint32_t ra_v3_weyl_fold_c6(const uint32_t wc[8]) {
    uint32_t f = wc[0]
               ^ ra_v3_rot32_c(wc[1],  5u)
               ^ ra_v3_rot32_c(wc[2], 11u)
               ^ ra_v3_rot32_c(wc[3], 17u);
    f ^= ra_v3_rot32_c(wc[4], 23u)
       ^ ra_v3_rot32_c(wc[5],  3u)
       ^ ra_v3_rot32_c(wc[6], 15u)
       ^ ra_v3_rot32_c(wc[7], 29u);
    return f;
}

static inline __attribute__((always_inline)) void ra_v3_weyl_step_c6(
    uint32_t wc[8], const uint32_t sc[8]) {
    uint64_t carry = 0ULL;
    for (int j = 0; j < 8; ++j) {
        uint64_t sum = (uint64_t)wc[j] + (uint64_t)sc[j] + carry;
        wc[j] = (uint32_t)sum;
        carry = sum >> 32;
    }
}

static inline __attribute__((always_inline)) void ra_v3_weyl_init_c6(
    uint32_t wc[8], uint32_t sc[8], uint32_t step_l, uint32_t k_mix) {
    sc[0] = step_l;
    wc[0] = step_l;
    for (int j = 1; j < 8; ++j) {
        sc[j] = ra_v3_fmix32(step_l ^ (k_mix  + (uint32_t)j * 0x9e3779b9u));
        wc[j] = ra_v3_fmix32(k_mix  ^ (step_l + (uint32_t)j * 0x85ebca6bu));
    }
}

static inline __attribute__((always_inline)) ra_v3_u32x8 ra_v3_rot32_x8(ra_v3_u32x8 n, ra_v3_u32x8 r) {
    ra_v3_u32x8 s = r & 31u;
    return (n << s) | (n >> ((32u - s) & 31u));
}

static inline __attribute__((always_inline)) ra_v3_u32x8 ra_v3_rot32_c_x8(ra_v3_u32x8 n, uint32_t c) {
    return (n << c) | (n >> (32u - c));
}

static inline __attribute__((always_inline)) ra_v3_u32x8 ra_v3_fmix32_x8(ra_v3_u32x8 h) {
    h ^= h >> 16;
    h *= 0x85ebca6bu;
    h ^= h >> 13;
    h *= 0xc2b2ae35u;
    h ^= h >> 16;
    return h;
}

static inline __attribute__((always_inline)) void ra_v3_derive_m_x8_A3(
    ra_v3_u32x8 key, ra_v3_u32x8 addr_hi, ra_v3_u32x8 *step_m_out, ra_v3_u32x8 *k_mix_out) {
    ra_v3_u32x8 p_addr = 0x9e3779b1u * addr_hi;
    ra_v3_u32x8 u_m    = 0x06a0dd9bu * key + p_addr;
    ra_v3_u32x8 v_m    = p_addr ^ ra_v3_rot32_c_x8(key, 17u);
    ra_v3_u32x8 km_k   = ra_v3_fmix32_x8(u_m ^ RA_V3_GUARD_M);
    ra_v3_u32x8 km_p   = ra_v3_fmix32_x8(v_m ^ RA_V3_GUARD_M2);
    *k_mix_out  = km_k ^ ra_v3_rot32_c_x8(km_p, 13u);
    *step_m_out = (0x06a0dd9bu * (km_k + km_p)) | 1u;
}

static inline __attribute__((always_inline)) ra_v3_u32x8 ra_v3_derive_l_x8_A3(
    ra_v3_u32x8 key, ra_v3_u32x8 addr_hi) {
    ra_v3_u32x8 p_addr = 0x85ebca77u * addr_hi;
    ra_v3_u32x8 u_l    = 0x9e3779b7u * key + p_addr;
    ra_v3_u32x8 v_l    = p_addr ^ ra_v3_rot32_c_x8(key, 15u);
    ra_v3_u32x8 kl_k   = ra_v3_fmix32_x8(u_l ^ RA_V3_GUARD_L);
    ra_v3_u32x8 kl_p   = ra_v3_fmix32_x8(v_l ^ RA_V3_GUARD_L2);
    return (0x9e3779b7u * (kl_k + kl_p)) | 1u;
}

static inline __attribute__((always_inline)) ra_v3_u32x8 ra_v3_weyl_fold_x8(const ra_v3_u32x8 wc[8]) {
    ra_v3_u32x8 f = wc[0]
                  ^ ra_v3_rot32_c_x8(wc[1],  5u)
                  ^ ra_v3_rot32_c_x8(wc[2], 11u)
                  ^ ra_v3_rot32_c_x8(wc[3], 17u);
    f ^= ra_v3_rot32_c_x8(wc[4], 23u)
       ^ ra_v3_rot32_c_x8(wc[5],  3u)
       ^ ra_v3_rot32_c_x8(wc[6], 15u)
       ^ ra_v3_rot32_c_x8(wc[7], 29u);
    return f;
}

static inline __attribute__((always_inline)) void ra_v3_weyl_step_x8(
    ra_v3_u32x8 wc[8], const ra_v3_u32x8 sc[8]) {
    ra_v3_u32x8 sum0 = wc[0] + sc[0];
    ra_v3_u32x8 carry = (ra_v3_u32x8)(sum0 < wc[0]) & 1u;
    wc[0] = sum0;
    for (int j = 1; j < 8; ++j) {
        ra_v3_u32x8 a = wc[j];
        ra_v3_u32x8 t = a + sc[j];
        ra_v3_u32x8 c1 = (ra_v3_u32x8)(t < a) & 1u;
        ra_v3_u32x8 u = t + carry;
        ra_v3_u32x8 c2 = (ra_v3_u32x8)(u < t) & 1u;
        wc[j] = u;
        carry = c1 | c2;
    }
}

static inline __attribute__((always_inline)) void ra_v3_weyl_init_x8(
    ra_v3_u32x8 wc[8], ra_v3_u32x8 sc[8], ra_v3_u32x8 step_l, ra_v3_u32x8 k_mix) {
    sc[0] = step_l;
    wc[0] = step_l;
    for (int j = 1; j < 8; ++j) {
        sc[j] = ra_v3_fmix32_x8(step_l ^ (k_mix  + (uint32_t)j * 0x9e3779b9u));
        wc[j] = ra_v3_fmix32_x8(k_mix  ^ (step_l + (uint32_t)j * 0x85ebca6bu));
    }
}

static inline __attribute__((always_inline)) ra_v3_u32x8 ra_v3_scrambler_x8(ra_v3_u32x8 a, ra_v3_u32x8 b) {
    ra_v3_u32x8 u = a ^ (a >> 13);
    ra_v3_u32x8 c = ra_v3_rot32_c_x8(u, 11u) ^ b;
    return c ^ (c >> 17);
}

static inline __attribute__((always_inline)) void ra_v3_store_x8(uint32_t *dst, ra_v3_u32x8 v) {
    memcpy(dst, &v, 32);
}

#define RA_V3_CAT2_(a, b) a##b
#define RA_V3_CAT2(a, b)  RA_V3_CAT2_(a, b)
#define RA_V3_FN(pfx, name) RA_V3_CAT2(pfx, _##name)

#endif // RA_ENGINE_V3_SHARED_PRIMITIVES

#if !defined(RA_V3_PFX) || !defined(RA_V3_N) || !defined(RA_V3_BUF)
#error "RA_V3_PFX, RA_V3_N, and RA_V3_BUF must be defined before including ra_engine_v3_tpl.h"
#endif

#if RA_V3_N == 256
#define RA_V3_LOG2_N 8u
#define RA_V3_CYC    255u
#define RA_V3_UNROLL 4
#elif RA_V3_N == 32
#define RA_V3_LOG2_N 5u
#define RA_V3_CYC    31u
#define RA_V3_UNROLL 4
#elif RA_V3_N == 4
#define RA_V3_LOG2_N 2u
#define RA_V3_CYC    3u
#define RA_V3_UNROLL 2
#elif RA_V3_N == 1
#define RA_V3_LOG2_N 0u
#define RA_V3_CYC    1u
#define RA_V3_UNROLL 2
#else
#error "Unsupported RA_V3_N (expected 256, 32, 4, or 1)"
#endif

#define V3_T      RA_V3_FN(RA_V3_PFX, engine_t)
#define V3_S      RA_V3_FN(RA_V3_PFX, engine_s)
#define V3_API(x) RA_V3_FN(RA_V3_PFX, x)

typedef struct V3_S V3_T;

// ============================================================================
// Stateless Buffer & AVX2 x8 Entry Points
// ============================================================================

static inline __attribute__((always_inline)) uint32_t V3_API(eval_k1)(uint32_t key, uint32_t addr_hi) {
    uint32_t step_m, k_mix;
    ra_v3_derive_m_A3(key, addr_hi, &step_m, &k_mix);
    uint32_t acc = step_m << RA_V3_LOG2_N;
    uint32_t m0  = ra_v3_rot32(acc, k_mix ^ (RA_V3_N - 1u));
    uint32_t a0  = m0 ^ (k_mix << 1);
    uint32_t s1  = k_mix + a0;
    return ra_v3_scrambler_r9(a0, s1 ^ m0);
}

static inline __attribute__((always_inline)) void V3_API(single_core_u4)(
    uint32_t step_m, uint32_t k_mix, size_t count, uint32_t * restrict out) {
#if RA_V3_N == 1
    (void)count;
    uint32_t m0 = ra_v3_rot32(step_m, k_mix);
    uint32_t a0 = m0 ^ (k_mix << 1);
    uint32_t s1 = k_mix + a0;
    out[0] = ra_v3_scrambler_r9(a0, s1 ^ m0);
#else
    uint32_t acc = step_m << RA_V3_LOG2_N;
    uint32_t s   = k_mix << 1;
    if (count == 1u) {
        uint32_t m0 = ra_v3_rot32(acc, k_mix ^ (RA_V3_N - 1u));
        uint32_t a0 = m0 ^ s;
        uint32_t s1 = k_mix + a0;
        out[0] = ra_v3_scrambler_r9(a0, s1 ^ m0);
        return;
    }
    if (count == 2u) {
        uint32_t m0 = ra_v3_rot32(acc,          k_mix ^ (RA_V3_N - 1u));
        uint32_t m1 = ra_v3_rot32(acc - step_m, k_mix ^ (RA_V3_N - 2u));
        uint32_t a0 = m0 ^ s;  uint32_t s1 = k_mix + a0; uint32_t b0 = s1 ^ m0;
        uint32_t a1 = m1 ^ s1; uint32_t s2 = k_mix + a1; uint32_t b1 = s2 ^ m1;
        out[0] = ra_v3_scrambler_r9(a0, b0);
        out[1] = ra_v3_scrambler_r9(a1, b1);
        return;
    }
    if (count == 3u) {
        uint32_t step_m2 = step_m << 1;
        uint32_t m0 = ra_v3_rot32(acc,           k_mix ^ (RA_V3_N - 1u));
        uint32_t m1 = ra_v3_rot32(acc - step_m,  k_mix ^ (RA_V3_N - 2u));
        uint32_t m2 = ra_v3_rot32(acc - step_m2, k_mix ^ (RA_V3_N - 3u));
        uint32_t a0 = m0 ^ s;  uint32_t s1 = k_mix + a0; uint32_t b0 = s1 ^ m0;
        uint32_t a1 = m1 ^ s1; uint32_t s2 = k_mix + a1; uint32_t b1 = s2 ^ m1;
        uint32_t a2 = m2 ^ s2; uint32_t s3 = k_mix + a2; uint32_t b2 = s3 ^ m2;
        out[0] = ra_v3_scrambler_r9(a0, b0);
        out[1] = ra_v3_scrambler_r9(a1, b1);
        out[2] = ra_v3_scrambler_r9(a2, b2);
        return;
    }
#if RA_V3_N >= 32
    uint32_t i = RA_V3_N - 1u;
    size_t rem = count;
    uint32_t step_m2 = step_m << 1;
    uint32_t step_m3 = step_m2 + step_m;
    uint32_t step_m4 = step_m << 2;
    while (rem >= 4u) {
        uint32_t m0 = ra_v3_rot32(acc,           k_mix ^ i);
        uint32_t m1 = ra_v3_rot32(acc - step_m,  k_mix ^ (i - 1u));
        uint32_t m2 = ra_v3_rot32(acc - step_m2, k_mix ^ (i - 2u));
        uint32_t m3 = ra_v3_rot32(acc - step_m3, k_mix ^ (i - 3u));
        uint32_t a0 = m0 ^ s;  uint32_t s1 = k_mix + a0; uint32_t b0 = s1 ^ m0;
        uint32_t a1 = m1 ^ s1; uint32_t s2 = k_mix + a1; uint32_t b1 = s2 ^ m1;
        uint32_t a2 = m2 ^ s2; uint32_t s3 = k_mix + a2; uint32_t b2 = s3 ^ m2;
        uint32_t a3 = m3 ^ s3; s           = k_mix + a3; uint32_t b3 = s  ^ m3;
        out[0] = ra_v3_scrambler_r9(a0, b0);
        out[1] = ra_v3_scrambler_r9(a1, b1);
        out[2] = ra_v3_scrambler_r9(a2, b2);
        out[3] = ra_v3_scrambler_r9(a3, b3);
        out += 4; acc -= step_m4; i -= 4u; rem -= 4u;
    }
    if (rem >= 2u) {
        uint32_t m0 = ra_v3_rot32(acc,          k_mix ^ i);
        uint32_t m1 = ra_v3_rot32(acc - step_m, k_mix ^ (i - 1u));
        uint32_t a0 = m0 ^ s;  uint32_t s1 = k_mix + a0; uint32_t b0 = s1 ^ m0;
        uint32_t a1 = m1 ^ s1; s           = k_mix + a1; uint32_t b1 = s  ^ m1;
        out[0] = ra_v3_scrambler_r9(a0, b0);
        out[1] = ra_v3_scrambler_r9(a1, b1);
        out += 2; acc -= step_m2; i -= 2u; rem -= 2u;
    }
    if (rem == 1u) {
        uint32_t m0 = ra_v3_rot32(acc, k_mix ^ i);
        uint32_t a0 = m0 ^ s;
        uint32_t s1 = k_mix + a0;
        out[0] = ra_v3_scrambler_r9(a0, s1 ^ m0);
    }
#endif
#endif
}

static __attribute__((noinline)) int V3_API(singleblock_into)(
    uint32_t key, uint32_t addr_hi, size_t rng, uint32_t *out) {
    if (rng == 0u) return 0;
    if (out == NULL || rng > (size_t)RA_V3_CYC) return -1;
    uint32_t step_m, k_mix;
    ra_v3_derive_m_A3(key, addr_hi, &step_m, &k_mix);
    V3_API(single_core_u4)(step_m, k_mix, rng, out);
    return 0;
}

static __attribute__((noinline)) void V3_API(orbit_into)(
    uint32_t key, uint32_t addr_hi, size_t count, uint32_t * restrict out) {
    if (count == 0u) return;
    uint32_t step_m, k_mix;
    ra_v3_derive_m_A3(key, addr_hi, &step_m, &k_mix);
    if (count <= (size_t)RA_V3_CYC) {
        V3_API(single_core_u4)(step_m, k_mix, count, out);
        return;
    }

    uint32_t step_l = ra_v3_derive_l_A3(key, addr_hi);
    uint32_t wc[8], sc[8];
    ra_v3_weyl_init_c6(wc, sc, step_l, k_mix);
    uint32_t cons = k_mix;

#if RA_V3_N == 1
    uint32_t m0 = ra_v3_rot32(step_m, k_mix);
    uint32_t step_l2 = step_l << 1;
    size_t n_full = count - 1u;
    for (size_t cy = 0u; cy < n_full; ++cy) {
        uint32_t s = cons << 1;
        uint32_t a = m0 ^ s;
        s = cons + a;
        uint32_t wl = ra_v3_weyl_fold_c6(wc);
        uint32_t c  = ra_v3_scrambler_r9(a, s ^ m0);
        *out++ = c;
        uint32_t li = ra_v3_rot32_c((wl + step_l) ^ cons, 13u);
        uint32_t l0 = wl + step_l2;
        ra_v3_weyl_step_c6(wc, sc);
        m0 += li + l0;
        cons ^= (c + s + l0);
    }
    uint32_t s = cons << 1;
    uint32_t a = m0 ^ s;
    s = cons + a;
    *out = ra_v3_scrambler_r9(a, s ^ m0);

#elif RA_V3_N == 4
    uint32_t step_l2 = step_l << 1;
    uint32_t step_l3 = step_l2 + step_l;
    uint32_t step_l4 = step_l << 2;
    uint32_t acc3 = step_m << 2;
    uint32_t m3 = ra_v3_rot32(acc3,          k_mix ^ 3u);
    uint32_t m2 = ra_v3_rot32(acc3 - step_m, k_mix ^ 2u);
    uint32_t m1 = ra_v3_rot32(step_m << 1,   k_mix ^ 1u);
    size_t n_full = (count - 1u) / 3u;
    size_t rem    = count - n_full * 3u;
    for (size_t cy = 0u; cy < n_full; ++cy) {
        uint32_t s0 = cons << 1;
        uint32_t a0 = m3 ^ s0; uint32_t s1 = cons + a0; uint32_t b0 = s1 ^ m3;
        uint32_t a1 = m2 ^ s1; uint32_t s2 = cons + a1; uint32_t b1 = s2 ^ m2;
        uint32_t a2 = m1 ^ s2; uint32_t s3 = cons + a2; uint32_t b2 = s3 ^ m1;
        uint32_t wl = ra_v3_weyl_fold_c6(wc);
        uint32_t c0 = ra_v3_scrambler_r9(a0, b0);
        uint32_t c1 = ra_v3_scrambler_r9(a1, b1);
        uint32_t c2 = ra_v3_scrambler_r9(a2, b2);
        out[0] = c0; out[1] = c1; out[2] = c2; out += 3;
        uint32_t l0_term = wl + step_l4;
        m3 += ra_v3_rot32_c((wl + step_l)  ^ cons, 13u);
        m2 += ra_v3_rot32_c((wl + step_l2) ^ c0,   13u);
        m1 += ra_v3_rot32_c((wl + step_l3) ^ c1,   13u);
        ra_v3_weyl_step_c6(wc, sc);
        cons ^= (c2 + s3 + l0_term);
    }
    uint32_t s0 = cons << 1;
    uint32_t a0 = m3 ^ s0; uint32_t s1 = cons + a0;
    out[0] = ra_v3_scrambler_r9(a0, s1 ^ m3);
    if (rem >= 2u) {
        uint32_t a1 = m2 ^ s1; uint32_t s2 = cons + a1;
        out[1] = ra_v3_scrambler_r9(a1, s2 ^ m2);
        if (rem == 3u) {
            uint32_t a2 = m1 ^ s2; uint32_t s3 = cons + a2;
            out[2] = ra_v3_scrambler_r9(a2, s3 ^ m1);
        }
    }

#else // RA_V3_N in {256, 32}
    alignas(64) uint32_t M[RA_V3_N];
    uint32_t step_l2 = step_l << 1;
    uint32_t step_l3 = step_l2 + step_l;
    uint32_t step_l4 = step_l << 2;
    size_t n_full = (count - 1u) / RA_V3_CYC;
    size_t rem    = count - n_full * RA_V3_CYC;

    // Fused Cycle 1 (u4)
    {
        uint32_t s = cons << 1;
        uint32_t wl = ra_v3_weyl_fold_c6(wc);
        uint32_t c_prev = cons;
        uint32_t acc = step_m << RA_V3_LOG2_N;
        uint32_t step_m2 = step_m << 1;
        uint32_t step_m3 = step_m2 + step_m;
        uint32_t step_m4 = step_m << 2;
        for (uint32_t i = RA_V3_N - 1u; i >= 7u; i -= 4u) {
            uint32_t m0 = ra_v3_rot32(acc,           k_mix ^ i);
            uint32_t m1 = ra_v3_rot32(acc - step_m,  k_mix ^ (i - 1u));
            uint32_t m2 = ra_v3_rot32(acc - step_m2, k_mix ^ (i - 2u));
            uint32_t m3 = ra_v3_rot32(acc - step_m3, k_mix ^ (i - 3u));
            acc -= step_m4;
            uint32_t a0 = m0 ^ s;  uint32_t s1 = cons + a0; uint32_t b0 = s1 ^ m0;
            uint32_t a1 = m1 ^ s1; uint32_t s2 = cons + a1; uint32_t b1 = s2 ^ m1;
            uint32_t a2 = m2 ^ s2; uint32_t s3 = cons + a2; uint32_t b2 = s3 ^ m2;
            uint32_t a3 = m3 ^ s3; s           = cons + a3; uint32_t b3 = s  ^ m3;
            uint32_t c0 = ra_v3_scrambler_r9(a0, b0);
            uint32_t c1 = ra_v3_scrambler_r9(a1, b1);
            uint32_t c2 = ra_v3_scrambler_r9(a2, b2);
            uint32_t c3 = ra_v3_scrambler_r9(a3, b3);
            out[0] = c0; out[1] = c1; out[2] = c2; out[3] = c3;
            out += 4;
            M[i]      = m0 + ra_v3_rot32_c((wl + step_l)  ^ c_prev, 13u);
            M[i - 1u] = m1 + ra_v3_rot32_c((wl + step_l2) ^ c0,     13u);
            M[i - 2u] = m2 + ra_v3_rot32_c((wl + step_l3) ^ c1,     13u);
            M[i - 3u] = m3 + ra_v3_rot32_c((wl + step_l4) ^ c2,     13u);
            c_prev = c3;
            wl += step_l4;
        }
        uint32_t m0 = ra_v3_rot32(acc,           k_mix ^ 3u);
        uint32_t m1 = ra_v3_rot32(acc - step_m,  k_mix ^ 2u);
        uint32_t m2 = ra_v3_rot32(acc - step_m2, k_mix ^ 1u);
        uint32_t a0 = m0 ^ s;  uint32_t s1 = cons + a0; uint32_t b0 = s1 ^ m0;
        uint32_t a1 = m1 ^ s1; uint32_t s2 = cons + a1; uint32_t b1 = s2 ^ m1;
        uint32_t a2 = m2 ^ s2; s           = cons + a2; uint32_t b2 = s  ^ m2;
        uint32_t c0 = ra_v3_scrambler_r9(a0, b0);
        uint32_t c1 = ra_v3_scrambler_r9(a1, b1);
        uint32_t c2 = ra_v3_scrambler_r9(a2, b2);
        out[0] = c0; out[1] = c1; out[2] = c2; out += 3;
        uint32_t l0_term = wl + step_l4;
        M[3] = m0 + ra_v3_rot32_c((wl + step_l)  ^ c_prev, 13u);
        M[2] = m1 + ra_v3_rot32_c((wl + step_l2) ^ c0,     13u);
        M[1] = m2 + ra_v3_rot32_c((wl + step_l3) ^ c1,     13u);
        ra_v3_weyl_step_c6(wc, sc);
        cons ^= (c2 + s + l0_term);
    }

    // Steady-State Full Cycles
    for (size_t cy = 1u; cy < n_full; ++cy) {
        uint32_t s = cons << 1;
        uint32_t wl = ra_v3_weyl_fold_c6(wc);
        uint32_t c_prev = cons;
        for (uint32_t i = RA_V3_N - 1u; i >= 7u; i -= 4u) {
            uint32_t m0 = M[i], m1 = M[i - 1u], m2 = M[i - 2u], m3 = M[i - 3u];
            uint32_t a0 = m0 ^ s;  uint32_t s1 = cons + a0; uint32_t b0 = s1 ^ m0;
            uint32_t a1 = m1 ^ s1; uint32_t s2 = cons + a1; uint32_t b1 = s2 ^ m1;
            uint32_t a2 = m2 ^ s2; uint32_t s3 = cons + a2; uint32_t b2 = s3 ^ m2;
            uint32_t a3 = m3 ^ s3; s           = cons + a3; uint32_t b3 = s  ^ m3;
            uint32_t c0 = ra_v3_scrambler_r9(a0, b0);
            uint32_t c1 = ra_v3_scrambler_r9(a1, b1);
            uint32_t c2 = ra_v3_scrambler_r9(a2, b2);
            uint32_t c3 = ra_v3_scrambler_r9(a3, b3);
            out[0] = c0; out[1] = c1; out[2] = c2; out[3] = c3;
            out += 4;
            M[i]      = m0 + ra_v3_rot32_c((wl + step_l)  ^ c_prev, 13u);
            M[i - 1u] = m1 + ra_v3_rot32_c((wl + step_l2) ^ c0,     13u);
            M[i - 2u] = m2 + ra_v3_rot32_c((wl + step_l3) ^ c1,     13u);
            M[i - 3u] = m3 + ra_v3_rot32_c((wl + step_l4) ^ c2,     13u);
            c_prev = c3;
            wl += step_l4;
        }
        uint32_t m0 = M[3], m1 = M[2], m2 = M[1];
        uint32_t a0 = m0 ^ s;  uint32_t s1 = cons + a0; uint32_t b0 = s1 ^ m0;
        uint32_t a1 = m1 ^ s1; uint32_t s2 = cons + a1; uint32_t b1 = s2 ^ m1;
        uint32_t a2 = m2 ^ s2; s           = cons + a2; uint32_t b2 = s  ^ m2;
        uint32_t c0 = ra_v3_scrambler_r9(a0, b0);
        uint32_t c1 = ra_v3_scrambler_r9(a1, b1);
        uint32_t c2 = ra_v3_scrambler_r9(a2, b2);
        out[0] = c0; out[1] = c1; out[2] = c2; out += 3;
        uint32_t l0_term = wl + step_l4;
        M[3] = m0 + ra_v3_rot32_c((wl + step_l)  ^ c_prev, 13u);
        M[2] = m1 + ra_v3_rot32_c((wl + step_l2) ^ c0,     13u);
        M[1] = m2 + ra_v3_rot32_c((wl + step_l3) ^ c1,     13u);
        ra_v3_weyl_step_c6(wc, sc);
        cons ^= (c2 + s + l0_term);
    }

    // Final Tail (1 <= rem <= RA_V3_CYC)
    {
        uint32_t s = cons << 1;
        uint32_t i = RA_V3_N - 1u;
        while (rem >= 4u) {
            uint32_t m0 = M[i], m1 = M[i - 1u], m2 = M[i - 2u], m3 = M[i - 3u];
            uint32_t a0 = m0 ^ s;  uint32_t s1 = cons + a0; uint32_t b0 = s1 ^ m0;
            uint32_t a1 = m1 ^ s1; uint32_t s2 = cons + a1; uint32_t b1 = s2 ^ m1;
            uint32_t a2 = m2 ^ s2; uint32_t s3 = cons + a2; uint32_t b2 = s3 ^ m2;
            uint32_t a3 = m3 ^ s3; s           = cons + a3; uint32_t b3 = s  ^ m3;
            out[0] = ra_v3_scrambler_r9(a0, b0);
            out[1] = ra_v3_scrambler_r9(a1, b1);
            out[2] = ra_v3_scrambler_r9(a2, b2);
            out[3] = ra_v3_scrambler_r9(a3, b3);
            out += 4; i -= 4u; rem -= 4u;
        }
        if (rem >= 2u) {
            uint32_t m0 = M[i], m1 = M[i - 1u];
            uint32_t a0 = m0 ^ s;  uint32_t s1 = cons + a0; uint32_t b0 = s1 ^ m0;
            uint32_t a1 = m1 ^ s1; s           = cons + a1; uint32_t b1 = s  ^ m1;
            out[0] = ra_v3_scrambler_r9(a0, b0);
            out[1] = ra_v3_scrambler_r9(a1, b1);
            out += 2; i -= 2u; rem -= 2u;
        }
        if (rem == 1u) {
            uint32_t m0 = M[i];
            uint32_t a0 = m0 ^ s;
            uint32_t s1 = cons + a0;
            out[0] = ra_v3_scrambler_r9(a0, s1 ^ m0);
        }
    }
#endif
}

static inline void V3_API(default_into)(uint32_t key, uint32_t addr_hi, uint32_t *out, size_t rng) {
    V3_API(orbit_into)(key, addr_hi, rng, out);
}

// AVX2 8-Lane Singleblock & Multi-Cycle Orbit
static inline __attribute__((always_inline)) void V3_API(single_x8_core_u4)(
    ra_v3_u32x8 step_m, ra_v3_u32x8 k_mix, size_t count, uint32_t * restrict out) {
#if RA_V3_N == 1
    (void)count;
    ra_v3_u32x8 m0 = ra_v3_rot32_x8(step_m, k_mix);
    ra_v3_u32x8 a0 = m0 ^ (k_mix << 1);
    ra_v3_u32x8 s1 = k_mix + a0;
    ra_v3_store_x8(out, ra_v3_scrambler_x8(a0, s1 ^ m0));
#else
    ra_v3_u32x8 acc = step_m << RA_V3_LOG2_N;
    ra_v3_u32x8 s   = k_mix << 1;
    if (count == 1u) {
        ra_v3_u32x8 m0 = ra_v3_rot32_x8(acc, k_mix ^ (RA_V3_N - 1u));
        ra_v3_u32x8 a0 = m0 ^ s;
        ra_v3_u32x8 s1 = k_mix + a0;
        ra_v3_store_x8(out, ra_v3_scrambler_x8(a0, s1 ^ m0));
        return;
    }
    if (count == 2u) {
        ra_v3_u32x8 m0 = ra_v3_rot32_x8(acc,          k_mix ^ (RA_V3_N - 1u));
        ra_v3_u32x8 m1 = ra_v3_rot32_x8(acc - step_m, k_mix ^ (RA_V3_N - 2u));
        ra_v3_u32x8 a0 = m0 ^ s;  ra_v3_u32x8 s1 = k_mix + a0; ra_v3_u32x8 b0 = s1 ^ m0;
        ra_v3_u32x8 a1 = m1 ^ s1; ra_v3_u32x8 s2 = k_mix + a1; ra_v3_u32x8 b1 = s2 ^ m1;
        ra_v3_store_x8(out,      ra_v3_scrambler_x8(a0, b0));
        ra_v3_store_x8(out + 8,  ra_v3_scrambler_x8(a1, b1));
        return;
    }
    if (count == 3u) {
        ra_v3_u32x8 step_m2 = step_m << 1;
        ra_v3_u32x8 m0 = ra_v3_rot32_x8(acc,           k_mix ^ (RA_V3_N - 1u));
        ra_v3_u32x8 m1 = ra_v3_rot32_x8(acc - step_m,  k_mix ^ (RA_V3_N - 2u));
        ra_v3_u32x8 m2 = ra_v3_rot32_x8(acc - step_m2, k_mix ^ (RA_V3_N - 3u));
        ra_v3_u32x8 a0 = m0 ^ s;  ra_v3_u32x8 s1 = k_mix + a0; ra_v3_u32x8 b0 = s1 ^ m0;
        ra_v3_u32x8 a1 = m1 ^ s1; ra_v3_u32x8 s2 = k_mix + a1; ra_v3_u32x8 b1 = s2 ^ m1;
        ra_v3_u32x8 a2 = m2 ^ s2; ra_v3_u32x8 s3 = k_mix + a2; ra_v3_u32x8 b2 = s3 ^ m2;
        ra_v3_store_x8(out,      ra_v3_scrambler_x8(a0, b0));
        ra_v3_store_x8(out + 8,  ra_v3_scrambler_x8(a1, b1));
        ra_v3_store_x8(out + 16, ra_v3_scrambler_x8(a2, b2));
        return;
    }
#if RA_V3_N >= 32
    uint32_t i = RA_V3_N - 1u;
    size_t rem = count;
    ra_v3_u32x8 step_m2 = step_m << 1;
    ra_v3_u32x8 step_m3 = step_m2 + step_m;
    ra_v3_u32x8 step_m4 = step_m << 2;
    while (rem >= 4u) {
        ra_v3_u32x8 m0 = ra_v3_rot32_x8(acc,           k_mix ^ i);
        ra_v3_u32x8 m1 = ra_v3_rot32_x8(acc - step_m,  k_mix ^ (i - 1u));
        ra_v3_u32x8 m2 = ra_v3_rot32_x8(acc - step_m2, k_mix ^ (i - 2u));
        ra_v3_u32x8 m3 = ra_v3_rot32_x8(acc - step_m3, k_mix ^ (i - 3u));
        ra_v3_u32x8 a0 = m0 ^ s;  ra_v3_u32x8 s1 = k_mix + a0; ra_v3_u32x8 b0 = s1 ^ m0;
        ra_v3_u32x8 a1 = m1 ^ s1; ra_v3_u32x8 s2 = k_mix + a1; ra_v3_u32x8 b1 = s2 ^ m1;
        ra_v3_u32x8 a2 = m2 ^ s2; ra_v3_u32x8 s3 = k_mix + a2; ra_v3_u32x8 b2 = s3 ^ m2;
        ra_v3_u32x8 a3 = m3 ^ s3; s               = k_mix + a3; ra_v3_u32x8 b3 = s  ^ m3;
        ra_v3_store_x8(out,      ra_v3_scrambler_x8(a0, b0));
        ra_v3_store_x8(out + 8,  ra_v3_scrambler_x8(a1, b1));
        ra_v3_store_x8(out + 16, ra_v3_scrambler_x8(a2, b2));
        ra_v3_store_x8(out + 24, ra_v3_scrambler_x8(a3, b3));
        out += 32; acc -= step_m4; i -= 4u; rem -= 4u;
    }
    if (rem >= 2u) {
        ra_v3_u32x8 m0 = ra_v3_rot32_x8(acc,          k_mix ^ i);
        ra_v3_u32x8 m1 = ra_v3_rot32_x8(acc - step_m, k_mix ^ (i - 1u));
        ra_v3_u32x8 a0 = m0 ^ s;  ra_v3_u32x8 s1 = k_mix + a0; ra_v3_u32x8 b0 = s1 ^ m0;
        ra_v3_u32x8 a1 = m1 ^ s1; s               = k_mix + a1; ra_v3_u32x8 b1 = s  ^ m1;
        ra_v3_store_x8(out,     ra_v3_scrambler_x8(a0, b0));
        ra_v3_store_x8(out + 8, ra_v3_scrambler_x8(a1, b1));
        out += 16; acc -= step_m2; i -= 2u; rem -= 2u;
    }
    if (rem == 1u) {
        ra_v3_u32x8 m0 = ra_v3_rot32_x8(acc, k_mix ^ i);
        ra_v3_u32x8 a0 = m0 ^ s;
        ra_v3_u32x8 s1 = k_mix + a0;
        ra_v3_store_x8(out, ra_v3_scrambler_x8(a0, s1 ^ m0));
    }
#endif
#endif
}

static __attribute__((noinline)) int V3_API(singleblock_x8_into)(
    const uint32_t keys[8], const uint32_t addr_his[8], size_t rng, uint32_t *out_interleaved) {
    if (rng == 0u) return 0;
    if (!keys || !addr_his || !out_interleaved || rng > (size_t)RA_V3_CYC) return -1;
    ra_v3_u32x8 vkey, vaddr, step_m, k_mix;
    memcpy(&vkey, keys, 32);
    memcpy(&vaddr, addr_his, 32);
    ra_v3_derive_m_x8_A3(vkey, vaddr, &step_m, &k_mix);
    V3_API(single_x8_core_u4)(step_m, k_mix, rng, out_interleaved);
    return 0;
}

static __attribute__((noinline)) int V3_API(orbit_x8_into)(
    const uint32_t keys[8], const uint32_t addr_his[8], size_t count, uint32_t * restrict out) {
    if (count == 0u) return 0;
    if (!keys || !addr_his || !out) return -1;
    ra_v3_u32x8 vkey, vaddr, step_m, k_mix;
    memcpy(&vkey, keys, 32);
    memcpy(&vaddr, addr_his, 32);
    ra_v3_derive_m_x8_A3(vkey, vaddr, &step_m, &k_mix);
    if (count <= (size_t)RA_V3_CYC) {
        V3_API(single_x8_core_u4)(step_m, k_mix, count, out);
        return 0;
    }

    ra_v3_u32x8 step_l = ra_v3_derive_l_x8_A3(vkey, vaddr);
    ra_v3_u32x8 wc[8], sc[8];
    ra_v3_weyl_init_x8(wc, sc, step_l, k_mix);
    ra_v3_u32x8 cons = k_mix;

#if RA_V3_N == 1
    ra_v3_u32x8 m0 = ra_v3_rot32_x8(step_m, k_mix);
    ra_v3_u32x8 step_l2 = step_l << 1;
    size_t n_full = count - 1u;
    for (size_t cy = 0u; cy < n_full; ++cy) {
        ra_v3_u32x8 s = cons << 1;
        ra_v3_u32x8 a = m0 ^ s;
        s = cons + a;
        ra_v3_u32x8 wl = ra_v3_weyl_fold_x8(wc);
        ra_v3_u32x8 c  = ra_v3_scrambler_x8(a, s ^ m0);
        ra_v3_store_x8(out, c);
        out += 8;
        ra_v3_u32x8 li = ra_v3_rot32_c_x8((wl + step_l) ^ cons, 13u);
        ra_v3_u32x8 l0 = wl + step_l2;
        ra_v3_weyl_step_x8(wc, sc);
        m0 += li + l0;
        cons ^= (c + s + l0);
    }
    ra_v3_u32x8 s = cons << 1;
    ra_v3_u32x8 a = m0 ^ s;
    s = cons + a;
    ra_v3_store_x8(out, ra_v3_scrambler_x8(a, s ^ m0));

#elif RA_V3_N == 4
    ra_v3_u32x8 step_l2 = step_l << 1;
    ra_v3_u32x8 step_l3 = step_l2 + step_l;
    ra_v3_u32x8 step_l4 = step_l << 2;
    ra_v3_u32x8 acc3 = step_m << 2;
    ra_v3_u32x8 m3 = ra_v3_rot32_x8(acc3,          k_mix ^ 3u);
    ra_v3_u32x8 m2 = ra_v3_rot32_x8(acc3 - step_m, k_mix ^ 2u);
    ra_v3_u32x8 m1 = ra_v3_rot32_x8(step_m << 1,   k_mix ^ 1u);
    size_t n_full = (count - 1u) / 3u;
    size_t rem    = count - n_full * 3u;
    for (size_t cy = 0u; cy < n_full; ++cy) {
        ra_v3_u32x8 s0 = cons << 1;
        ra_v3_u32x8 a0 = m3 ^ s0; ra_v3_u32x8 s1 = cons + a0; ra_v3_u32x8 b0 = s1 ^ m3;
        ra_v3_u32x8 a1 = m2 ^ s1; ra_v3_u32x8 s2 = cons + a1; ra_v3_u32x8 b1 = s2 ^ m2;
        ra_v3_u32x8 a2 = m1 ^ s2; ra_v3_u32x8 s3 = cons + a2; ra_v3_u32x8 b2 = s3 ^ m1;
        ra_v3_u32x8 wl = ra_v3_weyl_fold_x8(wc);
        ra_v3_u32x8 c0 = ra_v3_scrambler_x8(a0, b0);
        ra_v3_u32x8 c1 = ra_v3_scrambler_x8(a1, b1);
        ra_v3_u32x8 c2 = ra_v3_scrambler_x8(a2, b2);
        ra_v3_store_x8(out,      c0);
        ra_v3_store_x8(out + 8,  c1);
        ra_v3_store_x8(out + 16, c2);
        out += 24;
        ra_v3_u32x8 l0_term = wl + step_l4;
        m3 += ra_v3_rot32_c_x8((wl + step_l)  ^ cons, 13u);
        m2 += ra_v3_rot32_c_x8((wl + step_l2) ^ c0,   13u);
        m1 += ra_v3_rot32_c_x8((wl + step_l3) ^ c1,   13u);
        ra_v3_weyl_step_x8(wc, sc);
        cons ^= (c2 + s3 + l0_term);
    }
    ra_v3_u32x8 s0 = cons << 1;
    ra_v3_u32x8 a0 = m3 ^ s0; ra_v3_u32x8 s1 = cons + a0;
    ra_v3_store_x8(out, ra_v3_scrambler_x8(a0, s1 ^ m3));
    if (rem >= 2u) {
        ra_v3_u32x8 a1 = m2 ^ s1; ra_v3_u32x8 s2 = cons + a1;
        ra_v3_store_x8(out + 8, ra_v3_scrambler_x8(a1, s2 ^ m2));
        if (rem == 3u) {
            ra_v3_u32x8 a2 = m1 ^ s2; ra_v3_u32x8 s3 = cons + a2;
            ra_v3_store_x8(out + 16, ra_v3_scrambler_x8(a2, s3 ^ m1));
        }
    }

#else // RA_V3_N in {256, 32}
    alignas(32) ra_v3_u32x8 M[RA_V3_N];
    ra_v3_u32x8 step_l2 = step_l << 1;
    ra_v3_u32x8 step_l3 = step_l2 + step_l;
    ra_v3_u32x8 step_l4 = step_l << 2;
    size_t n_full = (count - 1u) / RA_V3_CYC;
    size_t rem    = count - n_full * RA_V3_CYC;
    {
        ra_v3_u32x8 s = cons << 1;
        ra_v3_u32x8 wl = ra_v3_weyl_fold_x8(wc);
        ra_v3_u32x8 c_prev = cons;
        ra_v3_u32x8 acc = step_m << RA_V3_LOG2_N;
        ra_v3_u32x8 step_m2 = step_m << 1;
        ra_v3_u32x8 step_m3 = step_m2 + step_m;
        ra_v3_u32x8 step_m4 = step_m << 2;
        for (uint32_t i = RA_V3_N - 1u; i >= 7u; i -= 4u) {
            ra_v3_u32x8 m0 = ra_v3_rot32_x8(acc,           k_mix ^ i);
            ra_v3_u32x8 m1 = ra_v3_rot32_x8(acc - step_m,  k_mix ^ (i - 1u));
            ra_v3_u32x8 m2 = ra_v3_rot32_x8(acc - step_m2, k_mix ^ (i - 2u));
            ra_v3_u32x8 m3 = ra_v3_rot32_x8(acc - step_m3, k_mix ^ (i - 3u));
            acc -= step_m4;
            ra_v3_u32x8 a0 = m0 ^ s;  ra_v3_u32x8 s1 = cons + a0; ra_v3_u32x8 b0 = s1 ^ m0;
            ra_v3_u32x8 a1 = m1 ^ s1; ra_v3_u32x8 s2 = cons + a1; ra_v3_u32x8 b1 = s2 ^ m1;
            ra_v3_u32x8 a2 = m2 ^ s2; ra_v3_u32x8 s3 = cons + a2; ra_v3_u32x8 b2 = s3 ^ m2;
            ra_v3_u32x8 a3 = m3 ^ s3; s               = cons + a3; ra_v3_u32x8 b3 = s  ^ m3;
            ra_v3_u32x8 c0 = ra_v3_scrambler_x8(a0, b0);
            ra_v3_u32x8 c1 = ra_v3_scrambler_x8(a1, b1);
            ra_v3_u32x8 c2 = ra_v3_scrambler_x8(a2, b2);
            ra_v3_u32x8 c3 = ra_v3_scrambler_x8(a3, b3);
            ra_v3_store_x8(out,      c0);
            ra_v3_store_x8(out + 8,  c1);
            ra_v3_store_x8(out + 16, c2);
            ra_v3_store_x8(out + 24, c3);
            out += 32;
            M[i]      = m0 + ra_v3_rot32_c_x8((wl + step_l)  ^ c_prev, 13u);
            M[i - 1u] = m1 + ra_v3_rot32_c_x8((wl + step_l2) ^ c0,     13u);
            M[i - 2u] = m2 + ra_v3_rot32_c_x8((wl + step_l3) ^ c1,     13u);
            M[i - 3u] = m3 + ra_v3_rot32_c_x8((wl + step_l4) ^ c2,     13u);
            c_prev = c3;
            wl += step_l4;
        }
        ra_v3_u32x8 m0 = ra_v3_rot32_x8(acc,           k_mix ^ 3u);
        ra_v3_u32x8 m1 = ra_v3_rot32_x8(acc - step_m,  k_mix ^ 2u);
        ra_v3_u32x8 m2 = ra_v3_rot32_x8(acc - step_m2, k_mix ^ 1u);
        ra_v3_u32x8 a0 = m0 ^ s;  ra_v3_u32x8 s1 = k_mix + a0; ra_v3_u32x8 b0 = s1 ^ m0;
        ra_v3_u32x8 a1 = m1 ^ s1; ra_v3_u32x8 s2 = k_mix + a1; ra_v3_u32x8 b1 = s2 ^ m1;
        ra_v3_u32x8 a2 = m2 ^ s2; s               = cons + a2; ra_v3_u32x8 b2 = s  ^ m2;
        ra_v3_u32x8 c0 = ra_v3_scrambler_x8(a0, b0);
        ra_v3_u32x8 c1 = ra_v3_scrambler_x8(a1, b1);
        ra_v3_u32x8 c2 = ra_v3_scrambler_x8(a2, b2);
        ra_v3_store_x8(out,      c0);
        ra_v3_store_x8(out + 8,  c1);
        ra_v3_store_x8(out + 16, c2);
        out += 24;
        ra_v3_u32x8 l0_term = wl + step_l4;
        M[3] = m0 + ra_v3_rot32_c_x8((wl + step_l)  ^ c_prev, 13u);
        M[2] = m1 + ra_v3_rot32_c_x8((wl + step_l2) ^ c0,     13u);
        M[1] = m2 + ra_v3_rot32_c_x8((wl + step_l3) ^ c1,     13u);
        ra_v3_weyl_step_x8(wc, sc);
        cons ^= (c2 + s + l0_term);
    }
    for (size_t cy = 1u; cy < n_full; ++cy) {
        ra_v3_u32x8 s = cons << 1;
        ra_v3_u32x8 wl = ra_v3_weyl_fold_x8(wc);
        ra_v3_u32x8 c_prev = cons;
        for (uint32_t i = RA_V3_N - 1u; i >= 7u; i -= 4u) {
            ra_v3_u32x8 m0 = M[i], m1 = M[i - 1u], m2 = M[i - 2u], m3 = M[i - 3u];
            ra_v3_u32x8 a0 = m0 ^ s;  ra_v3_u32x8 s1 = cons + a0; ra_v3_u32x8 b0 = s1 ^ m0;
            ra_v3_u32x8 a1 = m1 ^ s1; ra_v3_u32x8 s2 = cons + a1; ra_v3_u32x8 b1 = s2 ^ m1;
            ra_v3_u32x8 a2 = m2 ^ s2; ra_v3_u32x8 s3 = cons + a2; ra_v3_u32x8 b2 = s3 ^ m2;
            ra_v3_u32x8 a3 = m3 ^ s3; s               = cons + a3; ra_v3_u32x8 b3 = s  ^ m3;
            ra_v3_u32x8 c0 = ra_v3_scrambler_x8(a0, b0);
            ra_v3_u32x8 c1 = ra_v3_scrambler_x8(a1, b1);
            ra_v3_u32x8 c2 = ra_v3_scrambler_x8(a2, b2);
            ra_v3_u32x8 c3 = ra_v3_scrambler_x8(a3, b3);
            ra_v3_store_x8(out,      c0);
            ra_v3_store_x8(out + 8,  c1);
            ra_v3_store_x8(out + 16, c2);
            ra_v3_store_x8(out + 24, c3);
            out += 32;
            M[i]      = m0 + ra_v3_rot32_c_x8((wl + step_l)  ^ c_prev, 13u);
            M[i - 1u] = m1 + ra_v3_rot32_c_x8((wl + step_l2) ^ c0,     13u);
            M[i - 2u] = m2 + ra_v3_rot32_c_x8((wl + step_l3) ^ c1,     13u);
            M[i - 3u] = m3 + ra_v3_rot32_c_x8((wl + step_l4) ^ c2,     13u);
            c_prev = c3;
            wl += step_l4;
        }
        ra_v3_u32x8 m0 = M[3], m1 = M[2], m2 = M[1];
        ra_v3_u32x8 a0 = m0 ^ s;  ra_v3_u32x8 s1 = cons + a0; ra_v3_u32x8 b0 = s1 ^ m0;
        ra_v3_u32x8 a1 = m1 ^ s1; ra_v3_u32x8 s2 = cons + a1; ra_v3_u32x8 b1 = s2 ^ m1;
        ra_v3_u32x8 a2 = m2 ^ s2; s               = cons + a2; ra_v3_u32x8 b2 = s  ^ m2;
        ra_v3_u32x8 c0 = ra_v3_scrambler_x8(a0, b0);
        ra_v3_u32x8 c1 = ra_v3_scrambler_x8(a1, b1);
        ra_v3_u32x8 c2 = ra_v3_scrambler_x8(a2, b2);
        ra_v3_store_x8(out,      c0);
        ra_v3_store_x8(out + 8,  c1);
        ra_v3_store_x8(out + 16, c2);
        out += 24;
        ra_v3_u32x8 l0_term = wl + step_l4;
        M[3] = m0 + ra_v3_rot32_c_x8((wl + step_l)  ^ c_prev, 13u);
        M[2] = m1 + ra_v3_rot32_c_x8((wl + step_l2) ^ c0,     13u);
        M[1] = m2 + ra_v3_rot32_c_x8((wl + step_l3) ^ c1,     13u);
        ra_v3_weyl_step_x8(wc, sc);
        cons ^= (c2 + s + l0_term);
    }
    {
        ra_v3_u32x8 s = cons << 1;
        uint32_t i = RA_V3_N - 1u;
        while (rem >= 4u) {
            ra_v3_u32x8 m0 = M[i], m1 = M[i - 1u], m2 = M[i - 2u], m3 = M[i - 3u];
            ra_v3_u32x8 a0 = m0 ^ s;  ra_v3_u32x8 s1 = cons + a0; ra_v3_u32x8 b0 = s1 ^ m0;
            ra_v3_u32x8 a1 = m1 ^ s1; ra_v3_u32x8 s2 = cons + a1; ra_v3_u32x8 b1 = s2 ^ m1;
            ra_v3_u32x8 a2 = m2 ^ s2; ra_v3_u32x8 s3 = cons + a2; ra_v3_u32x8 b2 = s3 ^ m2;
            ra_v3_u32x8 a3 = m3 ^ s3; s               = cons + a3; ra_v3_u32x8 b3 = s  ^ m3;
            ra_v3_store_x8(out,      ra_v3_scrambler_x8(a0, b0));
            ra_v3_store_x8(out + 8,  ra_v3_scrambler_x8(a1, b1));
            ra_v3_store_x8(out + 16, ra_v3_scrambler_x8(a2, b2));
            ra_v3_store_x8(out + 24, ra_v3_scrambler_x8(a3, b3));
            out += 32; i -= 4u; rem -= 4u;
        }
        if (rem >= 2u) {
            ra_v3_u32x8 m0 = M[i], m1 = M[i - 1u];
            ra_v3_u32x8 a0 = m0 ^ s;  ra_v3_u32x8 s1 = cons + a0; ra_v3_u32x8 b0 = s1 ^ m0;
            ra_v3_u32x8 a1 = m1 ^ s1; s               = cons + a1; ra_v3_u32x8 b1 = s  ^ m1;
            ra_v3_store_x8(out,     ra_v3_scrambler_x8(a0, b0));
            ra_v3_store_x8(out + 8, ra_v3_scrambler_x8(a1, b1));
            out += 16; i -= 2u; rem -= 2u;
        }
        if (rem == 1u) {
            ra_v3_u32x8 m0 = M[i];
            ra_v3_u32x8 a0 = m0 ^ s;
            ra_v3_u32x8 s1 = k_mix + a0;
            (void)s1;
            ra_v3_u32x8 s1_mc = cons + a0;
            ra_v3_store_x8(out, ra_v3_scrambler_x8(a0, s1_mc ^ m0));
        }
    }
#endif
    return 0;
}

static inline int V3_API(x8)(
    const uint32_t keys[8], const uint32_t addr_his[8], size_t rng, uint32_t *out_interleaved) {
    return V3_API(orbit_x8_into)(keys, addr_his, rng, out_interleaved);
}

static int V3_API(shuffle_indices)(uint32_t key, size_t n, uint32_t *out_indices) {
    if (n == 0u) return 0;
    if (out_indices == NULL) return -1;
#if SIZE_MAX > UINT32_MAX
    if (n > (size_t)UINT32_MAX) return -1;
#endif
    for (size_t i = 0u; i < n; ++i) out_indices[i] = (uint32_t)i;
    if (n < 2u) return 0;

    uint32_t block[RA_V3_CYC];
    uint32_t block_len = 0u, block_pos = 0u;
    uint64_t block_idx = 0ULL;
    for (size_t i = n - 1u; i > 0u; --i) {
        if (block_pos >= block_len) {
            block_len = (uint32_t)((i < (size_t)RA_V3_CYC) ? i : (size_t)RA_V3_CYC);
            uint32_t block_key = key + (uint32_t)(block_idx * 0x9E3779B9u);
            if (V3_API(singleblock_into)(block_key, 0u, block_len, block) != 0) return -1;
            block_pos = 0u;
            ++block_idx;
        }
        uint32_t word = block[block_pos++];
        size_t j = (size_t)(((uint64_t)word * (uint64_t)(i + 1u)) >> 32);
        uint32_t tmp = out_indices[i];
        out_indices[i] = out_indices[j];
        out_indices[j] = tmp;
    }
    return 0;
}

// ============================================================================
// Stateful 3-Stage On-The-Fly Engine (`ra_core_engine_t` v3 Prototype)
// ============================================================================
//
// Modes for RA_V3_N >= 32 (Even-K-Aligned Coupled u2 Stage 1 + u4 Stage 2):
//   mode 0 : Seeded lazy (0 words emitted; zero M[], wc[], sc[], step_l touched)
//   mode 1 : After K=1 (word #1 at i = N-1 emitted; 0 wasted words)
//   mode 2 : Stage 1 cached second word of coupled u2 pair (even K: 4, 6, ..., N-2)
//   mode 3 : Stage 1 active cursor `i_cur` in {N-3, N-5, ..., 3, 1, 0}
//            (i_cur >= 3 emits coupled u2 pair (i, i-1) at MD_2 = 31 = 15.5 MD/w;
//             i_cur == 1 emits word #N-1; i_cur == 0 triggers Stage 2 promotion on next draw)
//   mode 4 : Stage 2 multi-cycle steady-state:
//            - RA_V3_BUF == 0 (Q4): compact `qbuf[4]`, in-place u4 cursor over M[1..N-1]
//            - RA_V3_BUF == 1 (B256): full cycle `block_buf[RA_V3_N]` (255/31 words per refill)
//
// Modes for RA_V3_N == 4 (cyc = 3, scalar register M = {m3, m2, m1}):
//   mode 0 : Seeded lazy (pos = 0)
//   mode 1 : Stage 1 OTF prefix (1 <= pos <= 3; qbuf[0..1] holds remaining Cycle-1 words, no step_l/wc yet)
//   mode 4 : Stage 2 steady-state (3-word cycle cached in qbuf[0..2], it >= 2 cycles generated)
//
// Modes for RA_V3_N == 1 (cyc = 1, scalar register m0):
//   mode 0 : Seeded lazy (pos = 0)
//   mode 1 : After K=1 (pos = 1; step_l and wc/sc still deferred until K >= 2!)
//   mode 4 : Stage 2 steady-state (pos = it >= 2; step_l, wc/sc, m0, cons active)

struct __attribute__((aligned(64))) V3_S {
    uint32_t key;
    uint32_t addr_hi;
    uint32_t fork_seq;
    uint8_t  mode;
    uint8_t  qpos;
    uint8_t  qlen;
    uint8_t  pad0;

    uint32_t step_m;
    uint32_t cons;      // Stage 1: k_mix; Stage 2: running cycle constant
    uint32_t s;
    uint32_t step_l;

    uint64_t it;        // Completed/materialized cycles in Stage 2
    uint32_t wc[8];
    uint32_t sc[8];

#if RA_V3_N == 1
    uint32_t m0;
    uint32_t cached_word;
#elif RA_V3_N == 4
    uint32_t i_cur;
    uint32_t m1;
    uint32_t m2;
    uint32_t m3;
    uint32_t qbuf[3];
#elif RA_V3_BUF == 0
    uint32_t acc_m;
    uint32_t i_cur;
    uint32_t cached_word;
    uint32_t wl;
    uint32_t c_prev;
    uint32_t qbuf[4];
    uint32_t M[RA_V3_N];
#else
    uint32_t acc_m;
    uint32_t i_cur;
    uint32_t cached_word;
    uint32_t block_pos;
    uint32_t block_len;
    alignas(64) uint32_t M[RA_V3_N];
    uint32_t block_buf[RA_V3_N];
#endif
};

static inline size_t V3_API(engine_struct_size)(void) { return sizeof(V3_T); }

static V3_T *V3_API(engine_alloc)(void) {
    void *p = NULL;
    if (posix_memalign(&p, 64u, sizeof(V3_T)) != 0) return NULL;
    return (V3_T *)p;
}

static void V3_API(engine_free)(V3_T *e) {
    free(e);
}

static inline void V3_API(engine_init)(V3_T *e, uint32_t key, uint32_t addr_hi) {
    e->key      = key;
    e->addr_hi  = addr_hi;
    e->fork_seq = 0u;
    e->mode     = 0u;
}

static inline uint32_t V3_API(engine_key)(const V3_T *e) { return e->key; }
static inline uint32_t V3_API(engine_addr_hi)(const V3_T *e) { return e->addr_hi; }

#if RA_V3_N >= 32

// Execute one full fused Cycle 1 into M[1..N-1], advancing wc and cons to start of Cycle 2.
// If `emit_out` is non-NULL, also writes the `RA_V3_CYC` Cycle-1 words to `emit_out`.
static inline void V3_API(run_fused_cycle1)(V3_T *e, uint32_t step_m, uint32_t k_mix, uint32_t * restrict emit_out) {
    uint32_t step_l = ra_v3_derive_l_A3(e->key, e->addr_hi);
    e->step_l = step_l;
    ra_v3_weyl_init_c6(e->wc, e->sc, step_l, k_mix);

    uint32_t step_l2 = step_l << 1;
    uint32_t step_l3 = step_l2 + step_l;
    uint32_t step_l4 = step_l << 2;
    uint32_t cons    = k_mix;
    uint32_t s       = cons << 1;
    uint32_t wl      = ra_v3_weyl_fold_c6(e->wc);
    uint32_t c_prev  = cons;
    uint32_t acc     = step_m << RA_V3_LOG2_N;
    uint32_t step_m2 = step_m << 1;
    uint32_t step_m3 = step_m2 + step_m;
    uint32_t step_m4 = step_m << 2;

    e->M[0] = 0u;
    for (uint32_t i = RA_V3_N - 1u; i >= 7u; i -= 4u) {
        uint32_t m0 = ra_v3_rot32(acc,           k_mix ^ i);
        uint32_t m1 = ra_v3_rot32(acc - step_m,  k_mix ^ (i - 1u));
        uint32_t m2 = ra_v3_rot32(acc - step_m2, k_mix ^ (i - 2u));
        uint32_t m3 = ra_v3_rot32(acc - step_m3, k_mix ^ (i - 3u));
        acc -= step_m4;
        uint32_t a0 = m0 ^ s;  uint32_t s1 = cons + a0; uint32_t b0 = s1 ^ m0;
        uint32_t a1 = m1 ^ s1; uint32_t s2 = cons + a1; uint32_t b1 = s2 ^ m1;
        uint32_t a2 = m2 ^ s2; uint32_t s3 = cons + a2; uint32_t b2 = s3 ^ m2;
        uint32_t a3 = m3 ^ s3; s           = cons + a3; uint32_t b3 = s  ^ m3;
        uint32_t c0 = ra_v3_scrambler_r9(a0, b0);
        uint32_t c1 = ra_v3_scrambler_r9(a1, b1);
        uint32_t c2 = ra_v3_scrambler_r9(a2, b2);
        uint32_t c3 = ra_v3_scrambler_r9(a3, b3);
        if (emit_out) {
            emit_out[0] = c0; emit_out[1] = c1; emit_out[2] = c2; emit_out[3] = c3;
            emit_out += 4;
        }
        e->M[i]      = m0 + ra_v3_rot32_c((wl + step_l)  ^ c_prev, 13u);
        e->M[i - 1u] = m1 + ra_v3_rot32_c((wl + step_l2) ^ c0,     13u);
        e->M[i - 2u] = m2 + ra_v3_rot32_c((wl + step_l3) ^ c1,     13u);
        e->M[i - 3u] = m3 + ra_v3_rot32_c((wl + step_l4) ^ c2,     13u);
        c_prev = c3;
        wl += step_l4;
    }
    uint32_t m0 = ra_v3_rot32(acc,           k_mix ^ 3u);
    uint32_t m1 = ra_v3_rot32(acc - step_m,  k_mix ^ 2u);
    uint32_t m2 = ra_v3_rot32(acc - step_m2, k_mix ^ 1u);
    uint32_t a0 = m0 ^ s;  uint32_t s1 = cons + a0; uint32_t b0 = s1 ^ m0;
    uint32_t a1 = m1 ^ s1; uint32_t s2 = cons + a1; uint32_t b1 = s2 ^ m1;
    uint32_t a2 = m2 ^ s2; s           = cons + a2; uint32_t b2 = s  ^ m2;
    uint32_t c0 = ra_v3_scrambler_r9(a0, b0);
    uint32_t c1 = ra_v3_scrambler_r9(a1, b1);
    uint32_t c2 = ra_v3_scrambler_r9(a2, b2);
    if (emit_out) {
        emit_out[0] = c0; emit_out[1] = c1; emit_out[2] = c2;
    }
    uint32_t l0_term = wl + step_l4;
    e->M[3] = m0 + ra_v3_rot32_c((wl + step_l)  ^ c_prev, 13u);
    e->M[2] = m1 + ra_v3_rot32_c((wl + step_l2) ^ c0,     13u);
    e->M[1] = m2 + ra_v3_rot32_c((wl + step_l3) ^ c1,     13u);
    ra_v3_weyl_step_c6(e->wc, e->sc);
    e->cons = cons ^ (c2 + s + l0_term);
    e->it   = 1ULL;
}

// Execute one full steady-state cycle on e->M[1..N-1], optionally emitting RA_V3_CYC words to `emit_out`.
static inline void V3_API(run_steady_cycle)(V3_T *e, uint32_t * restrict emit_out) {
    uint32_t cons    = e->cons;
    uint32_t s       = cons << 1;
    uint32_t wl      = ra_v3_weyl_fold_c6(e->wc);
    uint32_t c_prev  = cons;
    uint32_t step_l  = e->step_l;
    uint32_t step_l2 = step_l << 1;
    uint32_t step_l3 = step_l2 + step_l;
    uint32_t step_l4 = step_l << 2;

    for (uint32_t i = RA_V3_N - 1u; i >= 7u; i -= 4u) {
        uint32_t m0 = e->M[i], m1 = e->M[i - 1u], m2 = e->M[i - 2u], m3 = e->M[i - 3u];
        uint32_t a0 = m0 ^ s;  uint32_t s1 = cons + a0; uint32_t b0 = s1 ^ m0;
        uint32_t a1 = m1 ^ s1; uint32_t s2 = cons + a1; uint32_t b1 = s2 ^ m1;
        uint32_t a2 = m2 ^ s2; uint32_t s3 = cons + a2; uint32_t b2 = s3 ^ m2;
        uint32_t a3 = m3 ^ s3; s           = cons + a3; uint32_t b3 = s  ^ m3;
        uint32_t c0 = ra_v3_scrambler_r9(a0, b0);
        uint32_t c1 = ra_v3_scrambler_r9(a1, b1);
        uint32_t c2 = ra_v3_scrambler_r9(a2, b2);
        uint32_t c3 = ra_v3_scrambler_r9(a3, b3);
        if (emit_out) {
            emit_out[0] = c0; emit_out[1] = c1; emit_out[2] = c2; emit_out[3] = c3;
            emit_out += 4;
        }
        e->M[i]      = m0 + ra_v3_rot32_c((wl + step_l)  ^ c_prev, 13u);
        e->M[i - 1u] = m1 + ra_v3_rot32_c((wl + step_l2) ^ c0,     13u);
        e->M[i - 2u] = m2 + ra_v3_rot32_c((wl + step_l3) ^ c1,     13u);
        e->M[i - 3u] = m3 + ra_v3_rot32_c((wl + step_l4) ^ c2,     13u);
        c_prev = c3;
        wl += step_l4;
    }
    uint32_t m0 = e->M[3], m1 = e->M[2], m2 = e->M[1];
    uint32_t a0 = m0 ^ s;  uint32_t s1 = cons + a0; uint32_t b0 = s1 ^ m0;
    uint32_t a1 = m1 ^ s1; uint32_t s2 = cons + a1; uint32_t b1 = s2 ^ m1;
    uint32_t a2 = m2 ^ s2; s           = cons + a2; uint32_t b2 = s  ^ m2;
    uint32_t c0 = ra_v3_scrambler_r9(a0, b0);
    uint32_t c1 = ra_v3_scrambler_r9(a1, b1);
    uint32_t c2 = ra_v3_scrambler_r9(a2, b2);
    if (emit_out) {
        emit_out[0] = c0; emit_out[1] = c1; emit_out[2] = c2;
    }
    uint32_t l0_term = wl + step_l4;
    e->M[3] = m0 + ra_v3_rot32_c((wl + step_l)  ^ c_prev, 13u);
    e->M[2] = m1 + ra_v3_rot32_c((wl + step_l2) ^ c0,     13u);
    e->M[1] = m2 + ra_v3_rot32_c((wl + step_l3) ^ c1,     13u);
    ra_v3_weyl_step_c6(e->wc, e->sc);
    e->cons = cons ^ (c2 + s + l0_term);
    ++e->it;
}

#if RA_V3_BUF == 0
// Compact Q4 Stage-2: step 4 words (or 3-word epilogue at i_cur == 3) in-place over e->M[] into e->qbuf[].
static inline void V3_API(stage2_start_cycle_cursor)(V3_T *e) {
    uint32_t cons = e->cons;
    e->s      = cons << 1;
    e->wl     = ra_v3_weyl_fold_c6(e->wc);
    e->c_prev = cons;
    e->i_cur  = RA_V3_N - 1u;
    e->qpos   = 0u;
    e->qlen   = 0u;
}

static __attribute__((noinline)) uint32_t V3_API(stage2_refill_q4)(V3_T *e) {
    if (e->i_cur == 0u) {
        V3_API(stage2_start_cycle_cursor)(e);
    }
    uint32_t i       = e->i_cur;
    uint32_t cons    = e->cons;
    uint32_t s       = e->s;
    uint32_t wl      = e->wl;
    uint32_t c_prev  = e->c_prev;
    uint32_t step_l  = e->step_l;
    uint32_t step_l2 = step_l << 1;
    uint32_t step_l3 = step_l2 + step_l;
    uint32_t step_l4 = step_l << 2;

    if (__builtin_expect(i >= 7u, 1)) {
        uint32_t m0 = e->M[i], m1 = e->M[i - 1u], m2 = e->M[i - 2u], m3 = e->M[i - 3u];
        uint32_t a0 = m0 ^ s;  uint32_t s1 = cons + a0; uint32_t b0 = s1 ^ m0;
        uint32_t a1 = m1 ^ s1; uint32_t s2 = cons + a1; uint32_t b1 = s2 ^ m1;
        uint32_t a2 = m2 ^ s2; uint32_t s3 = cons + a2; uint32_t b2 = s3 ^ m2;
        uint32_t a3 = m3 ^ s3; s           = cons + a3; uint32_t b3 = s  ^ m3;
        uint32_t c0 = ra_v3_scrambler_r9(a0, b0);
        uint32_t c1 = ra_v3_scrambler_r9(a1, b1);
        uint32_t c2 = ra_v3_scrambler_r9(a2, b2);
        uint32_t c3 = ra_v3_scrambler_r9(a3, b3);
        e->M[i]      = m0 + ra_v3_rot32_c((wl + step_l)  ^ c_prev, 13u);
        e->M[i - 1u] = m1 + ra_v3_rot32_c((wl + step_l2) ^ c0,     13u);
        e->M[i - 2u] = m2 + ra_v3_rot32_c((wl + step_l3) ^ c1,     13u);
        e->M[i - 3u] = m3 + ra_v3_rot32_c((wl + step_l4) ^ c2,     13u);
        e->qbuf[0] = c0; e->qbuf[1] = c1; e->qbuf[2] = c2; e->qbuf[3] = c3;
        e->s      = s;
        e->c_prev = c3;
        e->wl     = wl + step_l4;
        e->i_cur  = i - 4u;
        e->qpos   = 1u;
        e->qlen   = 4u;
        return c0;
    }

    // i == 3 epilogue (finishes cycle `it + 1`)
    uint32_t m0 = e->M[3], m1 = e->M[2], m2 = e->M[1];
    uint32_t a0 = m0 ^ s;  uint32_t s1 = cons + a0; uint32_t b0 = s1 ^ m0;
    uint32_t a1 = m1 ^ s1; uint32_t s2 = cons + a1; uint32_t b1 = s2 ^ m1;
    uint32_t a2 = m2 ^ s2; s           = cons + a2; uint32_t b2 = s  ^ m2;
    uint32_t c0 = ra_v3_scrambler_r9(a0, b0);
    uint32_t c1 = ra_v3_scrambler_r9(a1, b1);
    uint32_t c2 = ra_v3_scrambler_r9(a2, b2);
    uint32_t l0_term = wl + step_l4;
    e->M[3] = m0 + ra_v3_rot32_c((wl + step_l)  ^ c_prev, 13u);
    e->M[2] = m1 + ra_v3_rot32_c((wl + step_l2) ^ c0,     13u);
    e->M[1] = m2 + ra_v3_rot32_c((wl + step_l3) ^ c1,     13u);
    ra_v3_weyl_step_c6(e->wc, e->sc);
    e->cons  = cons ^ (c2 + s + l0_term);
    ++e->it;
    e->qbuf[0] = c0; e->qbuf[1] = c1; e->qbuf[2] = c2; e->qbuf[3] = 0u;
    e->i_cur = 0u;
    e->qpos  = 1u;
    e->qlen  = 3u;
    return c0;
}

static __attribute__((noinline)) uint32_t V3_API(promote)(V3_T *e) {
    V3_API(run_fused_cycle1)(e, e->step_m, e->cons, NULL);
    e->mode  = 4u;
    e->i_cur = 0u;
    return V3_API(stage2_refill_q4)(e);
}

#else // RA_V3_BUF == 1 (B256 full-cycle buffer)

static inline void V3_API(fill_block)(V3_T *e) {
    V3_API(run_steady_cycle)(e, e->block_buf);
    e->block_len = RA_V3_CYC;
    e->block_pos = 0u;
}

static __attribute__((noinline)) uint32_t V3_API(stage2_refill_b)(V3_T *e) {
    V3_API(fill_block)(e);
    e->block_pos = 1u;
    return e->block_buf[0];
}

static __attribute__((noinline)) uint32_t V3_API(promote)(V3_T *e) {
    V3_API(run_fused_cycle1)(e, e->step_m, e->cons, NULL);
    e->mode = 4u;
    V3_API(fill_block)(e);
    e->block_pos = 1u;
    return e->block_buf[0];
}
#endif

// Stage-1 Coupled 2-Step Pair (`MD_2 = 31 = 15.5 MD/word`, zero array touch)
static inline __attribute__((always_inline)) void V3_API(step_pair_u2)(
    V3_T *e, uint32_t *c0_out, uint32_t *c1_out) {
    uint32_t i      = e->i_cur;
    uint32_t k_mix  = e->cons;
    uint32_t step_m = e->step_m;
    uint32_t acc_m  = e->acc_m;

    uint32_t m0 = ra_v3_rot32(acc_m,          k_mix ^ i);
    uint32_t m1 = ra_v3_rot32(acc_m - step_m, k_mix ^ (i - 1u));

    uint32_t a0 = m0 ^ e->s;
    uint32_t s1 = k_mix + a0;
    uint32_t a1 = m1 ^ s1;
    uint32_t s2 = k_mix + a1;

    uint32_t c0 = ra_v3_scrambler_r9(a0, s1 ^ m0);
    uint32_t c1 = ra_v3_scrambler_r9(a1, s2 ^ m1);

    e->s           = s2;
    e->acc_m       = acc_m - (step_m << 1);
    e->i_cur       = i - 2u;
    e->cached_word = c1;
    *c0_out        = c0;
    *c1_out        = c1;
}

static inline uint32_t V3_API(engine_next_u32)(V3_T *e) {
    if (__builtin_expect(e->mode == 4u, 1)) {
#if RA_V3_BUF == 0
        if (__builtin_expect(e->qpos < e->qlen, 1)) {
            return e->qbuf[e->qpos++];
        }
        return V3_API(stage2_refill_q4)(e);
#else
        if (__builtin_expect(e->block_pos < e->block_len, 1)) {
            return e->block_buf[e->block_pos++];
        }
        return V3_API(stage2_refill_b)(e);
#endif
    }
    if (__builtin_expect(e->mode == 0u, 0)) {
        uint32_t step_m, k_mix;
        ra_v3_derive_m_A3(e->key, e->addr_hi, &step_m, &k_mix);
        uint32_t acc = step_m << RA_V3_LOG2_N;
        uint32_t m0  = ra_v3_rot32(acc, k_mix ^ (RA_V3_N - 1u));
        uint32_t a0  = m0 ^ (k_mix << 1);
        uint32_t s1  = k_mix + a0;
        uint32_t c0  = ra_v3_scrambler_r9(a0, s1 ^ m0);
        e->step_m = step_m;
        e->acc_m  = acc - step_m;
        e->cons   = k_mix;
        e->s      = s1;
        e->mode   = 1u;
        return c0;
    }
    if (__builtin_expect(e->mode == 2u, 1)) {
        e->mode = 3u;
        return e->cached_word;
    }
    if (__builtin_expect(e->mode == 3u, 1)) {
        uint32_t i = e->i_cur;
        if (__builtin_expect(i >= 3u, 1)) {
            uint32_t c0, c1;
            V3_API(step_pair_u2)(e, &c0, &c1);
            e->mode = 2u;
            return c0;
        }
        if (i == 1u) {
            uint32_t k_mix = e->cons;
            uint32_t m0    = ra_v3_rot32(e->acc_m, k_mix ^ 1u);
            uint32_t a0    = m0 ^ e->s;
            uint32_t s1    = k_mix + a0;
            uint32_t c0    = ra_v3_scrambler_r9(a0, s1 ^ m0);
            e->s     = s1;
            e->i_cur = 0u;
            return c0;
        }
        return V3_API(promote)(e);
    }
    // mode == 1u: word #2 (i = N - 2), transitions cleanly into even-K-aligned mode 3 (i_cur = N - 3)
    uint32_t k_mix  = e->cons;
    uint32_t step_m = e->step_m;
    uint32_t acc_m  = e->acc_m;
    uint32_t m1     = ra_v3_rot32(acc_m, k_mix ^ (RA_V3_N - 2u));
    uint32_t a1     = m1 ^ e->s;
    uint32_t s2     = k_mix + a1;
    uint32_t c1     = ra_v3_scrambler_r9(a1, s2 ^ m1);
    e->s     = s2;
    e->acc_m = acc_m - step_m;
    e->i_cur = RA_V3_N - 3u;
    e->mode  = 3u;
    return c1;
}

static inline uint64_t V3_API(engine_next_u64)(V3_T *e) {
    if (__builtin_expect(e->mode == 4u, 1)) {
#if RA_V3_BUF == 0
        uint8_t pos = e->qpos;
        if (__builtin_expect((uint32_t)pos + 2u <= (uint32_t)e->qlen, 1)) {
            uint32_t lo = e->qbuf[pos];
            uint32_t hi = e->qbuf[pos + 1u];
            e->qpos = (uint8_t)(pos + 2u);
            return ((uint64_t)hi << 32) | (uint64_t)lo;
        }
#else
        uint32_t pos = e->block_pos;
        if (__builtin_expect(pos + 2u <= e->block_len, 1)) {
            uint32_t lo = e->block_buf[pos];
            uint32_t hi = e->block_buf[pos + 1u];
            e->block_pos = pos + 2u;
            return ((uint64_t)hi << 32) | (uint64_t)lo;
        }
#endif
    } else if (__builtin_expect(e->mode == 3u && e->i_cur >= 3u, 1)) {
        uint32_t c0, c1;
        V3_API(step_pair_u2)(e, &c0, &c1);
        return ((uint64_t)c1 << 32) | (uint64_t)c0;
    }
    uint32_t lo = V3_API(engine_next_u32)(e);
    uint32_t hi = V3_API(engine_next_u32)(e);
    return ((uint64_t)hi << 32) | (uint64_t)lo;
}

static inline uint64_t V3_API(engine_position)(const V3_T *e) {
    if (e->mode == 0u) return 0ULL;
    if (e->mode == 1u) return 1ULL;
    if (e->mode == 2u) return (uint64_t)((RA_V3_N - 2u) - e->i_cur);
    if (e->mode == 3u) return (uint64_t)((RA_V3_N - 1u) - e->i_cur);
#if RA_V3_BUF == 0
    if (e->i_cur == 0u) {
        return e->it * (uint64_t)RA_V3_CYC - (uint64_t)(e->qlen - e->qpos);
    }
    uint64_t in_cycle_emitted = (uint64_t)((RA_V3_N - 1u) - e->i_cur) - (uint64_t)(e->qlen - e->qpos);
    return e->it * (uint64_t)RA_V3_CYC + in_cycle_emitted;
#else
    return e->it * (uint64_t)RA_V3_CYC - (uint64_t)(e->block_len - e->block_pos);
#endif
}

static void V3_API(engine_next)(V3_T *e, size_t n, uint32_t *out) {
    if (n == 0u) return;

    // Fast direct path from lazy mode 0:
    if (e->mode == 0u) {
        if (n > (size_t)RA_V3_CYC) {
            uint32_t step_m, k_mix;
            ra_v3_derive_m_A3(e->key, e->addr_hi, &step_m, &k_mix);
            e->step_m = step_m;
            V3_API(run_fused_cycle1)(e, step_m, k_mix, out);
            out += RA_V3_CYC;
            n   -= RA_V3_CYC;
            e->mode = 4u;
#if RA_V3_BUF == 0
            e->i_cur = 0u; e->qpos = 0u; e->qlen = 0u;
#else
            e->block_pos = 0u; e->block_len = 0u;
#endif
            while (n >= (size_t)RA_V3_CYC) {
                V3_API(run_steady_cycle)(e, out);
                out += RA_V3_CYC;
                n   -= RA_V3_CYC;
            }
            while (n > 0u) {
                *out++ = V3_API(engine_next_u32)(e);
                --n;
            }
            return;
        }
    }

    size_t written = 0u;
    while (e->mode != 4u && written < n) {
        out[written++] = V3_API(engine_next_u32)(e);
    }
    if (written >= n) return;

#if RA_V3_BUF == 0
    // Drain current in-progress cycle cursor if mid-cycle or qbuf has remaining words
    while (written < n && (e->qpos < e->qlen || e->i_cur != 0u)) {
        out[written++] = V3_API(engine_next_u32)(e);
    }
    // Now aligned cleanly at cycle boundary (`i_cur == 0`, `qpos == qlen`): stream full u4 cycles directly to `out`!
    while ((n - written) >= (size_t)RA_V3_CYC) {
        V3_API(run_steady_cycle)(e, out + written);
        written += RA_V3_CYC;
    }
    while (written < n) {
        out[written++] = V3_API(engine_next_u32)(e);
    }
#else
    if (e->block_pos < e->block_len) {
        size_t avail = (size_t)(e->block_len - e->block_pos);
        size_t take  = ((n - written) < avail) ? (n - written) : avail;
        memcpy(out + written, e->block_buf + e->block_pos, take * sizeof(uint32_t));
        e->block_pos += (uint32_t)take;
        written += take;
    }
    if (written >= n) return;
    if ((n - written) >= (size_t)RA_V3_CYC) {
        e->block_len = 0u;
        e->block_pos = 0u;
        while ((n - written) >= (size_t)RA_V3_CYC) {
            V3_API(run_steady_cycle)(e, out + written);
            written += RA_V3_CYC;
        }
    }
    if (written < n) {
        V3_API(fill_block)(e);
        size_t take = n - written;
        memcpy(out + written, e->block_buf, take * sizeof(uint32_t));
        e->block_pos = (uint32_t)take;
    }
#endif
}

static void V3_API(engine_discard)(V3_T *e, uint64_t z) {
    if (z == 0ULL) return;
    if (e->mode == 0u && z >= (uint64_t)RA_V3_CYC) {
        uint32_t step_m, k_mix;
        ra_v3_derive_m_A3(e->key, e->addr_hi, &step_m, &k_mix);
        e->step_m = step_m;
        V3_API(run_fused_cycle1)(e, step_m, k_mix, NULL);
        e->mode = 4u;
#if RA_V3_BUF == 0
        e->i_cur = 0u; e->qpos = 0u; e->qlen = 0u;
#else
        e->block_pos = 0u; e->block_len = 0u;
#endif
        z -= (uint64_t)RA_V3_CYC;
    }
    while (e->mode != 4u && z > 0ULL) {
        (void)V3_API(engine_next_u32)(e);
        --z;
    }
#if RA_V3_BUF == 0
    while (z > 0ULL && (e->qpos < e->qlen || e->i_cur != 0u)) {
        (void)V3_API(engine_next_u32)(e);
        --z;
    }
    while (z >= (uint64_t)RA_V3_CYC) {
        V3_API(run_steady_cycle)(e, NULL);
        z -= (uint64_t)RA_V3_CYC;
    }
    while (z > 0ULL) {
        (void)V3_API(engine_next_u32)(e);
        --z;
    }
#else
    if (e->block_pos < e->block_len) {
        uint64_t avail = (uint64_t)(e->block_len - e->block_pos);
        uint64_t take  = (z < avail) ? z : avail;
        e->block_pos += (uint32_t)take;
        z -= take;
    }
    if (z >= (uint64_t)RA_V3_CYC) {
        e->block_pos = 0u;
        e->block_len = 0u;
        while (z >= (uint64_t)RA_V3_CYC) {
            V3_API(run_steady_cycle)(e, NULL);
            z -= (uint64_t)RA_V3_CYC;
        }
    }
    if (z > 0ULL) {
        V3_API(fill_block)(e);
        e->block_pos = (uint32_t)z;
    }
#endif
}

#elif RA_V3_N == 4

static inline void V3_API(n4_step_cycle)(V3_T *e, uint32_t out3[3]) {
    uint32_t cons = e->cons;
    uint32_t m3 = e->m3, m2 = e->m2, m1 = e->m1;
    uint32_t s0 = cons << 1;
    uint32_t a0 = m3 ^ s0; uint32_t s1 = cons + a0; uint32_t b0 = s1 ^ m3;
    uint32_t a1 = m2 ^ s1; uint32_t s2 = cons + a1; uint32_t b1 = s2 ^ m2;
    uint32_t a2 = m1 ^ s2; uint32_t s3 = cons + a2; uint32_t b2 = s3 ^ m1;
    uint32_t wl = ra_v3_weyl_fold_c6(e->wc);
    uint32_t c0 = ra_v3_scrambler_r9(a0, b0);
    uint32_t c1 = ra_v3_scrambler_r9(a1, b1);
    uint32_t c2 = ra_v3_scrambler_r9(a2, b2);
    if (out3) {
        out3[0] = c0; out3[1] = c1; out3[2] = c2;
    }
    uint32_t step_l  = e->step_l;
    uint32_t step_l2 = step_l << 1;
    uint32_t step_l3 = step_l2 + step_l;
    uint32_t step_l4 = step_l << 2;
    e->m3 = m3 + ra_v3_rot32_c((wl + step_l)  ^ cons, 13u);
    e->m2 = m2 + ra_v3_rot32_c((wl + step_l2) ^ c0,   13u);
    e->m1 = m1 + ra_v3_rot32_c((wl + step_l3) ^ c1,   13u);
    ra_v3_weyl_step_c6(e->wc, e->sc);
    e->cons = cons ^ (c2 + s3 + (wl + step_l4));
    ++e->it;
}

static __attribute__((noinline)) uint32_t V3_API(n4_promote_or_refill)(V3_T *e) {
    if (e->mode != 4u) {
        uint32_t k_mix  = e->cons;
        uint32_t step_m = e->step_m;
        uint32_t step_l = ra_v3_derive_l_A3(e->key, e->addr_hi);
        e->step_l = step_l;
        ra_v3_weyl_init_c6(e->wc, e->sc, step_l, k_mix);
        uint32_t acc3 = step_m << 2;
        e->m3 = ra_v3_rot32(acc3,          k_mix ^ 3u);
        e->m2 = ra_v3_rot32(acc3 - step_m, k_mix ^ 2u);
        e->m1 = ra_v3_rot32(step_m << 1,   k_mix ^ 1u);
        e->it = 0ULL;
        V3_API(n4_step_cycle)(e, NULL); // advances past Cycle 1 to start of Cycle 2 (it = 1)
        e->mode = 4u;
    }
    V3_API(n4_step_cycle)(e, e->qbuf);
    e->qpos = 1u;
    e->qlen = 3u;
    return e->qbuf[0];
}

static inline uint32_t V3_API(engine_next_u32)(V3_T *e) {
    if (__builtin_expect(e->mode == 4u, 1)) {
        if (__builtin_expect(e->qpos < e->qlen, 1)) {
            return e->qbuf[e->qpos++];
        }
        return V3_API(n4_promote_or_refill)(e);
    }
    if (__builtin_expect(e->mode == 0u, 0)) {
        uint32_t step_m, k_mix;
        ra_v3_derive_m_A3(e->key, e->addr_hi, &step_m, &k_mix);
        uint32_t acc3 = step_m << 2;
        uint32_t m3   = ra_v3_rot32(acc3, k_mix ^ 3u);
        uint32_t a0   = m3 ^ (k_mix << 1);
        uint32_t s1   = k_mix + a0;
        uint32_t c0   = ra_v3_scrambler_r9(a0, s1 ^ m3);
        e->step_m = step_m;
        e->cons   = k_mix;
        e->s      = s1;
        e->i_cur  = 2u;
        e->mode   = 1u;
        return c0;
    }
    // mode == 1u: i_cur in {2, 1, 0}
    if (e->i_cur == 2u) {
        uint32_t k_mix = e->cons;
        uint32_t m2    = ra_v3_rot32((e->step_m << 2) - e->step_m, k_mix ^ 2u);
        uint32_t a1    = m2 ^ e->s;
        uint32_t s2    = k_mix + a1;
        e->s     = s2;
        e->i_cur = 1u;
        return ra_v3_scrambler_r9(a1, s2 ^ m2);
    }
    if (e->i_cur == 1u) {
        uint32_t k_mix = e->cons;
        uint32_t m1    = ra_v3_rot32(e->step_m << 1, k_mix ^ 1u);
        uint32_t a2    = m1 ^ e->s;
        uint32_t s3    = k_mix + a2;
        e->s     = s3;
        e->i_cur = 0u;
        return ra_v3_scrambler_r9(a2, s3 ^ m1);
    }
    return V3_API(n4_promote_or_refill)(e);
}

static inline uint64_t V3_API(engine_next_u64)(V3_T *e) {
    uint32_t lo = V3_API(engine_next_u32)(e);
    uint32_t hi = V3_API(engine_next_u32)(e);
    return ((uint64_t)hi << 32) | (uint64_t)lo;
}

static inline uint64_t V3_API(engine_position)(const V3_T *e) {
    if (e->mode == 0u) return 0ULL;
    if (e->mode == 1u) return (uint64_t)(3u - e->i_cur);
    return e->it * 3ULL - (uint64_t)(e->qlen - e->qpos);
}

static void V3_API(engine_next)(V3_T *e, size_t n, uint32_t *out) {
    for (size_t k = 0u; k < n; ++k) {
        out[k] = V3_API(engine_next_u32)(e);
    }
}

static void V3_API(engine_discard)(V3_T *e, uint64_t z) {
    if (z == 0ULL) return;
    while (e->mode != 4u && z > 0ULL) {
        (void)V3_API(engine_next_u32)(e);
        --z;
    }
    if (z > 0ULL && e->qpos < e->qlen) {
        uint64_t avail = (uint64_t)(e->qlen - e->qpos);
        uint64_t take  = (z < avail) ? z : avail;
        e->qpos = (uint8_t)(e->qpos + take);
        z -= take;
    }
    while (z >= 3ULL) {
        V3_API(n4_step_cycle)(e, NULL);
        z -= 3ULL;
    }
    while (z > 0ULL) {
        (void)V3_API(engine_next_u32)(e);
        --z;
    }
}

#else // RA_V3_N == 1

static inline uint32_t V3_API(engine_next_u32)(V3_T *e) {
    if (__builtin_expect(e->mode == 4u, 1)) {
        // Complete mutation from previous cycle before emitting current word, or step directly:
        // State invariant in mode 4: e->m0, e->cons, e->wc are positioned at the start of cycle `e->it + 1`
        // (`e->it` words already emitted). Emit word `it + 1`, and advance to `it + 2`!
        uint32_t cons   = e->cons;
        uint32_t m0     = e->m0;
        uint32_t step_l = e->step_l;
        uint32_t s      = cons << 1;
        uint32_t a      = m0 ^ s;
        s = cons + a;
        uint32_t wl = ra_v3_weyl_fold_c6(e->wc);
        uint32_t c  = ra_v3_scrambler_r9(a, s ^ m0);
        uint32_t li = ra_v3_rot32_c((wl + step_l) ^ cons, 13u);
        uint32_t l0 = wl + (step_l << 1);
        ra_v3_weyl_step_c6(e->wc, e->sc);
        e->m0   = m0 + li + l0;
        e->cons = cons ^ (c + s + l0);
        ++e->it;
        return c;
    }
    if (__builtin_expect(e->mode == 0u, 0)) {
        uint32_t step_m, k_mix;
        ra_v3_derive_m_A3(e->key, e->addr_hi, &step_m, &k_mix);
        uint32_t m0 = ra_v3_rot32(step_m, k_mix);
        uint32_t a  = m0 ^ (k_mix << 1);
        uint32_t s  = k_mix + a;
        uint32_t c  = ra_v3_scrambler_r9(a, s ^ m0);
        e->step_m      = step_m;
        e->cons        = k_mix;
        e->m0          = m0;
        e->s           = s;
        e->cached_word = c;
        e->mode        = 1u;
        return c;
    }
    // mode == 1u: deferred promotion! Complete Cycle 1 mutation using saved (m0, cons=k_mix, s, c=cached_word),
    // then emit word #2 and advance to start of Cycle 3 (`it = 2`).
    uint32_t k_mix  = e->cons;
    uint32_t step_l = ra_v3_derive_l_A3(e->key, e->addr_hi);
    e->step_l = step_l;
    ra_v3_weyl_init_c6(e->wc, e->sc, step_l, k_mix);
    uint32_t wl0 = ra_v3_weyl_fold_c6(e->wc);
    uint32_t li0 = ra_v3_rot32_c((wl0 + step_l) ^ k_mix, 13u);
    uint32_t l00 = wl0 + (step_l << 1);
    ra_v3_weyl_step_c6(e->wc, e->sc);
    e->m0   = e->m0 + li0 + l00;
    e->cons = k_mix ^ (e->cached_word + e->s + l00);
    e->it   = 1ULL;
    e->mode = 4u;
    return V3_API(engine_next_u32)(e);
}

static inline uint64_t V3_API(engine_next_u64)(V3_T *e) {
    uint32_t lo = V3_API(engine_next_u32)(e);
    uint32_t hi = V3_API(engine_next_u32)(e);
    return ((uint64_t)hi << 32) | (uint64_t)lo;
}

static inline uint64_t V3_API(engine_position)(const V3_T *e) {
    if (e->mode == 0u) return 0ULL;
    if (e->mode == 1u) return 1ULL;
    return e->it;
}

static void V3_API(engine_next)(V3_T *e, size_t n, uint32_t *out) {
    for (size_t k = 0u; k < n; ++k) {
        out[k] = V3_API(engine_next_u32)(e);
    }
}

static void V3_API(engine_discard)(V3_T *e, uint64_t z) {
    for (uint64_t k = 0ULL; k < z; ++k) {
        (void)V3_API(engine_next_u32)(e);
    }
}

#endif // RA_V3_N branches

static inline double V3_API(engine_next_double)(V3_T *e) {
    return (double)(V3_API(engine_next_u64)(e) >> 11) * (1.0 / 9007199254740992.0);
}

static void V3_API(engine_fork)(V3_T *src, V3_T *child) {
    uint64_t pos    = V3_API(engine_position)(src);
    uint32_t seq    = src->fork_seq++;
    uint32_t pos_lo = (uint32_t)pos;
    uint32_t pos_hi = (uint32_t)(pos >> 32);
    uint32_t m0 = ra_v3_fmix32(src->key ^ 0x9E3779B9u ^ pos_lo)
                + ra_v3_rot32(seq ^ 0x85EBCA6Bu, 13)
                + (pos_hi * 0xC2B2AE35u);
    uint32_t m1 = ra_v3_fmix32(src->addr_hi ^ 0xC2B2AE35u ^ pos_hi)
                + ra_v3_rot32(pos_lo ^ 0x06A0DD9Bu, 17)
                + (seq * 0x9E3779B1u);
    uint32_t child_key     = ra_v3_fmix32(m0 ^ ra_v3_rot32(m1, 11) ^ 0xD1B54A35u);
    uint32_t child_addr_hi = ra_v3_fmix32(m1 ^ ra_v3_rot32(child_key, 19) ^ 0x94D049BBu);
    if (__builtin_expect(child_key == src->key && child_addr_hi == src->addr_hi, 0)) {
        child_addr_hi ^= 0x9E3779B9u;
    }
    V3_API(engine_init)(child, child_key, child_addr_hi);
}

static void V3_API(engine_save)(const V3_T *e, uint8_t *out) {
    alignas(64) V3_T clean;
    memset(&clean, 0, sizeof(clean));
    clean.key      = e->key;
    clean.addr_hi  = e->addr_hi;
    clean.fork_seq = e->fork_seq;
    clean.mode     = e->mode;

#if RA_V3_N >= 32
    if (e->mode == 1u) {
        clean.step_m = e->step_m;
        clean.acc_m  = e->acc_m;
        clean.cons   = e->cons;
        clean.s      = e->s;
    } else if (e->mode == 2u || e->mode == 3u) {
        clean.step_m = e->step_m;
        clean.acc_m  = e->acc_m;
        clean.cons   = e->cons;
        clean.s      = e->s;
        clean.i_cur  = e->i_cur;
        if (e->mode == 2u) {
            clean.cached_word = e->cached_word;
        }
    } else if (e->mode == 4u) {
        clean.step_l = e->step_l;
        clean.cons   = e->cons;
        clean.it     = e->it;
        memcpy(clean.wc, e->wc, sizeof(clean.wc));
        memcpy(clean.sc, e->sc, sizeof(clean.sc));
        memcpy(clean.M + 1, e->M + 1, (size_t)(RA_V3_N - 1u) * sizeof(uint32_t));
#if RA_V3_BUF == 0
        clean.qpos   = e->qpos;
        clean.qlen   = e->qlen;
        clean.i_cur  = e->i_cur;
        clean.s      = e->s;
        clean.wl     = e->wl;
        clean.c_prev = e->c_prev;
        if (e->qlen <= 4u && e->qlen > 0u) {
            memcpy(clean.qbuf, e->qbuf, (size_t)e->qlen * sizeof(uint32_t));
        }
#else
        clean.block_pos = e->block_pos;
        clean.block_len = e->block_len;
        uint32_t live = (e->block_len <= RA_V3_CYC) ? e->block_len : RA_V3_CYC;
        if (live > 0u) {
            memcpy(clean.block_buf, e->block_buf, (size_t)live * sizeof(uint32_t));
        }
#endif
    }
#elif RA_V3_N == 4
    if (e->mode == 1u) {
        clean.step_m = e->step_m;
        clean.cons   = e->cons;
        clean.s      = e->s;
        clean.i_cur  = e->i_cur;
    } else if (e->mode == 4u) {
        clean.step_l = e->step_l;
        clean.cons   = e->cons;
        clean.it     = e->it;
        clean.qpos   = e->qpos;
        clean.qlen   = e->qlen;
        clean.m1     = e->m1;
        clean.m2     = e->m2;
        clean.m3     = e->m3;
        memcpy(clean.wc, e->wc, sizeof(clean.wc));
        memcpy(clean.sc, e->sc, sizeof(clean.sc));
        if (e->qlen <= 3u && e->qlen > 0u) {
            memcpy(clean.qbuf, e->qbuf, (size_t)e->qlen * sizeof(uint32_t));
        }
    }
#else // RA_V3_N == 1
    if (e->mode == 1u) {
        clean.step_m      = e->step_m;
        clean.cons        = e->cons;
        clean.m0          = e->m0;
        clean.s           = e->s;
        clean.cached_word = e->cached_word;
    } else if (e->mode == 4u) {
        clean.step_l = e->step_l;
        clean.cons   = e->cons;
        clean.m0     = e->m0;
        clean.it     = e->it;
        memcpy(clean.wc, e->wc, sizeof(clean.wc));
        memcpy(clean.sc, e->sc, sizeof(clean.sc));
    }
#endif
    memcpy(out, &clean, sizeof(clean));
}

static int V3_API(engine_load)(V3_T *e, const uint8_t *in) {
    if (e == NULL || in == NULL) return -1;
    alignas(64) V3_T tmp;
    memcpy(&tmp, in, sizeof(tmp));

#if RA_V3_N >= 32
    if (tmp.mode > 4u) return -1;
    if (tmp.mode == 1u) {
        if ((tmp.step_m & 1u) == 0u) return -1;
    } else if (tmp.mode == 2u) {
        if ((tmp.step_m & 1u) == 0u || (tmp.i_cur & 1u) == 0u || tmp.i_cur > (RA_V3_N - 5u)) return -1;
    } else if (tmp.mode == 3u) {
        bool valid_i = (tmp.i_cur == 0u) || ((tmp.i_cur & 1u) == 1u && tmp.i_cur <= (RA_V3_N - 3u));
        if ((tmp.step_m & 1u) == 0u || !valid_i) return -1;
    } else if (tmp.mode == 4u) {
        if ((tmp.step_l & 1u) == 0u || tmp.it < 1ULL || tmp.it > (UINT64_MAX / (uint64_t)RA_V3_CYC)) return -1;
#if RA_V3_BUF == 0
        if (tmp.qlen > 4u || tmp.qpos > tmp.qlen) return -1;
        bool valid_i = (tmp.i_cur == 0u) ||
                       (tmp.i_cur <= (RA_V3_N - 1u) && ((tmp.i_cur & 3u) == 3u));
        if (!valid_i) return -1;
        if (tmp.i_cur == 0u && (tmp.it * (uint64_t)RA_V3_CYC) < (uint64_t)(tmp.qlen - tmp.qpos)) return -1;
#else
        if (tmp.block_len > RA_V3_CYC || tmp.block_pos > tmp.block_len) return -1;
        if ((tmp.it * (uint64_t)RA_V3_CYC) < (uint64_t)(tmp.block_len - tmp.block_pos)) return -1;
#endif
    }
#elif RA_V3_N == 4
    if (!(tmp.mode == 0u || tmp.mode == 1u || tmp.mode == 4u)) return -1;
    if (tmp.mode == 1u) {
        if ((tmp.step_m & 1u) == 0u || tmp.i_cur > 2u) return -1;
    } else if (tmp.mode == 4u) {
        if ((tmp.step_l & 1u) == 0u || tmp.it < 2ULL || tmp.it > (UINT64_MAX / 3ULL)) return -1;
        if (tmp.qlen > 3u || tmp.qpos > tmp.qlen) return -1;
    }
#else // RA_V3_N == 1
    if (!(tmp.mode == 0u || tmp.mode == 1u || tmp.mode == 4u)) return -1;
    if (tmp.mode == 1u && (tmp.step_m & 1u) == 0u) return -1;
    if (tmp.mode == 4u && ((tmp.step_l & 1u) == 0u || tmp.it < 2ULL)) return -1;
#endif

    *e = tmp;
    return 0;
}

#undef RA_V3_LOG2_N
#undef RA_V3_CYC
#undef RA_V3_UNROLL
#undef V3_T
#undef V3_S
#undef V3_API
