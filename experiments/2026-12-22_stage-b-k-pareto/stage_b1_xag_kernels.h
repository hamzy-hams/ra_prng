// stage_b1_xag_kernels.h
// Stage B1: Bit-Exact CPU XAG Optimizations for C5_L2_R9 & C6_L2_R9 (N in {256, 32, 4, 1})
// Task #153 (branch exp/v3-fundamental).
//
// Algebraic guarantees (100% bit-exact against stage_a_kernels.h R9 + L2):
//   1. Zero-stack register-only prefix evaluation for ALL single-cycle calls (1 <= K <= cyc):
//      - Dead-cone elimination of derive_l_A3, Weyl limbs, and M[] stack buffer.
//      - O(1) internal jump to M^(0)[N-1] via acc_m = step_m << LOG2_N, streaming downward.
//   2. Fused on-the-fly Cycle-1 + steady-state spine-scrambler unrolling (2-step & 4-step):
//      - Eliminates upfront O(N) M[] init pass on multi-cycle calls (K > cyc).
//      - Eliminates dead-cone M[0] for all N >= 2 (W=0 never reads M[0]).
//      - Decouples short 2-op (a, s, b) spine from feed-forward R9 scrambler (rot11, xs_in, xs_out).
//      - Precomputes {1,2,3,4}*step_l to break the wl dependency chain inside unrolled blocks.
//   3. Register-resident full lifetime for N=1 (m0) and N=4 (m3, m2, m1): zero stack M[] for any K.
//
// Compile scalar path with -fno-tree-vectorize; AVX2 x8 uses explicit 256-bit vector_size(32).

#ifndef STAGE_B1_XAG_KERNELS_H
#define STAGE_B1_XAG_KERNELS_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdalign.h>
#include <string.h>

typedef enum {
    SB1_C5 = 0, // 128-bit Split-Carry Cycle-Weyl (4 limbs)
    SB1_C6 = 1  // 256-bit Split-Carry Cycle-Weyl (8 limbs)
} sb1_base_t;

typedef enum {
    SB1_N_256 = 0,
    SB1_N_32  = 1,
    SB1_N_4   = 2,
    SB1_N_1   = 3
} sb1_nid_t;

#define SB1_NUM_BASES 2
#define SB1_NUM_NIDS  4

static const char *const SB1_BASE_NAMES[SB1_NUM_BASES] = { "C5_L2_R9", "C6_L2_R9" };
static const char *const SB1_NID_NAMES[SB1_NUM_NIDS]   = { "256", "32", "4", "1" };
static const uint32_t SB1_NID_N[SB1_NUM_NIDS]          = { 256u, 32u, 4u, 1u };
static const uint32_t SB1_NID_CYC[SB1_NUM_NIDS]        = { 255u, 31u, 3u, 1u };

#ifndef SB1_DEFAULT_SC_UNROLL_256
#define SB1_DEFAULT_SC_UNROLL_256 4
#endif
#ifndef SB1_DEFAULT_SC_UNROLL_32
#define SB1_DEFAULT_SC_UNROLL_32 4
#endif
#ifndef SB1_DEFAULT_SC_UNROLL_4
#define SB1_DEFAULT_SC_UNROLL_4 2
#endif
#ifndef SB1_DEFAULT_SC_UNROLL_1
#define SB1_DEFAULT_SC_UNROLL_1 2
#endif

#ifndef SB1_DEFAULT_X8_UNROLL_256
#define SB1_DEFAULT_X8_UNROLL_256 4
#endif
#ifndef SB1_DEFAULT_X8_UNROLL_32
#define SB1_DEFAULT_X8_UNROLL_32 4
#endif
#ifndef SB1_DEFAULT_X8_UNROLL_4
#define SB1_DEFAULT_X8_UNROLL_4 2
#endif
#ifndef SB1_DEFAULT_X8_UNROLL_1
#define SB1_DEFAULT_X8_UNROLL_1 2
#endif

// ----------------------------------------------------------------------
// Bit-Exact Scalar & AVX2 Primitives (Opsi_A3 + R9 + L2 + Split-Carry Weyl)
// ----------------------------------------------------------------------

#define SB1_GUARD_L  0x38916df4u
#define SB1_GUARD_M  0x6c26fc92u
#define SB1_GUARD_L2 0x3eb13b90u
#define SB1_GUARD_M2 0x392456deu

typedef uint32_t sb1_u32x8 __attribute__((vector_size(32)));

static inline __attribute__((always_inline)) uint32_t sb1_rot32(uint32_t n, uint32_t r) {
    uint32_t s = r & 31u;
    return (n << s) | (n >> ((-s) & 31u));
}

static inline __attribute__((always_inline)) uint32_t sb1_rot32_c(uint32_t n, uint32_t s) {
    return (n << s) | (n >> (32u - s));
}

static inline __attribute__((always_inline)) uint32_t sb1_fmix32(uint32_t h) {
    h ^= h >> 16;
    h *= 0x85ebca6bu;
    h ^= h >> 13;
    h *= 0xc2b2ae35u;
    h ^= h >> 16;
    return h;
}

static inline __attribute__((always_inline)) void sb1_derive_m_A3(
    uint32_t key, uint32_t addr_hi, uint32_t *step_m_out, uint32_t *k_mix_out) {
    uint32_t p_addr = 0x9e3779b1u * addr_hi;
    uint32_t u_m = (0x06a0dd9bu * key) + p_addr;
    uint32_t v_m = p_addr ^ sb1_rot32_c(key, 17u);
    uint32_t km_k = sb1_fmix32(SB1_GUARD_M  ^ u_m);
    uint32_t km_p = sb1_fmix32(SB1_GUARD_M2 ^ v_m);
    *k_mix_out  = km_k ^ sb1_rot32_c(km_p, 13u);
    *step_m_out = (0x06a0dd9bu * (km_k + km_p)) | 1u;
}

static inline __attribute__((always_inline)) uint32_t sb1_derive_l_A3(
    uint32_t key, uint32_t addr_hi) {
    uint32_t p_addr = 0x85ebca77u * addr_hi;
    uint32_t u_l = (0x9e3779b7u * key) + p_addr;
    uint32_t v_l = p_addr ^ sb1_rot32_c(key, 15u);
    uint32_t kl_k = sb1_fmix32(SB1_GUARD_L  ^ u_l);
    uint32_t kl_p = sb1_fmix32(SB1_GUARD_L2 ^ v_l);
    return (0x9e3779b7u * (kl_k + kl_p)) | 1u;
}

static inline __attribute__((always_inline)) uint32_t sb1_weyl_fold_sc(
    const uint32_t *wc, int limbs) {
    if (limbs == 4) {
        return wc[0]
             ^ sb1_rot32_c(wc[1], 7u)
             ^ sb1_rot32_c(wc[2], 13u)
             ^ sb1_rot32_c(wc[3], 23u);
    }
    return wc[0]
         ^ sb1_rot32_c(wc[1], 5u)
         ^ sb1_rot32_c(wc[2], 11u)
         ^ sb1_rot32_c(wc[3], 17u)
         ^ sb1_rot32_c(wc[4], 23u)
         ^ sb1_rot32_c(wc[5], 3u)
         ^ sb1_rot32_c(wc[6], 15u)
         ^ sb1_rot32_c(wc[7], 29u);
}

static inline __attribute__((always_inline)) void sb1_weyl_step_sc(
    uint32_t *wc, const uint32_t *sc, int limbs) {
    uint64_t t = (uint64_t)wc[0] + (uint64_t)sc[0];
    wc[0] = (uint32_t)t;
    uint64_t c = t >> 32;
    for (int j = 1; j < limbs - 1; ++j) {
        t = (uint64_t)wc[j] + (uint64_t)sc[j] + c;
        wc[j] = (uint32_t)t;
        c = t >> 32;
    }
    wc[limbs - 1] = wc[limbs - 1] + sc[limbs - 1] + (uint32_t)c;
}

static inline __attribute__((always_inline)) void sb1_weyl_init_sc(
    uint32_t *wc, uint32_t *sc, uint32_t step_l, uint32_t k_mix, int limbs) {
    sc[0] = step_l;
    wc[0] = step_l;
    for (int j = 1; j < limbs; ++j) {
        uint32_t ju = (uint32_t)j;
        sc[j] = sb1_fmix32(step_l ^ (k_mix + (ju * 0x9e3779b9u)));
        wc[j] = sb1_fmix32(k_mix  ^ (step_l + (ju * 0x85ebca6bu)));
    }
}

static inline __attribute__((always_inline)) uint32_t sb1_scrambler_sc(uint32_t a, uint32_t b) {
    uint32_t u = a ^ (a >> 13u);
    uint32_t c = sb1_rot32_c(u, 11u) ^ b;
    return c ^ (c >> 17u);
}

// AVX2 x8 Primitives
static inline __attribute__((always_inline)) sb1_u32x8 sb1_splat_x8(uint32_t x) {
    return (sb1_u32x8){x, x, x, x, x, x, x, x};
}

static inline __attribute__((always_inline)) sb1_u32x8 sb1_rot32_x8(sb1_u32x8 n, sb1_u32x8 r) {
    sb1_u32x8 s = r & 31u;
    sb1_u32x8 ns = (0u - s) & 31u;
    return (n << s) | (n >> ns);
}

static inline __attribute__((always_inline)) sb1_u32x8 sb1_rot32_c_x8(sb1_u32x8 n, uint32_t s) {
    return (n << s) | (n >> (32u - s));
}

static inline __attribute__((always_inline)) sb1_u32x8 sb1_fmix32_x8(sb1_u32x8 h) {
    h ^= h >> 16;
    h *= 0x85ebca6bu;
    h ^= h >> 13;
    h *= 0xc2b2ae35u;
    h ^= h >> 16;
    return h;
}

static inline __attribute__((always_inline)) void sb1_derive_m_x8_A3(
    sb1_u32x8 vkey, sb1_u32x8 vaddr, sb1_u32x8 *step_m_out, sb1_u32x8 *k_mix_out) {
    sb1_u32x8 p_addr = vaddr * 0x9e3779b1u;
    sb1_u32x8 u_m = (vkey * 0x06a0dd9bu) + p_addr;
    sb1_u32x8 v_m = p_addr ^ sb1_rot32_c_x8(vkey, 17u);
    sb1_u32x8 km_k = sb1_fmix32_x8(sb1_splat_x8(SB1_GUARD_M)  ^ u_m);
    sb1_u32x8 km_p = sb1_fmix32_x8(sb1_splat_x8(SB1_GUARD_M2) ^ v_m);
    *k_mix_out  = km_k ^ sb1_rot32_c_x8(km_p, 13u);
    *step_m_out = ((km_k + km_p) * 0x06a0dd9bu) | 1u;
}

static inline __attribute__((always_inline)) sb1_u32x8 sb1_derive_l_x8_A3(
    sb1_u32x8 vkey, sb1_u32x8 vaddr) {
    sb1_u32x8 p_addr = vaddr * 0x85ebca77u;
    sb1_u32x8 u_l = (vkey * 0x9e3779b7u) + p_addr;
    sb1_u32x8 v_l = p_addr ^ sb1_rot32_c_x8(vkey, 15u);
    sb1_u32x8 kl_k = sb1_fmix32_x8(sb1_splat_x8(SB1_GUARD_L)  ^ u_l);
    sb1_u32x8 kl_p = sb1_fmix32_x8(sb1_splat_x8(SB1_GUARD_L2) ^ v_l);
    return ((kl_k + kl_p) * 0x9e3779b7u) | 1u;
}

static inline __attribute__((always_inline)) sb1_u32x8 sb1_weyl_fold_x8(
    const sb1_u32x8 *wc, int limbs) {
    if (limbs == 4) {
        return wc[0]
             ^ sb1_rot32_c_x8(wc[1], 7u)
             ^ sb1_rot32_c_x8(wc[2], 13u)
             ^ sb1_rot32_c_x8(wc[3], 23u);
    }
    return wc[0]
         ^ sb1_rot32_c_x8(wc[1], 5u)
         ^ sb1_rot32_c_x8(wc[2], 11u)
         ^ sb1_rot32_c_x8(wc[3], 17u)
         ^ sb1_rot32_c_x8(wc[4], 23u)
         ^ sb1_rot32_c_x8(wc[5], 3u)
         ^ sb1_rot32_c_x8(wc[6], 15u)
         ^ sb1_rot32_c_x8(wc[7], 29u);
}

static inline __attribute__((always_inline)) void sb1_weyl_step_x8(
    sb1_u32x8 *wc, const sb1_u32x8 *sc, int limbs) {
    sb1_u32x8 a0 = wc[0], b0 = sc[0];
    sb1_u32x8 s0 = a0 + b0;
    wc[0] = s0;
    sb1_u32x8 carry = ((a0 & b0) | ((a0 | b0) & ~s0)) >> 31u;
    for (int j = 1; j < limbs - 1; ++j) {
        sb1_u32x8 aj = wc[j], bj = sc[j];
        sb1_u32x8 sj = aj + bj + carry;
        wc[j] = sj;
        carry = ((aj & bj) | ((aj | bj) & ~sj)) >> 31u;
    }
    wc[limbs - 1] = wc[limbs - 1] + sc[limbs - 1] + carry;
}

static inline __attribute__((always_inline)) void sb1_weyl_init_x8(
    sb1_u32x8 *wc, sb1_u32x8 *sc, sb1_u32x8 step_l, sb1_u32x8 k_mix, int limbs) {
    sc[0] = step_l;
    wc[0] = step_l;
    for (int j = 1; j < limbs; ++j) {
        uint32_t ju = (uint32_t)j;
        sc[j] = sb1_fmix32_x8(step_l ^ (k_mix + sb1_splat_x8(ju * 0x9e3779b9u)));
        wc[j] = sb1_fmix32_x8(k_mix  ^ (step_l + sb1_splat_x8(ju * 0x85ebca6bu)));
    }
}

static inline __attribute__((always_inline)) sb1_u32x8 sb1_scrambler_x8(sb1_u32x8 a, sb1_u32x8 b) {
    sb1_u32x8 u = a ^ (a >> 13u);
    sb1_u32x8 c = sb1_rot32_c_x8(u, 11u) ^ b;
    return c ^ (c >> 17u);
}

static inline __attribute__((always_inline)) void sb1_store_x8(uint32_t *out, sb1_u32x8 v) {
    memcpy(out, &v, 32);
}

// ----------------------------------------------------------------------
// Pillar A: Zero-Stack Register-Only Single-Cycle (1 <= count <= N - 1)
// ----------------------------------------------------------------------

static inline __attribute__((always_inline)) void sb1_single_sc_core(
    uint32_t N, uint32_t LOG2_N, int UNROLL,
    uint32_t step_m, uint32_t k_mix, size_t count, uint32_t * restrict out) {
    uint32_t acc = step_m << LOG2_N;
    uint32_t s = k_mix << 1;

    if (count == 1u) {
        uint32_t m0 = sb1_rot32(acc, k_mix ^ (N - 1u));
        uint32_t a0 = m0 ^ s;
        uint32_t s1 = k_mix + a0;
        out[0] = sb1_scrambler_sc(a0, s1 ^ m0);
        return;
    }
    if (count == 2u) {
        uint32_t m0 = sb1_rot32(acc,          k_mix ^ (N - 1u));
        uint32_t m1 = sb1_rot32(acc - step_m, k_mix ^ (N - 2u));
        uint32_t a0 = m0 ^ s;  uint32_t s1 = k_mix + a0; uint32_t b0 = s1 ^ m0;
        uint32_t a1 = m1 ^ s1; uint32_t s2 = k_mix + a1; uint32_t b1 = s2 ^ m1;
        out[0] = sb1_scrambler_sc(a0, b0);
        out[1] = sb1_scrambler_sc(a1, b1);
        return;
    }
    if (count == 3u) {
        uint32_t step_m2 = step_m << 1;
        uint32_t m0 = sb1_rot32(acc,           k_mix ^ (N - 1u));
        uint32_t m1 = sb1_rot32(acc - step_m,  k_mix ^ (N - 2u));
        uint32_t m2 = sb1_rot32(acc - step_m2, k_mix ^ (N - 3u));
        uint32_t a0 = m0 ^ s;  uint32_t s1 = k_mix + a0; uint32_t b0 = s1 ^ m0;
        uint32_t a1 = m1 ^ s1; uint32_t s2 = k_mix + a1; uint32_t b1 = s2 ^ m1;
        uint32_t a2 = m2 ^ s2; uint32_t s3 = k_mix + a2; uint32_t b2 = s3 ^ m2;
        out[0] = sb1_scrambler_sc(a0, b0);
        out[1] = sb1_scrambler_sc(a1, b1);
        out[2] = sb1_scrambler_sc(a2, b2);
        return;
    }

    uint32_t i = N - 1u;
    size_t rem = count;
    uint32_t step_m2 = step_m << 1;

    if (UNROLL == 4) {
        uint32_t step_m3 = step_m2 + step_m;
        uint32_t step_m4 = step_m << 2;
        while (rem >= 4u) {
            uint32_t m0 = sb1_rot32(acc,           k_mix ^ i);
            uint32_t m1 = sb1_rot32(acc - step_m,  k_mix ^ (i - 1u));
            uint32_t m2 = sb1_rot32(acc - step_m2, k_mix ^ (i - 2u));
            uint32_t m3 = sb1_rot32(acc - step_m3, k_mix ^ (i - 3u));
            uint32_t a0 = m0 ^ s;  uint32_t s1 = k_mix + a0; uint32_t b0 = s1 ^ m0;
            uint32_t a1 = m1 ^ s1; uint32_t s2 = k_mix + a1; uint32_t b1 = s2 ^ m1;
            uint32_t a2 = m2 ^ s2; uint32_t s3 = k_mix + a2; uint32_t b2 = s3 ^ m2;
            uint32_t a3 = m3 ^ s3; s           = k_mix + a3; uint32_t b3 = s  ^ m3;
            out[0] = sb1_scrambler_sc(a0, b0);
            out[1] = sb1_scrambler_sc(a1, b1);
            out[2] = sb1_scrambler_sc(a2, b2);
            out[3] = sb1_scrambler_sc(a3, b3);
            out += 4; acc -= step_m4; i -= 4u; rem -= 4u;
        }
    }
    while (rem >= 2u) {
        uint32_t m0 = sb1_rot32(acc,          k_mix ^ i);
        uint32_t m1 = sb1_rot32(acc - step_m, k_mix ^ (i - 1u));
        uint32_t a0 = m0 ^ s;  uint32_t s1 = k_mix + a0; uint32_t b0 = s1 ^ m0;
        uint32_t a1 = m1 ^ s1; s           = k_mix + a1; uint32_t b1 = s  ^ m1;
        out[0] = sb1_scrambler_sc(a0, b0);
        out[1] = sb1_scrambler_sc(a1, b1);
        out += 2; acc -= step_m2; i -= 2u; rem -= 2u;
    }
    if (rem == 1u) {
        uint32_t m0 = sb1_rot32(acc, k_mix ^ i);
        uint32_t a0 = m0 ^ s;
        uint32_t s1 = k_mix + a0;
        out[0] = sb1_scrambler_sc(a0, s1 ^ m0);
    }
}

static inline __attribute__((always_inline)) void sb1_single_x8_core(
    uint32_t N, uint32_t LOG2_N, int UNROLL,
    sb1_u32x8 step_m, sb1_u32x8 k_mix, size_t count, uint32_t * restrict out) {
    sb1_u32x8 acc = step_m << LOG2_N;
    sb1_u32x8 s = k_mix << 1;

    if (count == 1u) {
        sb1_u32x8 m0 = sb1_rot32_x8(acc, k_mix ^ sb1_splat_x8(N - 1u));
        sb1_u32x8 a0 = m0 ^ s;
        sb1_u32x8 s1 = k_mix + a0;
        sb1_store_x8(out, sb1_scrambler_x8(a0, s1 ^ m0));
        return;
    }
    if (count == 2u) {
        sb1_u32x8 m0 = sb1_rot32_x8(acc,          k_mix ^ sb1_splat_x8(N - 1u));
        sb1_u32x8 m1 = sb1_rot32_x8(acc - step_m, k_mix ^ sb1_splat_x8(N - 2u));
        sb1_u32x8 a0 = m0 ^ s;  sb1_u32x8 s1 = k_mix + a0; sb1_u32x8 b0 = s1 ^ m0;
        sb1_u32x8 a1 = m1 ^ s1; sb1_u32x8 s2 = k_mix + a1; sb1_u32x8 b1 = s2 ^ m1;
        sb1_store_x8(out,     sb1_scrambler_x8(a0, b0));
        sb1_store_x8(out + 8, sb1_scrambler_x8(a1, b1));
        return;
    }
    if (count == 3u) {
        sb1_u32x8 step_m2 = step_m << 1;
        sb1_u32x8 m0 = sb1_rot32_x8(acc,           k_mix ^ sb1_splat_x8(N - 1u));
        sb1_u32x8 m1 = sb1_rot32_x8(acc - step_m,  k_mix ^ sb1_splat_x8(N - 2u));
        sb1_u32x8 m2 = sb1_rot32_x8(acc - step_m2, k_mix ^ sb1_splat_x8(N - 3u));
        sb1_u32x8 a0 = m0 ^ s;  sb1_u32x8 s1 = k_mix + a0; sb1_u32x8 b0 = s1 ^ m0;
        sb1_u32x8 a1 = m1 ^ s1; sb1_u32x8 s2 = k_mix + a1; sb1_u32x8 b1 = s2 ^ m1;
        sb1_u32x8 a2 = m2 ^ s2; sb1_u32x8 s3 = k_mix + a2; sb1_u32x8 b2 = s3 ^ m2;
        sb1_store_x8(out,      sb1_scrambler_x8(a0, b0));
        sb1_store_x8(out + 8,  sb1_scrambler_x8(a1, b1));
        sb1_store_x8(out + 16, sb1_scrambler_x8(a2, b2));
        return;
    }

    uint32_t i = N - 1u;
    size_t rem = count;
    sb1_u32x8 step_m2 = step_m << 1;

    if (UNROLL == 4) {
        sb1_u32x8 step_m3 = step_m2 + step_m;
        sb1_u32x8 step_m4 = step_m << 2;
        while (rem >= 4u) {
            sb1_u32x8 m0 = sb1_rot32_x8(acc,           k_mix ^ sb1_splat_x8(i));
            sb1_u32x8 m1 = sb1_rot32_x8(acc - step_m,  k_mix ^ sb1_splat_x8(i - 1u));
            sb1_u32x8 m2 = sb1_rot32_x8(acc - step_m2, k_mix ^ sb1_splat_x8(i - 2u));
            sb1_u32x8 m3 = sb1_rot32_x8(acc - step_m3, k_mix ^ sb1_splat_x8(i - 3u));
            sb1_u32x8 a0 = m0 ^ s;  sb1_u32x8 s1 = k_mix + a0; sb1_u32x8 b0 = s1 ^ m0;
            sb1_u32x8 a1 = m1 ^ s1; sb1_u32x8 s2 = k_mix + a1; sb1_u32x8 b1 = s2 ^ m1;
            sb1_u32x8 a2 = m2 ^ s2; sb1_u32x8 s3 = k_mix + a2; sb1_u32x8 b2 = s3 ^ m2;
            sb1_u32x8 a3 = m3 ^ s3; s            = k_mix + a3; sb1_u32x8 b3 = s  ^ m3;
            sb1_store_x8(out,      sb1_scrambler_x8(a0, b0));
            sb1_store_x8(out + 8,  sb1_scrambler_x8(a1, b1));
            sb1_store_x8(out + 16, sb1_scrambler_x8(a2, b2));
            sb1_store_x8(out + 24, sb1_scrambler_x8(a3, b3));
            out += 32; acc -= step_m4; i -= 4u; rem -= 4u;
        }
    }
    while (rem >= 2u) {
        sb1_u32x8 m0 = sb1_rot32_x8(acc,          k_mix ^ sb1_splat_x8(i));
        sb1_u32x8 m1 = sb1_rot32_x8(acc - step_m, k_mix ^ sb1_splat_x8(i - 1u));
        sb1_u32x8 a0 = m0 ^ s;  sb1_u32x8 s1 = k_mix + a0; sb1_u32x8 b0 = s1 ^ m0;
        sb1_u32x8 a1 = m1 ^ s1; s            = k_mix + a1; sb1_u32x8 b1 = s  ^ m1;
        sb1_store_x8(out,     sb1_scrambler_x8(a0, b0));
        sb1_store_x8(out + 8, sb1_scrambler_x8(a1, b1));
        out += 16; acc -= step_m2; i -= 2u; rem -= 2u;
    }
    if (rem == 1u) {
        sb1_u32x8 m0 = sb1_rot32_x8(acc, k_mix ^ sb1_splat_x8(i));
        sb1_u32x8 a0 = m0 ^ s;
        sb1_u32x8 s1 = k_mix + a0;
        sb1_store_x8(out, sb1_scrambler_x8(a0, s1 ^ m0));
    }
}

// ----------------------------------------------------------------------
// Pillar B1: Register-Resident N = 1 (Zero Stack M[] for ALL K)
// ----------------------------------------------------------------------

static inline __attribute__((always_inline)) void sb1_mc_n1_sc_core(
    int LIMBS, int UNROLL,
    uint32_t key, uint32_t addr_hi, size_t count, uint32_t * restrict out) {
    uint32_t step_m, k_mix;
    sb1_derive_m_A3(key, addr_hi, &step_m, &k_mix);
    uint32_t m0 = sb1_rot32(step_m, k_mix);
    uint32_t cons = k_mix;
    uint32_t step_l = sb1_derive_l_A3(key, addr_hi);
    uint32_t step_l2 = step_l << 1;
    uint32_t wc[8], sc[8];
    sb1_weyl_init_sc(wc, sc, step_l, k_mix, LIMBS);

    size_t n_full = count - 1u;
    size_t cy = 0u;
    if (UNROLL == 4) {
        for (; cy + 2u <= n_full; cy += 2u) {
            // Cycle A
            {
                uint32_t s = cons << 1;
                uint32_t a = m0 ^ s;
                s = cons + a;
                uint32_t wl = sb1_weyl_fold_sc(wc, LIMBS);
                uint32_t c = sb1_scrambler_sc(a, s ^ m0);
                out[0] = c;
                uint32_t li = sb1_rot32_c((wl + step_l) ^ cons, 13u);
                uint32_t l0 = wl + step_l2;
                sb1_weyl_step_sc(wc, sc, LIMBS);
                m0 += li + l0;
                cons ^= (c + s + l0);
            }
            // Cycle B
            {
                uint32_t s = cons << 1;
                uint32_t a = m0 ^ s;
                s = cons + a;
                uint32_t wl = sb1_weyl_fold_sc(wc, LIMBS);
                uint32_t c = sb1_scrambler_sc(a, s ^ m0);
                out[1] = c;
                uint32_t li = sb1_rot32_c((wl + step_l) ^ cons, 13u);
                uint32_t l0 = wl + step_l2;
                sb1_weyl_step_sc(wc, sc, LIMBS);
                m0 += li + l0;
                cons ^= (c + s + l0);
            }
            out += 2;
        }
    }
    for (; cy < n_full; ++cy) {
        uint32_t s = cons << 1;
        uint32_t a = m0 ^ s;
        s = cons + a;
        uint32_t wl = sb1_weyl_fold_sc(wc, LIMBS);
        uint32_t c = sb1_scrambler_sc(a, s ^ m0);
        *out++ = c;
        uint32_t li = sb1_rot32_c((wl + step_l) ^ cons, 13u);
        uint32_t l0 = wl + step_l2;
        sb1_weyl_step_sc(wc, sc, LIMBS);
        m0 += li + l0;
        cons ^= (c + s + l0);
    }
    // Final tail word
    uint32_t s = cons << 1;
    uint32_t a = m0 ^ s;
    s = cons + a;
    *out = sb1_scrambler_sc(a, s ^ m0);
}

static inline __attribute__((always_inline)) void sb1_mc_n1_x8_core(
    int LIMBS, int UNROLL,
    const uint32_t keys[8], const uint32_t addrs[8],
    size_t count, uint32_t * restrict out) {
    sb1_u32x8 vkey, vaddr;
    memcpy(&vkey, keys, 32);
    memcpy(&vaddr, addrs, 32);
    sb1_u32x8 step_m, k_mix;
    sb1_derive_m_x8_A3(vkey, vaddr, &step_m, &k_mix);
    sb1_u32x8 m0 = sb1_rot32_x8(step_m, k_mix);
    sb1_u32x8 cons = k_mix;
    sb1_u32x8 step_l = sb1_derive_l_x8_A3(vkey, vaddr);
    sb1_u32x8 step_l2 = step_l << 1;
    sb1_u32x8 wc[8], sc[8];
    sb1_weyl_init_x8(wc, sc, step_l, k_mix, LIMBS);

    size_t n_full = count - 1u;
    size_t cy = 0u;
    if (UNROLL == 4) {
        for (; cy + 2u <= n_full; cy += 2u) {
            {
                sb1_u32x8 s = cons << 1;
                sb1_u32x8 a = m0 ^ s;
                s = cons + a;
                sb1_u32x8 wl = sb1_weyl_fold_x8(wc, LIMBS);
                sb1_u32x8 c = sb1_scrambler_x8(a, s ^ m0);
                sb1_store_x8(out, c);
                sb1_u32x8 li = sb1_rot32_c_x8((wl + step_l) ^ cons, 13u);
                sb1_u32x8 l0 = wl + step_l2;
                sb1_weyl_step_x8(wc, sc, LIMBS);
                m0 += li + l0;
                cons ^= (c + s + l0);
            }
            {
                sb1_u32x8 s = cons << 1;
                sb1_u32x8 a = m0 ^ s;
                s = cons + a;
                sb1_u32x8 wl = sb1_weyl_fold_x8(wc, LIMBS);
                sb1_u32x8 c = sb1_scrambler_x8(a, s ^ m0);
                sb1_store_x8(out + 8, c);
                sb1_u32x8 li = sb1_rot32_c_x8((wl + step_l) ^ cons, 13u);
                sb1_u32x8 l0 = wl + step_l2;
                sb1_weyl_step_x8(wc, sc, LIMBS);
                m0 += li + l0;
                cons ^= (c + s + l0);
            }
            out += 16;
        }
    }
    for (; cy < n_full; ++cy) {
        sb1_u32x8 s = cons << 1;
        sb1_u32x8 a = m0 ^ s;
        s = cons + a;
        sb1_u32x8 wl = sb1_weyl_fold_x8(wc, LIMBS);
        sb1_u32x8 c = sb1_scrambler_x8(a, s ^ m0);
        sb1_store_x8(out, c);
        out += 8;
        sb1_u32x8 li = sb1_rot32_c_x8((wl + step_l) ^ cons, 13u);
        sb1_u32x8 l0 = wl + step_l2;
        sb1_weyl_step_x8(wc, sc, LIMBS);
        m0 += li + l0;
        cons ^= (c + s + l0);
    }
    sb1_u32x8 s = cons << 1;
    sb1_u32x8 a = m0 ^ s;
    s = cons + a;
    sb1_store_x8(out, sb1_scrambler_x8(a, s ^ m0));
}

// ----------------------------------------------------------------------
// Pillar B2: Register-Resident N = 4 (m3, m2, m1 in registers; zero M[])
// ----------------------------------------------------------------------

static inline __attribute__((always_inline)) void sb1_mc_n4_sc_core(
    int LIMBS, int UNROLL,
    uint32_t key, uint32_t addr_hi, size_t count, uint32_t * restrict out) {
    uint32_t step_m, k_mix;
    sb1_derive_m_A3(key, addr_hi, &step_m, &k_mix);
    uint32_t step_l  = sb1_derive_l_A3(key, addr_hi);
    uint32_t step_l2 = step_l << 1;
    uint32_t step_l3 = step_l2 + step_l;
    uint32_t step_l4 = step_l << 2;
    uint32_t wc[8], sc[8];
    sb1_weyl_init_sc(wc, sc, step_l, k_mix, LIMBS);

    uint32_t acc3 = step_m << 2;
    uint32_t m3 = sb1_rot32(acc3,          k_mix ^ 3u);
    uint32_t m2 = sb1_rot32(acc3 - step_m, k_mix ^ 2u);
    uint32_t m1 = sb1_rot32(step_m << 1,   k_mix ^ 1u);
    uint32_t cons = k_mix;

    size_t n_full = (count - 1u) / 3u;
    size_t rem = count - n_full * 3u;
    size_t cy = 0u;

    if (UNROLL == 4) {
        for (; cy + 2u <= n_full; cy += 2u) {
            for (int rep = 0; rep < 2; ++rep) {
                uint32_t s0 = cons << 1;
                uint32_t a0 = m3 ^ s0; uint32_t s1 = cons + a0; uint32_t b0 = s1 ^ m3;
                uint32_t a1 = m2 ^ s1; uint32_t s2 = cons + a1; uint32_t b1 = s2 ^ m2;
                uint32_t a2 = m1 ^ s2; uint32_t s3 = cons + a2; uint32_t b2 = s3 ^ m1;
                uint32_t wl = sb1_weyl_fold_sc(wc, LIMBS);
                uint32_t c0 = sb1_scrambler_sc(a0, b0);
                uint32_t c1 = sb1_scrambler_sc(a1, b1);
                uint32_t c2 = sb1_scrambler_sc(a2, b2);
                out[0] = c0; out[1] = c1; out[2] = c2; out += 3;
                uint32_t l0_term = wl + step_l4;
                m3 += sb1_rot32_c((wl + step_l)  ^ cons, 13u);
                m2 += sb1_rot32_c((wl + step_l2) ^ c0,   13u);
                m1 += sb1_rot32_c((wl + step_l3) ^ c1,   13u);
                sb1_weyl_step_sc(wc, sc, LIMBS);
                cons ^= (c2 + s3 + l0_term);
            }
        }
    }
    for (; cy < n_full; ++cy) {
        uint32_t s0 = cons << 1;
        uint32_t a0 = m3 ^ s0; uint32_t s1 = cons + a0; uint32_t b0 = s1 ^ m3;
        uint32_t a1 = m2 ^ s1; uint32_t s2 = cons + a1; uint32_t b1 = s2 ^ m2;
        uint32_t a2 = m1 ^ s2; uint32_t s3 = cons + a2; uint32_t b2 = s3 ^ m1;
        uint32_t wl = sb1_weyl_fold_sc(wc, LIMBS);
        uint32_t c0 = sb1_scrambler_sc(a0, b0);
        uint32_t c1 = sb1_scrambler_sc(a1, b1);
        uint32_t c2 = sb1_scrambler_sc(a2, b2);
        out[0] = c0; out[1] = c1; out[2] = c2; out += 3;
        uint32_t l0_term = wl + step_l4;
        m3 += sb1_rot32_c((wl + step_l)  ^ cons, 13u);
        m2 += sb1_rot32_c((wl + step_l2) ^ c0,   13u);
        m1 += sb1_rot32_c((wl + step_l3) ^ c1,   13u);
        sb1_weyl_step_sc(wc, sc, LIMBS);
        cons ^= (c2 + s3 + l0_term);
    }

    // Final tail (rem in {1, 2, 3})
    uint32_t s0 = cons << 1;
    uint32_t a0 = m3 ^ s0; uint32_t s1 = cons + a0;
    out[0] = sb1_scrambler_sc(a0, s1 ^ m3);
    if (rem >= 2u) {
        uint32_t a1 = m2 ^ s1; uint32_t s2 = cons + a1;
        out[1] = sb1_scrambler_sc(a1, s2 ^ m2);
        if (rem == 3u) {
            uint32_t a2 = m1 ^ s2; uint32_t s3 = cons + a2;
            out[2] = sb1_scrambler_sc(a2, s3 ^ m1);
        }
    }
}

static inline __attribute__((always_inline)) void sb1_mc_n4_x8_core(
    int LIMBS, int UNROLL,
    const uint32_t keys[8], const uint32_t addrs[8],
    size_t count, uint32_t * restrict out) {
    sb1_u32x8 vkey, vaddr;
    memcpy(&vkey, keys, 32);
    memcpy(&vaddr, addrs, 32);
    sb1_u32x8 step_m, k_mix;
    sb1_derive_m_x8_A3(vkey, vaddr, &step_m, &k_mix);
    sb1_u32x8 step_l  = sb1_derive_l_x8_A3(vkey, vaddr);
    sb1_u32x8 step_l2 = step_l << 1;
    sb1_u32x8 step_l3 = step_l2 + step_l;
    sb1_u32x8 step_l4 = step_l << 2;
    sb1_u32x8 wc[8], sc[8];
    sb1_weyl_init_x8(wc, sc, step_l, k_mix, LIMBS);

    sb1_u32x8 acc3 = step_m << 2;
    sb1_u32x8 m3 = sb1_rot32_x8(acc3,          k_mix ^ sb1_splat_x8(3u));
    sb1_u32x8 m2 = sb1_rot32_x8(acc3 - step_m, k_mix ^ sb1_splat_x8(2u));
    sb1_u32x8 m1 = sb1_rot32_x8(step_m << 1,   k_mix ^ sb1_splat_x8(1u));
    sb1_u32x8 cons = k_mix;

    size_t n_full = (count - 1u) / 3u;
    size_t rem = count - n_full * 3u;
    size_t cy = 0u;

    if (UNROLL == 4) {
        for (; cy + 2u <= n_full; cy += 2u) {
            for (int rep = 0; rep < 2; ++rep) {
                sb1_u32x8 s0 = cons << 1;
                sb1_u32x8 a0 = m3 ^ s0; sb1_u32x8 s1 = cons + a0; sb1_u32x8 b0 = s1 ^ m3;
                sb1_u32x8 a1 = m2 ^ s1; sb1_u32x8 s2 = cons + a1; sb1_u32x8 b1 = s2 ^ m2;
                sb1_u32x8 a2 = m1 ^ s2; sb1_u32x8 s3 = cons + a2; sb1_u32x8 b2 = s3 ^ m1;
                sb1_u32x8 wl = sb1_weyl_fold_x8(wc, LIMBS);
                sb1_u32x8 c0 = sb1_scrambler_x8(a0, b0);
                sb1_u32x8 c1 = sb1_scrambler_x8(a1, b1);
                sb1_u32x8 c2 = sb1_scrambler_x8(a2, b2);
                sb1_store_x8(out,      c0);
                sb1_store_x8(out + 8,  c1);
                sb1_store_x8(out + 16, c2);
                out += 24;
                sb1_u32x8 l0_term = wl + step_l4;
                m3 += sb1_rot32_c_x8((wl + step_l)  ^ cons, 13u);
                m2 += sb1_rot32_c_x8((wl + step_l2) ^ c0,   13u);
                m1 += sb1_rot32_c_x8((wl + step_l3) ^ c1,   13u);
                sb1_weyl_step_x8(wc, sc, LIMBS);
                cons ^= (c2 + s3 + l0_term);
            }
        }
    }
    for (; cy < n_full; ++cy) {
        sb1_u32x8 s0 = cons << 1;
        sb1_u32x8 a0 = m3 ^ s0; sb1_u32x8 s1 = cons + a0; sb1_u32x8 b0 = s1 ^ m3;
        sb1_u32x8 a1 = m2 ^ s1; sb1_u32x8 s2 = cons + a1; sb1_u32x8 b1 = s2 ^ m2;
        sb1_u32x8 a2 = m1 ^ s2; sb1_u32x8 s3 = cons + a2; sb1_u32x8 b2 = s3 ^ m1;
        sb1_u32x8 wl = sb1_weyl_fold_x8(wc, LIMBS);
        sb1_u32x8 c0 = sb1_scrambler_x8(a0, b0);
        sb1_u32x8 c1 = sb1_scrambler_x8(a1, b1);
        sb1_u32x8 c2 = sb1_scrambler_x8(a2, b2);
        sb1_store_x8(out,      c0);
        sb1_store_x8(out + 8,  c1);
        sb1_store_x8(out + 16, c2);
        out += 24;
        sb1_u32x8 l0_term = wl + step_l4;
        m3 += sb1_rot32_c_x8((wl + step_l)  ^ cons, 13u);
        m2 += sb1_rot32_c_x8((wl + step_l2) ^ c0,   13u);
        m1 += sb1_rot32_c_x8((wl + step_l3) ^ c1,   13u);
        sb1_weyl_step_x8(wc, sc, LIMBS);
        cons ^= (c2 + s3 + l0_term);
    }

    sb1_u32x8 s0 = cons << 1;
    sb1_u32x8 a0 = m3 ^ s0; sb1_u32x8 s1 = cons + a0;
    sb1_store_x8(out, sb1_scrambler_x8(a0, s1 ^ m3));
    if (rem >= 2u) {
        sb1_u32x8 a1 = m2 ^ s1; sb1_u32x8 s2 = cons + a1;
        sb1_store_x8(out + 8, sb1_scrambler_x8(a1, s2 ^ m2));
        if (rem == 3u) {
            sb1_u32x8 a2 = m1 ^ s2; sb1_u32x8 s3 = cons + a2;
            sb1_store_x8(out + 16, sb1_scrambler_x8(a2, s3 ^ m1));
        }
    }
}

// ----------------------------------------------------------------------
// Pillar B3: Fused On-The-Fly Cycle-1 + Unrolled Steady-State (N = 32, 256)
// ----------------------------------------------------------------------

static inline __attribute__((always_inline)) void sb1_mc_large_sc_core(
    uint32_t N, uint32_t LOG2_N, int LIMBS, int UNROLL,
    uint32_t key, uint32_t addr_hi, size_t count,
    uint32_t * restrict M, uint32_t * restrict out) {
    uint32_t step_m, k_mix;
    sb1_derive_m_A3(key, addr_hi, &step_m, &k_mix);

    const uint32_t cyc = N - 1u;
    uint32_t step_l  = sb1_derive_l_A3(key, addr_hi);
    uint32_t step_l2 = step_l << 1;
    uint32_t step_l3 = step_l2 + step_l;
    uint32_t step_l4 = step_l << 2;
    uint32_t wc[8], sc[8];
    sb1_weyl_init_sc(wc, sc, step_l, k_mix, LIMBS);

    uint32_t cons = k_mix;
    size_t n_full = (count - 1u) / cyc;
    size_t rem = count - n_full * cyc;

    // --- Fused Cycle 1: materialize M^(0)[i] on-the-fly, emit c, write M^(1)[i] ---
    {
        uint32_t s = cons << 1;
        uint32_t wl = sb1_weyl_fold_sc(wc, LIMBS);
        uint32_t c_prev = cons;
        uint32_t acc = step_m << LOG2_N;
        uint32_t step_m2 = step_m << 1;

        if (UNROLL == 4) {
            uint32_t step_m3 = step_m2 + step_m;
            uint32_t step_m4 = step_m << 2;
            for (uint32_t i = N - 1u; i >= 7u; i -= 4u) {
                uint32_t m0 = sb1_rot32(acc,           k_mix ^ i);
                uint32_t m1 = sb1_rot32(acc - step_m,  k_mix ^ (i - 1u));
                uint32_t m2 = sb1_rot32(acc - step_m2, k_mix ^ (i - 2u));
                uint32_t m3 = sb1_rot32(acc - step_m3, k_mix ^ (i - 3u));
                acc -= step_m4;

                uint32_t a0 = m0 ^ s;  uint32_t s1 = cons + a0; uint32_t b0 = s1 ^ m0;
                uint32_t a1 = m1 ^ s1; uint32_t s2 = cons + a1; uint32_t b1 = s2 ^ m1;
                uint32_t a2 = m2 ^ s2; uint32_t s3 = cons + a2; uint32_t b2 = s3 ^ m2;
                uint32_t a3 = m3 ^ s3; s           = cons + a3; uint32_t b3 = s  ^ m3;

                uint32_t c0 = sb1_scrambler_sc(a0, b0);
                uint32_t c1 = sb1_scrambler_sc(a1, b1);
                uint32_t c2 = sb1_scrambler_sc(a2, b2);
                uint32_t c3 = sb1_scrambler_sc(a3, b3);
                out[0] = c0; out[1] = c1; out[2] = c2; out[3] = c3;
                out += 4;

                uint32_t wl1 = wl + step_l;
                uint32_t wl2 = wl + step_l2;
                uint32_t wl3 = wl + step_l3;
                uint32_t wl4 = wl + step_l4;
                M[i]      = m0 + sb1_rot32_c(wl1 ^ c_prev, 13u);
                M[i - 1u] = m1 + sb1_rot32_c(wl2 ^ c0,     13u);
                M[i - 2u] = m2 + sb1_rot32_c(wl3 ^ c1,     13u);
                M[i - 3u] = m3 + sb1_rot32_c(wl4 ^ c2,     13u);
                c_prev = c3;
                wl = wl4;
            }
            // Constant 3-word epilogue (i = 3, 2, 1)
            uint32_t m0 = sb1_rot32(acc,           k_mix ^ 3u);
            uint32_t m1 = sb1_rot32(acc - step_m,  k_mix ^ 2u);
            uint32_t m2 = sb1_rot32(acc - step_m2, k_mix ^ 1u);
            uint32_t a0 = m0 ^ s;  uint32_t s1 = cons + a0; uint32_t b0 = s1 ^ m0;
            uint32_t a1 = m1 ^ s1; uint32_t s2 = cons + a1; uint32_t b1 = s2 ^ m1;
            uint32_t a2 = m2 ^ s2; s           = cons + a2; uint32_t b2 = s  ^ m2;
            uint32_t c0 = sb1_scrambler_sc(a0, b0);
            uint32_t c1 = sb1_scrambler_sc(a1, b1);
            uint32_t c2 = sb1_scrambler_sc(a2, b2);
            out[0] = c0; out[1] = c1; out[2] = c2; out += 3;
            uint32_t l0_term = wl + step_l4;
            M[3] = m0 + sb1_rot32_c((wl + step_l)  ^ c_prev, 13u);
            M[2] = m1 + sb1_rot32_c((wl + step_l2) ^ c0,     13u);
            M[1] = m2 + sb1_rot32_c((wl + step_l3) ^ c1,     13u);
            sb1_weyl_step_sc(wc, sc, LIMBS);
            cons ^= (c2 + s + l0_term);
        } else {
            for (uint32_t i = N - 1u; i >= 3u; i -= 2u) {
                uint32_t m0 = sb1_rot32(acc,          k_mix ^ i);
                uint32_t m1 = sb1_rot32(acc - step_m, k_mix ^ (i - 1u));
                acc -= step_m2;

                uint32_t a0 = m0 ^ s;  uint32_t s1 = cons + a0; uint32_t b0 = s1 ^ m0;
                uint32_t a1 = m1 ^ s1; s           = cons + a1; uint32_t b1 = s  ^ m1;
                uint32_t c0 = sb1_scrambler_sc(a0, b0);
                uint32_t c1 = sb1_scrambler_sc(a1, b1);
                out[0] = c0; out[1] = c1; out += 2;

                uint32_t wl1 = wl + step_l;
                uint32_t wl2 = wl + step_l2;
                M[i]      = m0 + sb1_rot32_c(wl1 ^ c_prev, 13u);
                M[i - 1u] = m1 + sb1_rot32_c(wl2 ^ c0,     13u);
                c_prev = c1;
                wl = wl2;
            }
            // Constant 1-word epilogue (i = 1)
            uint32_t m0 = sb1_rot32(acc, k_mix ^ 1u);
            uint32_t a0 = m0 ^ s; s = cons + a0;
            uint32_t c0 = sb1_scrambler_sc(a0, s ^ m0);
            *out++ = c0;
            uint32_t l0_term = wl + step_l2;
            M[1] = m0 + sb1_rot32_c((wl + step_l) ^ c_prev, 13u);
            sb1_weyl_step_sc(wc, sc, LIMBS);
            cons ^= (c0 + s + l0_term);
        }
    }

    // --- Steady-State Full Cycles (cy = 1 .. n_full - 1) ---
    for (size_t cy = 1u; cy < n_full; ++cy) {
        uint32_t s = cons << 1;
        uint32_t wl = sb1_weyl_fold_sc(wc, LIMBS);
        uint32_t c_prev = cons;

        if (UNROLL == 4) {
            for (uint32_t i = N - 1u; i >= 7u; i -= 4u) {
                uint32_t m0 = M[i];
                uint32_t m1 = M[i - 1u];
                uint32_t m2 = M[i - 2u];
                uint32_t m3 = M[i - 3u];

                uint32_t a0 = m0 ^ s;  uint32_t s1 = cons + a0; uint32_t b0 = s1 ^ m0;
                uint32_t a1 = m1 ^ s1; uint32_t s2 = cons + a1; uint32_t b1 = s2 ^ m1;
                uint32_t a2 = m2 ^ s2; uint32_t s3 = cons + a2; uint32_t b2 = s3 ^ m2;
                uint32_t a3 = m3 ^ s3; s           = cons + a3; uint32_t b3 = s  ^ m3;

                uint32_t c0 = sb1_scrambler_sc(a0, b0);
                uint32_t c1 = sb1_scrambler_sc(a1, b1);
                uint32_t c2 = sb1_scrambler_sc(a2, b2);
                uint32_t c3 = sb1_scrambler_sc(a3, b3);
                out[0] = c0; out[1] = c1; out[2] = c2; out[3] = c3;
                out += 4;

                uint32_t wl1 = wl + step_l;
                uint32_t wl2 = wl + step_l2;
                uint32_t wl3 = wl + step_l3;
                uint32_t wl4 = wl + step_l4;
                M[i]      = m0 + sb1_rot32_c(wl1 ^ c_prev, 13u);
                M[i - 1u] = m1 + sb1_rot32_c(wl2 ^ c0,     13u);
                M[i - 2u] = m2 + sb1_rot32_c(wl3 ^ c1,     13u);
                M[i - 3u] = m3 + sb1_rot32_c(wl4 ^ c2,     13u);
                c_prev = c3;
                wl = wl4;
            }
            uint32_t m0 = M[3], m1 = M[2], m2 = M[1];
            uint32_t a0 = m0 ^ s;  uint32_t s1 = cons + a0; uint32_t b0 = s1 ^ m0;
            uint32_t a1 = m1 ^ s1; uint32_t s2 = cons + a1; uint32_t b1 = s2 ^ m1;
            uint32_t a2 = m2 ^ s2; s           = cons + a2; uint32_t b2 = s  ^ m2;
            uint32_t c0 = sb1_scrambler_sc(a0, b0);
            uint32_t c1 = sb1_scrambler_sc(a1, b1);
            uint32_t c2 = sb1_scrambler_sc(a2, b2);
            out[0] = c0; out[1] = c1; out[2] = c2; out += 3;
            uint32_t l0_term = wl + step_l4;
            M[3] = m0 + sb1_rot32_c((wl + step_l)  ^ c_prev, 13u);
            M[2] = m1 + sb1_rot32_c((wl + step_l2) ^ c0,     13u);
            M[1] = m2 + sb1_rot32_c((wl + step_l3) ^ c1,     13u);
            sb1_weyl_step_sc(wc, sc, LIMBS);
            cons ^= (c2 + s + l0_term);
        } else {
            for (uint32_t i = N - 1u; i >= 3u; i -= 2u) {
                uint32_t m0 = M[i];
                uint32_t m1 = M[i - 1u];
                uint32_t a0 = m0 ^ s;  uint32_t s1 = cons + a0; uint32_t b0 = s1 ^ m0;
                uint32_t a1 = m1 ^ s1; s           = cons + a1; uint32_t b1 = s  ^ m1;
                uint32_t c0 = sb1_scrambler_sc(a0, b0);
                uint32_t c1 = sb1_scrambler_sc(a1, b1);
                out[0] = c0; out[1] = c1; out += 2;

                uint32_t wl1 = wl + step_l;
                uint32_t wl2 = wl + step_l2;
                M[i]      = m0 + sb1_rot32_c(wl1 ^ c_prev, 13u);
                M[i - 1u] = m1 + sb1_rot32_c(wl2 ^ c0,     13u);
                c_prev = c1;
                wl = wl2;
            }
            uint32_t m0 = M[1];
            uint32_t a0 = m0 ^ s; s = cons + a0;
            uint32_t c0 = sb1_scrambler_sc(a0, s ^ m0);
            *out++ = c0;
            uint32_t l0_term = wl + step_l2;
            M[1] = m0 + sb1_rot32_c((wl + step_l) ^ c_prev, 13u);
            sb1_weyl_step_sc(wc, sc, LIMBS);
            cons ^= (c0 + s + l0_term);
        }
    }

    // --- Final Partial Tail Cycle (1 <= rem <= cyc, no Weyl/M mutation) ---
    {
        uint32_t s = cons << 1;
        uint32_t i = N - 1u;
        if (UNROLL == 4) {
            while (rem >= 4u) {
                uint32_t m0 = M[i], m1 = M[i - 1u], m2 = M[i - 2u], m3 = M[i - 3u];
                uint32_t a0 = m0 ^ s;  uint32_t s1 = cons + a0; uint32_t b0 = s1 ^ m0;
                uint32_t a1 = m1 ^ s1; uint32_t s2 = cons + a1; uint32_t b1 = s2 ^ m1;
                uint32_t a2 = m2 ^ s2; uint32_t s3 = cons + a2; uint32_t b2 = s3 ^ m2;
                uint32_t a3 = m3 ^ s3; s           = cons + a3; uint32_t b3 = s  ^ m3;
                out[0] = sb1_scrambler_sc(a0, b0);
                out[1] = sb1_scrambler_sc(a1, b1);
                out[2] = sb1_scrambler_sc(a2, b2);
                out[3] = sb1_scrambler_sc(a3, b3);
                out += 4; i -= 4u; rem -= 4u;
            }
        }
        while (rem >= 2u) {
            uint32_t m0 = M[i], m1 = M[i - 1u];
            uint32_t a0 = m0 ^ s;  uint32_t s1 = cons + a0; uint32_t b0 = s1 ^ m0;
            uint32_t a1 = m1 ^ s1; s           = cons + a1; uint32_t b1 = s  ^ m1;
            out[0] = sb1_scrambler_sc(a0, b0);
            out[1] = sb1_scrambler_sc(a1, b1);
            out += 2; i -= 2u; rem -= 2u;
        }
        if (rem == 1u) {
            uint32_t m0 = M[i];
            uint32_t a0 = m0 ^ s;
            uint32_t s1 = cons + a0;
            out[0] = sb1_scrambler_sc(a0, s1 ^ m0);
        }
    }
}

static inline __attribute__((always_inline)) void sb1_mc_large_x8_core(
    uint32_t N, uint32_t LOG2_N, int LIMBS, int UNROLL,
    const uint32_t keys[8], const uint32_t addrs[8],
    size_t count, sb1_u32x8 * restrict M, uint32_t * restrict out) {
    sb1_u32x8 vkey, vaddr;
    memcpy(&vkey, keys, 32);
    memcpy(&vaddr, addrs, 32);
    sb1_u32x8 step_m, k_mix;
    sb1_derive_m_x8_A3(vkey, vaddr, &step_m, &k_mix);

    const uint32_t cyc = N - 1u;
    sb1_u32x8 step_l  = sb1_derive_l_x8_A3(vkey, vaddr);
    sb1_u32x8 step_l2 = step_l << 1;
    sb1_u32x8 step_l3 = step_l2 + step_l;
    sb1_u32x8 step_l4 = step_l << 2;
    sb1_u32x8 wc[8], sc[8];
    sb1_weyl_init_x8(wc, sc, step_l, k_mix, LIMBS);

    sb1_u32x8 cons = k_mix;
    size_t n_full = (count - 1u) / cyc;
    size_t rem = count - n_full * cyc;

    // --- Fused Cycle 1 ---
    {
        sb1_u32x8 s = cons << 1;
        sb1_u32x8 wl = sb1_weyl_fold_x8(wc, LIMBS);
        sb1_u32x8 c_prev = cons;
        sb1_u32x8 acc = step_m << LOG2_N;
        sb1_u32x8 step_m2 = step_m << 1;

        if (UNROLL == 4) {
            sb1_u32x8 step_m3 = step_m2 + step_m;
            sb1_u32x8 step_m4 = step_m << 2;
            for (uint32_t i = N - 1u; i >= 7u; i -= 4u) {
                sb1_u32x8 m0 = sb1_rot32_x8(acc,           k_mix ^ sb1_splat_x8(i));
                sb1_u32x8 m1 = sb1_rot32_x8(acc - step_m,  k_mix ^ sb1_splat_x8(i - 1u));
                sb1_u32x8 m2 = sb1_rot32_x8(acc - step_m2, k_mix ^ sb1_splat_x8(i - 2u));
                sb1_u32x8 m3 = sb1_rot32_x8(acc - step_m3, k_mix ^ sb1_splat_x8(i - 3u));
                acc -= step_m4;

                sb1_u32x8 a0 = m0 ^ s;  sb1_u32x8 s1 = cons + a0; sb1_u32x8 b0 = s1 ^ m0;
                sb1_u32x8 a1 = m1 ^ s1; sb1_u32x8 s2 = cons + a1; sb1_u32x8 b1 = s2 ^ m1;
                sb1_u32x8 a2 = m2 ^ s2; sb1_u32x8 s3 = cons + a2; sb1_u32x8 b2 = s3 ^ m2;
                sb1_u32x8 a3 = m3 ^ s3; s            = cons + a3; sb1_u32x8 b3 = s  ^ m3;

                sb1_u32x8 c0 = sb1_scrambler_x8(a0, b0);
                sb1_u32x8 c1 = sb1_scrambler_x8(a1, b1);
                sb1_u32x8 c2 = sb1_scrambler_x8(a2, b2);
                sb1_u32x8 c3 = sb1_scrambler_x8(a3, b3);
                sb1_store_x8(out,      c0);
                sb1_store_x8(out + 8,  c1);
                sb1_store_x8(out + 16, c2);
                sb1_store_x8(out + 24, c3);
                out += 32;

                sb1_u32x8 wl1 = wl + step_l;
                sb1_u32x8 wl2 = wl + step_l2;
                sb1_u32x8 wl3 = wl + step_l3;
                sb1_u32x8 wl4 = wl + step_l4;
                M[i]      = m0 + sb1_rot32_c_x8(wl1 ^ c_prev, 13u);
                M[i - 1u] = m1 + sb1_rot32_c_x8(wl2 ^ c0,     13u);
                M[i - 2u] = m2 + sb1_rot32_c_x8(wl3 ^ c1,     13u);
                M[i - 3u] = m3 + sb1_rot32_c_x8(wl4 ^ c2,     13u);
                c_prev = c3;
                wl = wl4;
            }
            sb1_u32x8 m0 = sb1_rot32_x8(acc,           k_mix ^ sb1_splat_x8(3u));
            sb1_u32x8 m1 = sb1_rot32_x8(acc - step_m,  k_mix ^ sb1_splat_x8(2u));
            sb1_u32x8 m2 = sb1_rot32_x8(acc - step_m2, k_mix ^ sb1_splat_x8(1u));
            sb1_u32x8 a0 = m0 ^ s;  sb1_u32x8 s1 = cons + a0; sb1_u32x8 b0 = s1 ^ m0;
            sb1_u32x8 a1 = m1 ^ s1; sb1_u32x8 s2 = cons + a1; sb1_u32x8 b1 = s2 ^ m1;
            sb1_u32x8 a2 = m2 ^ s2; s            = cons + a2; sb1_u32x8 b2 = s  ^ m2;
            sb1_u32x8 c0 = sb1_scrambler_x8(a0, b0);
            sb1_u32x8 c1 = sb1_scrambler_x8(a1, b1);
            sb1_u32x8 c2 = sb1_scrambler_x8(a2, b2);
            sb1_store_x8(out,      c0);
            sb1_store_x8(out + 8,  c1);
            sb1_store_x8(out + 16, c2);
            out += 24;
            sb1_u32x8 l0_term = wl + step_l4;
            M[3] = m0 + sb1_rot32_c_x8((wl + step_l)  ^ c_prev, 13u);
            M[2] = m1 + sb1_rot32_c_x8((wl + step_l2) ^ c0,     13u);
            M[1] = m2 + sb1_rot32_c_x8((wl + step_l3) ^ c1,     13u);
            sb1_weyl_step_x8(wc, sc, LIMBS);
            cons ^= (c2 + s + l0_term);
        } else {
            for (uint32_t i = N - 1u; i >= 3u; i -= 2u) {
                sb1_u32x8 m0 = sb1_rot32_x8(acc,          k_mix ^ sb1_splat_x8(i));
                sb1_u32x8 m1 = sb1_rot32_x8(acc - step_m, k_mix ^ sb1_splat_x8(i - 1u));
                acc -= step_m2;

                sb1_u32x8 a0 = m0 ^ s;  sb1_u32x8 s1 = cons + a0; sb1_u32x8 b0 = s1 ^ m0;
                sb1_u32x8 a1 = m1 ^ s1; s            = cons + a1; sb1_u32x8 b1 = s  ^ m1;
                sb1_u32x8 c0 = sb1_scrambler_x8(a0, b0);
                sb1_u32x8 c1 = sb1_scrambler_x8(a1, b1);
                sb1_store_x8(out,     c0);
                sb1_store_x8(out + 8, c1);
                out += 16;

                sb1_u32x8 wl1 = wl + step_l;
                sb1_u32x8 wl2 = wl + step_l2;
                M[i]      = m0 + sb1_rot32_c_x8(wl1 ^ c_prev, 13u);
                M[i - 1u] = m1 + sb1_rot32_c_x8(wl2 ^ c0,     13u);
                c_prev = c1;
                wl = wl2;
            }
            sb1_u32x8 m0 = sb1_rot32_x8(acc, k_mix ^ sb1_splat_x8(1u));
            sb1_u32x8 a0 = m0 ^ s; s = cons + a0;
            sb1_u32x8 c0 = sb1_scrambler_x8(a0, s ^ m0);
            sb1_store_x8(out, c0); out += 8;
            sb1_u32x8 l0_term = wl + step_l2;
            M[1] = m0 + sb1_rot32_c_x8((wl + step_l) ^ c_prev, 13u);
            sb1_weyl_step_x8(wc, sc, LIMBS);
            cons ^= (c0 + s + l0_term);
        }
    }

    // --- Steady-State Full Cycles ---
    for (size_t cy = 1u; cy < n_full; ++cy) {
        sb1_u32x8 s = cons << 1;
        sb1_u32x8 wl = sb1_weyl_fold_x8(wc, LIMBS);
        sb1_u32x8 c_prev = cons;

        if (UNROLL == 4) {
            for (uint32_t i = N - 1u; i >= 7u; i -= 4u) {
                sb1_u32x8 m0 = M[i];
                sb1_u32x8 m1 = M[i - 1u];
                sb1_u32x8 m2 = M[i - 2u];
                sb1_u32x8 m3 = M[i - 3u];

                sb1_u32x8 a0 = m0 ^ s;  sb1_u32x8 s1 = cons + a0; sb1_u32x8 b0 = s1 ^ m0;
                sb1_u32x8 a1 = m1 ^ s1; sb1_u32x8 s2 = cons + a1; sb1_u32x8 b1 = s2 ^ m1;
                sb1_u32x8 a2 = m2 ^ s2; sb1_u32x8 s3 = cons + a2; sb1_u32x8 b2 = s3 ^ m2;
                sb1_u32x8 a3 = m3 ^ s3; s            = cons + a3; sb1_u32x8 b3 = s  ^ m3;

                sb1_u32x8 c0 = sb1_scrambler_x8(a0, b0);
                sb1_u32x8 c1 = sb1_scrambler_x8(a1, b1);
                sb1_u32x8 c2 = sb1_scrambler_x8(a2, b2);
                sb1_u32x8 c3 = sb1_scrambler_x8(a3, b3);
                sb1_store_x8(out,      c0);
                sb1_store_x8(out + 8,  c1);
                sb1_store_x8(out + 16, c2);
                sb1_store_x8(out + 24, c3);
                out += 32;

                sb1_u32x8 wl1 = wl + step_l;
                sb1_u32x8 wl2 = wl + step_l2;
                sb1_u32x8 wl3 = wl + step_l3;
                sb1_u32x8 wl4 = wl + step_l4;
                M[i]      = m0 + sb1_rot32_c_x8(wl1 ^ c_prev, 13u);
                M[i - 1u] = m1 + sb1_rot32_c_x8(wl2 ^ c0,     13u);
                M[i - 2u] = m2 + sb1_rot32_c_x8(wl3 ^ c1,     13u);
                M[i - 3u] = m3 + sb1_rot32_c_x8(wl4 ^ c2,     13u);
                c_prev = c3;
                wl = wl4;
            }
            sb1_u32x8 m0 = M[3], m1 = M[2], m2 = M[1];
            sb1_u32x8 a0 = m0 ^ s;  sb1_u32x8 s1 = cons + a0; sb1_u32x8 b0 = s1 ^ m0;
            sb1_u32x8 a1 = m1 ^ s1; sb1_u32x8 s2 = cons + a1; sb1_u32x8 b1 = s2 ^ m1;
            sb1_u32x8 a2 = m2 ^ s2; s            = cons + a2; sb1_u32x8 b2 = s  ^ m2;
            sb1_u32x8 c0 = sb1_scrambler_x8(a0, b0);
            sb1_u32x8 c1 = sb1_scrambler_x8(a1, b1);
            sb1_u32x8 c2 = sb1_scrambler_x8(a2, b2);
            sb1_store_x8(out,      c0);
            sb1_store_x8(out + 8,  c1);
            sb1_store_x8(out + 16, c2);
            out += 24;
            sb1_u32x8 l0_term = wl + step_l4;
            M[3] = m0 + sb1_rot32_c_x8((wl + step_l)  ^ c_prev, 13u);
            M[2] = m1 + sb1_rot32_c_x8((wl + step_l2) ^ c0,     13u);
            M[1] = m2 + sb1_rot32_c_x8((wl + step_l3) ^ c1,     13u);
            sb1_weyl_step_x8(wc, sc, LIMBS);
            cons ^= (c2 + s + l0_term);
        } else {
            for (uint32_t i = N - 1u; i >= 3u; i -= 2u) {
                sb1_u32x8 m0 = M[i];
                sb1_u32x8 m1 = M[i - 1u];
                sb1_u32x8 a0 = m0 ^ s;  sb1_u32x8 s1 = cons + a0; sb1_u32x8 b0 = s1 ^ m0;
                sb1_u32x8 a1 = m1 ^ s1; s            = cons + a1; sb1_u32x8 b1 = s  ^ m1;
                sb1_u32x8 c0 = sb1_scrambler_x8(a0, b0);
                sb1_u32x8 c1 = sb1_scrambler_x8(a1, b1);
                sb1_store_x8(out,     c0);
                sb1_store_x8(out + 8, c1);
                out += 16;

                sb1_u32x8 wl1 = wl + step_l;
                sb1_u32x8 wl2 = wl + step_l2;
                M[i]      = m0 + sb1_rot32_c_x8(wl1 ^ c_prev, 13u);
                M[i - 1u] = m1 + sb1_rot32_c_x8(wl2 ^ c0,     13u);
                c_prev = c1;
                wl = wl2;
            }
            sb1_u32x8 m0 = M[1];
            sb1_u32x8 a0 = m0 ^ s; s = cons + a0;
            sb1_u32x8 c0 = sb1_scrambler_x8(a0, s ^ m0);
            sb1_store_x8(out, c0); out += 8;
            sb1_u32x8 l0_term = wl + step_l2;
            M[1] = m0 + sb1_rot32_c_x8((wl + step_l) ^ c_prev, 13u);
            sb1_weyl_step_x8(wc, sc, LIMBS);
            cons ^= (c0 + s + l0_term);
        }
    }

    // --- Final Partial Tail Cycle ---
    {
        sb1_u32x8 s = cons << 1;
        uint32_t i = N - 1u;
        if (UNROLL == 4) {
            while (rem >= 4u) {
                sb1_u32x8 m0 = M[i], m1 = M[i - 1u], m2 = M[i - 2u], m3 = M[i - 3u];
                sb1_u32x8 a0 = m0 ^ s;  sb1_u32x8 s1 = cons + a0; sb1_u32x8 b0 = s1 ^ m0;
                sb1_u32x8 a1 = m1 ^ s1; sb1_u32x8 s2 = cons + a1; sb1_u32x8 b1 = s2 ^ m1;
                sb1_u32x8 a2 = m2 ^ s2; sb1_u32x8 s3 = cons + a2; sb1_u32x8 b2 = s3 ^ m2;
                sb1_u32x8 a3 = m3 ^ s3; s            = cons + a3; sb1_u32x8 b3 = s  ^ m3;
                sb1_store_x8(out,      sb1_scrambler_x8(a0, b0));
                sb1_store_x8(out + 8,  sb1_scrambler_x8(a1, b1));
                sb1_store_x8(out + 16, sb1_scrambler_x8(a2, b2));
                sb1_store_x8(out + 24, sb1_scrambler_x8(a3, b3));
                out += 32; i -= 4u; rem -= 4u;
            }
        }
        while (rem >= 2u) {
            sb1_u32x8 m0 = M[i], m1 = M[i - 1u];
            sb1_u32x8 a0 = m0 ^ s;  sb1_u32x8 s1 = cons + a0; sb1_u32x8 b0 = s1 ^ m0;
            sb1_u32x8 a1 = m1 ^ s1; s            = cons + a1; sb1_u32x8 b1 = s  ^ m1;
            sb1_store_x8(out,     sb1_scrambler_x8(a0, b0));
            sb1_store_x8(out + 8, sb1_scrambler_x8(a1, b1));
            out += 16; i -= 2u; rem -= 2u;
        }
        if (rem == 1u) {
            sb1_u32x8 m0 = M[i];
            sb1_u32x8 a0 = m0 ^ s;
            sb1_u32x8 s1 = cons + a0;
            sb1_store_x8(out, sb1_scrambler_x8(a0, s1 ^ m0));
        }
    }
}

// ----------------------------------------------------------------------
// Concrete noinline Specialized Kernels (Zero-Stack Single-Cycle Fast-Path
// decoupled from Multi-Cycle Stack Frame, exact M[NVAL] sizing)
// ----------------------------------------------------------------------

#define SB1_DEF_LARGE_PAIR(BNAME, LIMBS, NVAL, L2N, UNROLL)                                       \
static __attribute__((noinline)) void sb1_mc_sc_##BNAME##_n##NVAL##_u##UNROLL(                    \
    uint32_t key, uint32_t addr_hi, size_t count, uint32_t * restrict out) {                      \
    alignas(64) uint32_t M[NVAL];                                                                 \
    sb1_mc_large_sc_core(NVAL##u, L2N##u, LIMBS, UNROLL, key, addr_hi, count, M, out);            \
}                                                                                                 \
static __attribute__((noinline)) void sb1_sc_##BNAME##_n##NVAL##_u##UNROLL(                       \
    uint32_t key, uint32_t addr_hi, size_t count, uint32_t * restrict out) {                      \
    if (count == 0u) return;                                                                      \
    if (count <= (NVAL##u - 1u)) {                                                                \
        uint32_t step_m, k_mix;                                                                   \
        sb1_derive_m_A3(key, addr_hi, &step_m, &k_mix);                                           \
        sb1_single_sc_core(NVAL##u, L2N##u, UNROLL, step_m, k_mix, count, out);                   \
        return;                                                                                   \
    }                                                                                             \
    sb1_mc_sc_##BNAME##_n##NVAL##_u##UNROLL(key, addr_hi, count, out);                            \
}                                                                                                 \
static __attribute__((noinline)) void sb1_mc_x8_##BNAME##_n##NVAL##_u##UNROLL(                    \
    const uint32_t keys[8], const uint32_t addrs[8], size_t count, uint32_t * restrict out) {     \
    alignas(32) sb1_u32x8 M[NVAL];                                                                \
    sb1_mc_large_x8_core(NVAL##u, L2N##u, LIMBS, UNROLL, keys, addrs, count, M, out);             \
}                                                                                                 \
static __attribute__((noinline)) void sb1_x8_##BNAME##_n##NVAL##_u##UNROLL(                       \
    const uint32_t keys[8], const uint32_t addrs[8], size_t count, uint32_t * restrict out) {     \
    if (count == 0u) return;                                                                      \
    if (count <= (NVAL##u - 1u)) {                                                                \
        sb1_u32x8 vkey, vaddr, step_m, k_mix;                                                     \
        memcpy(&vkey, keys, 32);                                                                  \
        memcpy(&vaddr, addrs, 32);                                                                \
        sb1_derive_m_x8_A3(vkey, vaddr, &step_m, &k_mix);                                         \
        sb1_single_x8_core(NVAL##u, L2N##u, UNROLL, step_m, k_mix, count, out);                   \
        return;                                                                                   \
    }                                                                                             \
    sb1_mc_x8_##BNAME##_n##NVAL##_u##UNROLL(keys, addrs, count, out);                             \
}

#define SB1_DEF_SMALL_PAIR(BNAME, LIMBS, UNROLL)                                                  \
static __attribute__((noinline)) void sb1_mc_sc_##BNAME##_n4_u##UNROLL(                           \
    uint32_t key, uint32_t addr_hi, size_t count, uint32_t * restrict out) {                      \
    sb1_mc_n4_sc_core(LIMBS, UNROLL, key, addr_hi, count, out);                                   \
}                                                                                                 \
static __attribute__((noinline)) void sb1_sc_##BNAME##_n4_u##UNROLL(                              \
    uint32_t key, uint32_t addr_hi, size_t count, uint32_t * restrict out) {                      \
    if (count == 0u) return;                                                                      \
    if (count <= 3u) {                                                                            \
        uint32_t step_m, k_mix;                                                                   \
        sb1_derive_m_A3(key, addr_hi, &step_m, &k_mix);                                           \
        sb1_single_sc_core(4u, 2u, UNROLL, step_m, k_mix, count, out);                            \
        return;                                                                                   \
    }                                                                                             \
    sb1_mc_sc_##BNAME##_n4_u##UNROLL(key, addr_hi, count, out);                                   \
}                                                                                                 \
static __attribute__((noinline)) void sb1_mc_x8_##BNAME##_n4_u##UNROLL(                           \
    const uint32_t keys[8], const uint32_t addrs[8], size_t count, uint32_t * restrict out) {     \
    sb1_mc_n4_x8_core(LIMBS, UNROLL, keys, addrs, count, out);                                    \
}                                                                                                 \
static __attribute__((noinline)) void sb1_x8_##BNAME##_n4_u##UNROLL(                              \
    const uint32_t keys[8], const uint32_t addrs[8], size_t count, uint32_t * restrict out) {     \
    if (count == 0u) return;                                                                      \
    if (count <= 3u) {                                                                            \
        sb1_u32x8 vkey, vaddr, step_m, k_mix;                                                     \
        memcpy(&vkey, keys, 32);                                                                  \
        memcpy(&vaddr, addrs, 32);                                                                \
        sb1_derive_m_x8_A3(vkey, vaddr, &step_m, &k_mix);                                         \
        sb1_single_x8_core(4u, 2u, UNROLL, step_m, k_mix, count, out);                            \
        return;                                                                                   \
    }                                                                                             \
    sb1_mc_x8_##BNAME##_n4_u##UNROLL(keys, addrs, count, out);                                    \
}                                                                                                 \
static __attribute__((noinline)) void sb1_mc_sc_##BNAME##_n1_u##UNROLL(                           \
    uint32_t key, uint32_t addr_hi, size_t count, uint32_t * restrict out) {                      \
    sb1_mc_n1_sc_core(LIMBS, UNROLL, key, addr_hi, count, out);                                   \
}                                                                                                 \
static __attribute__((noinline)) void sb1_sc_##BNAME##_n1_u##UNROLL(                              \
    uint32_t key, uint32_t addr_hi, size_t count, uint32_t * restrict out) {                      \
    if (count == 0u) return;                                                                      \
    if (count == 1u) {                                                                            \
        uint32_t step_m, k_mix;                                                                   \
        sb1_derive_m_A3(key, addr_hi, &step_m, &k_mix);                                           \
        uint32_t m0 = sb1_rot32(step_m, k_mix);                                                   \
        uint32_t s = k_mix << 1;                                                                  \
        uint32_t a = m0 ^ s;                                                                      \
        uint32_t s1 = k_mix + a;                                                                  \
        out[0] = sb1_scrambler_sc(a, s1 ^ m0);                                                    \
        return;                                                                                   \
    }                                                                                             \
    sb1_mc_sc_##BNAME##_n1_u##UNROLL(key, addr_hi, count, out);                                   \
}                                                                                                 \
static __attribute__((noinline)) void sb1_mc_x8_##BNAME##_n1_u##UNROLL(                           \
    const uint32_t keys[8], const uint32_t addrs[8], size_t count, uint32_t * restrict out) {     \
    sb1_mc_n1_x8_core(LIMBS, UNROLL, keys, addrs, count, out);                                    \
}                                                                                                 \
static __attribute__((noinline)) void sb1_x8_##BNAME##_n1_u##UNROLL(                              \
    const uint32_t keys[8], const uint32_t addrs[8], size_t count, uint32_t * restrict out) {     \
    if (count == 0u) return;                                                                      \
    if (count == 1u) {                                                                            \
        sb1_u32x8 vkey, vaddr, step_m, k_mix;                                                     \
        memcpy(&vkey, keys, 32);                                                                  \
        memcpy(&vaddr, addrs, 32);                                                                \
        sb1_derive_m_x8_A3(vkey, vaddr, &step_m, &k_mix);                                         \
        sb1_u32x8 m0 = sb1_rot32_x8(step_m, k_mix);                                               \
        sb1_u32x8 s = k_mix << 1;                                                                 \
        sb1_u32x8 a = m0 ^ s;                                                                     \
        sb1_u32x8 s1 = k_mix + a;                                                                 \
        sb1_store_x8(out, sb1_scrambler_x8(a, s1 ^ m0));                                          \
        return;                                                                                   \
    }                                                                                             \
    sb1_mc_x8_##BNAME##_n1_u##UNROLL(keys, addrs, count, out);                                    \
}

SB1_DEF_LARGE_PAIR(c5, 4, 256, 8, 2)
SB1_DEF_LARGE_PAIR(c5, 4, 256, 8, 4)
SB1_DEF_LARGE_PAIR(c5, 4,  32, 5, 2)
SB1_DEF_LARGE_PAIR(c5, 4,  32, 5, 4)
SB1_DEF_SMALL_PAIR(c5, 4, 2)
SB1_DEF_SMALL_PAIR(c5, 4, 4)

SB1_DEF_LARGE_PAIR(c6, 8, 256, 8, 2)
SB1_DEF_LARGE_PAIR(c6, 8, 256, 8, 4)
SB1_DEF_LARGE_PAIR(c6, 8,  32, 5, 2)
SB1_DEF_LARGE_PAIR(c6, 8,  32, 5, 4)
SB1_DEF_SMALL_PAIR(c6, 8, 2)
SB1_DEF_SMALL_PAIR(c6, 8, 4)

typedef void (*sb1_orbit_sc_fn_t)(uint32_t, uint32_t, size_t, uint32_t * restrict);
typedef void (*sb1_orbit_x8_fn_t)(const uint32_t[8], const uint32_t[8], size_t, uint32_t * restrict);

static const sb1_orbit_sc_fn_t SB1_ORBIT_SC_U2[SB1_NUM_BASES][SB1_NUM_NIDS] = {
    { sb1_sc_c5_n256_u2, sb1_sc_c5_n32_u2, sb1_sc_c5_n4_u2, sb1_sc_c5_n1_u2 },
    { sb1_sc_c6_n256_u2, sb1_sc_c6_n32_u2, sb1_sc_c6_n4_u2, sb1_sc_c6_n1_u2 }
};
static const sb1_orbit_sc_fn_t SB1_ORBIT_SC_U4[SB1_NUM_BASES][SB1_NUM_NIDS] = {
    { sb1_sc_c5_n256_u4, sb1_sc_c5_n32_u4, sb1_sc_c5_n4_u4, sb1_sc_c5_n1_u4 },
    { sb1_sc_c6_n256_u4, sb1_sc_c6_n32_u4, sb1_sc_c6_n4_u4, sb1_sc_c6_n1_u4 }
};
static const sb1_orbit_x8_fn_t SB1_ORBIT_X8_U2[SB1_NUM_BASES][SB1_NUM_NIDS] = {
    { sb1_x8_c5_n256_u2, sb1_x8_c5_n32_u2, sb1_x8_c5_n4_u2, sb1_x8_c5_n1_u2 },
    { sb1_x8_c6_n256_u2, sb1_x8_c6_n32_u2, sb1_x8_c6_n4_u2, sb1_x8_c6_n1_u2 }
};
static const sb1_orbit_x8_fn_t SB1_ORBIT_X8_U4[SB1_NUM_BASES][SB1_NUM_NIDS] = {
    { sb1_x8_c5_n256_u4, sb1_x8_c5_n32_u4, sb1_x8_c5_n4_u4, sb1_x8_c5_n1_u4 },
    { sb1_x8_c6_n256_u4, sb1_x8_c6_n32_u4, sb1_x8_c6_n4_u4, sb1_x8_c6_n1_u4 }
};

#define SB1_CAT2(a, b) a##b
#define SB1_PICK(prefix, bname, nval, unroll) SB1_CAT2(prefix##_##bname##_n##nval##_u, unroll)

static const sb1_orbit_sc_fn_t SB1_ORBIT_SC_DEFAULT[SB1_NUM_BASES][SB1_NUM_NIDS] = {
    {
        SB1_PICK(sb1_sc, c5, 256, SB1_DEFAULT_SC_UNROLL_256),
        SB1_PICK(sb1_sc, c5,  32, SB1_DEFAULT_SC_UNROLL_32),
        SB1_PICK(sb1_sc, c5,   4, SB1_DEFAULT_SC_UNROLL_4),
        SB1_PICK(sb1_sc, c5,   1, SB1_DEFAULT_SC_UNROLL_1)
    },
    {
        SB1_PICK(sb1_sc, c6, 256, SB1_DEFAULT_SC_UNROLL_256),
        SB1_PICK(sb1_sc, c6,  32, SB1_DEFAULT_SC_UNROLL_32),
        SB1_PICK(sb1_sc, c6,   4, SB1_DEFAULT_SC_UNROLL_4),
        SB1_PICK(sb1_sc, c6,   1, SB1_DEFAULT_SC_UNROLL_1)
    }
};

static const sb1_orbit_x8_fn_t SB1_ORBIT_X8_DEFAULT[SB1_NUM_BASES][SB1_NUM_NIDS] = {
    {
        SB1_PICK(sb1_x8, c5, 256, SB1_DEFAULT_X8_UNROLL_256),
        SB1_PICK(sb1_x8, c5,  32, SB1_DEFAULT_X8_UNROLL_32),
        SB1_PICK(sb1_x8, c5,   4, SB1_DEFAULT_X8_UNROLL_4),
        SB1_PICK(sb1_x8, c5,   1, SB1_DEFAULT_X8_UNROLL_1)
    },
    {
        SB1_PICK(sb1_x8, c6, 256, SB1_DEFAULT_X8_UNROLL_256),
        SB1_PICK(sb1_x8, c6,  32, SB1_DEFAULT_X8_UNROLL_32),
        SB1_PICK(sb1_x8, c6,   4, SB1_DEFAULT_X8_UNROLL_4),
        SB1_PICK(sb1_x8, c6,   1, SB1_DEFAULT_X8_UNROLL_1)
    }
};

static inline void sb1_orbit_u2_buf(
    sb1_base_t base, sb1_nid_t nid, uint32_t key, uint32_t addr_hi, size_t count, uint32_t *out) {
    SB1_ORBIT_SC_U2[base][nid](key, addr_hi, count, out);
}
static inline void sb1_orbit_u4_buf(
    sb1_base_t base, sb1_nid_t nid, uint32_t key, uint32_t addr_hi, size_t count, uint32_t *out) {
    SB1_ORBIT_SC_U4[base][nid](key, addr_hi, count, out);
}
static inline void sb1_orbit_u2_x8_buf(
    sb1_base_t base, sb1_nid_t nid, const uint32_t keys[8], const uint32_t addrs[8],
    size_t count, uint32_t *out) {
    SB1_ORBIT_X8_U2[base][nid](keys, addrs, count, out);
}
static inline void sb1_orbit_u4_x8_buf(
    sb1_base_t base, sb1_nid_t nid, const uint32_t keys[8], const uint32_t addrs[8],
    size_t count, uint32_t *out) {
    SB1_ORBIT_X8_U4[base][nid](keys, addrs, count, out);
}

static inline void sb1_orbit_buf(
    sb1_base_t base, sb1_nid_t nid, uint32_t key, uint32_t addr_hi, size_t count, uint32_t *out) {
    SB1_ORBIT_SC_DEFAULT[base][nid](key, addr_hi, count, out);
}
static inline void sb1_orbit_x8_buf(
    sb1_base_t base, sb1_nid_t nid, const uint32_t keys[8], const uint32_t addrs[8],
    size_t count, uint32_t *out) {
    SB1_ORBIT_X8_DEFAULT[base][nid](keys, addrs, count, out);
}

// Singleblock API (explicitly bounded to 1 <= count <= cyc, 100% zero-stack)
static inline void sb1_singleblock_buf(
    sb1_nid_t nid, uint32_t key, uint32_t addr_hi, size_t count, uint32_t *out) {
    if (count == 0u) return;
    size_t cyc = (size_t)SB1_NID_CYC[nid];
    if (count > cyc) count = cyc;
    SB1_ORBIT_SC_DEFAULT[SB1_C5][nid](key, addr_hi, count, out);
}
static inline void sb1_singleblock_x8_buf(
    sb1_nid_t nid, const uint32_t keys[8], const uint32_t addrs[8], size_t count, uint32_t *out) {
    if (count == 0u) return;
    size_t cyc = (size_t)SB1_NID_CYC[nid];
    if (count > cyc) count = cyc;
    SB1_ORBIT_X8_DEFAULT[SB1_C5][nid](keys, addrs, count, out);
}

#endif // STAGE_B1_XAG_KERNELS_H
