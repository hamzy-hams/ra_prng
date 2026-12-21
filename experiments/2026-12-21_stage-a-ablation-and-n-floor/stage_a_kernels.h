// stage_a_kernels.h
// Parametric Stage A kernels for fundamental ra_prng research (Task #153):
//   - Sub-experiment A1: scalar li mixer simplification (L0..L3) over C5/C6
//   - Sub-experiment A2: state-floor phase transition N in {256,64,32,16,8,4,3,3m,2,1}
//   - Sub-experiment A3: subtractive & cumulative ablation of W2_D2_xag_opt (R0..R11)
//
// Isolated experimental header — does NOT touch src/ra_core/c/ra_core.h.

#ifndef STAGE_A_KERNELS_H
#define STAGE_A_KERNELS_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdalign.h>

#if defined(__AVX2__)
#include <immintrin.h>
#endif

// ----------------------------------------------------------------------
// Enums & Bitmask Flags
// ----------------------------------------------------------------------

typedef enum {
    SA_BASE_C5   = 0, // 128-bit Split-Carry Cycle-Weyl (4 limbs, P_min >= 2^128 cycles)
    SA_BASE_C6   = 1, // 256-bit Split-Carry Cycle-Weyl (8 limbs, P_min >= 2^256 cycles)
    SA_BASE_DEAD = 2  // Dead-L / static M negative control (step_l=0, li=0, l0_term=0)
} sa_base_t;

#define SA_NUM_BASES 3
static const char *const SA_BASE_NAMES[SA_NUM_BASES] = { "C5", "C6", "DEAD" };

typedef enum {
    SA_LI_L0 = 0, // rot32(wl ^ c_prev, cons ^ i)           [Stage C baseline: 2 dyn rots/word]
    SA_LI_L1 = 1, // rot32(wl ^ c_prev, 13u) + (cons ^ i)   [1 dyn rot/word + const rot + phase]
    SA_LI_L2 = 2, // rot32(wl ^ c_prev, 13u)                [1 dyn rot/word + const rot]
    SA_LI_L3 = 3  // wl ^ c_prev                            [1 dyn rot/word, 0 rot in li]
} sa_li_t;

#define SA_NUM_LIS 4
static const char *const SA_LI_NAMES[SA_NUM_LIS] = { "L0", "L1", "L2", "L3" };

// Round ablation bitmask flags (composable for Wave A3b R9..R11)
#define SA_RF_NONE         0u
#define SA_RF_NO_ROT_DYN   (1u << 0) // R1: rot32(u, b) -> rot32(u, 11u) ^ b
#define SA_RF_NO_ROT_ALL   (1u << 1) // R2: rot32(u, b) -> u + b
#define SA_RF_XOR_OD_IN_B  (1u << 2) // R3: b = s ^ (o + d) -> s ^ o ^ d
#define SA_RF_NO_XS_IN     (1u << 3) // R4: u = a (drop (a >> 13) ^ a)
#define SA_RF_NO_XS_OUT    (1u << 4) // R5: drop c ^= c >> 17u
#define SA_RF_NO_ACCUM_S   (1u << 5) // R6: drop running accumulator s (s=0, b uses cons)
#define SA_RF_NO_D_FB      (1u << 6) // R7: force d_cur=0, d_next=0
#define SA_RF_WIN_W1       (1u << 7) // R8a: shrink window to W_eff = min(1, default_W)
#define SA_RF_WIN_W0       (1u << 8) // R8b: remove sliding window (W_eff = 0, direct M[i])

// Cumulative slots R9..R11 — calibrated from Wave A3a empirical survivors.
//   R9:  R1+R3+R7+R8b (zero dynamic rot anywhere, d=0, W=0; keeps s, xs_in, rot11, xs_out)
//   R10: R2+R3+R7+R8b (rotation-free pure Add-Xor-Shift round, d=0, W=0; keeps s, xs_in, xs_out)
//   R11: R2+R3+R5+R7+R8b (all 7 A3a survivors combined; tests epistatic rot32+xs_out collapse)
#ifndef SA_R9_FLAGS
#define SA_R9_FLAGS  (SA_RF_NO_ROT_DYN | SA_RF_XOR_OD_IN_B | SA_RF_NO_D_FB | SA_RF_WIN_W0)
#endif
#ifndef SA_R10_FLAGS
#define SA_R10_FLAGS (SA_RF_NO_ROT_ALL | SA_RF_XOR_OD_IN_B | SA_RF_NO_D_FB | SA_RF_WIN_W0)
#endif
#ifndef SA_R11_FLAGS
#define SA_R11_FLAGS (SA_RF_NO_ROT_ALL | SA_RF_XOR_OD_IN_B | SA_RF_NO_XS_OUT | SA_RF_NO_D_FB | SA_RF_WIN_W0)
#endif

typedef enum {
    SA_R0  = 0,  // full W2_D2_xag_opt
    SA_R1  = 1,  // no_rot_dyn
    SA_R2  = 2,  // no_rot_at_all
    SA_R3  = 3,  // xor_od_in_b
    SA_R4  = 4,  // no_xs_in
    SA_R5  = 5,  // no_xs_out
    SA_R6  = 6,  // no_accum_s
    SA_R7  = 7,  // no_d_feedback
    SA_R8A = 8,  // win_W1
    SA_R8B = 9,  // win_W0
    SA_R9  = 10, // cumulative 1
    SA_R10 = 11, // cumulative 2 (minimal-viable candidate)
    SA_R11 = 12  // cumulative 3 (over-pruned cliff check)
} sa_round_t;

#define SA_NUM_ROUNDS 13

static const char *const SA_ROUND_NAMES[SA_NUM_ROUNDS] = {
    "R0", "R1", "R2", "R3", "R4", "R5", "R6", "R7", "R8a", "R8b", "R9", "R10", "R11"
};

static inline uint32_t sa_round_flags(sa_round_t r) {
    switch (r) {
        case SA_R0:  return SA_RF_NONE;
        case SA_R1:  return SA_RF_NO_ROT_DYN;
        case SA_R2:  return SA_RF_NO_ROT_ALL;
        case SA_R3:  return SA_RF_XOR_OD_IN_B;
        case SA_R4:  return SA_RF_NO_XS_IN;
        case SA_R5:  return SA_RF_NO_XS_OUT;
        case SA_R6:  return SA_RF_NO_ACCUM_S;
        case SA_R7:  return SA_RF_NO_D_FB;
        case SA_R8A: return SA_RF_WIN_W1;
        case SA_R8B: return SA_RF_WIN_W0;
        case SA_R9:  return SA_R9_FLAGS;
        case SA_R10: return SA_R10_FLAGS;
        case SA_R11: return SA_R11_FLAGS;
    }
    return SA_RF_NONE;
}

typedef enum {
    SA_N_256 = 0,
    SA_N_64  = 1,
    SA_N_32  = 2,
    SA_N_16  = 3,
    SA_N_8   = 4,
    SA_N_4   = 5,
    SA_N_3   = 6, // N=3, d_next = c % 3u
    SA_N_3M  = 7, // N=3 control, d_next = c & 1u
    SA_N_2   = 8, // N=2, cyc=1, W=1 (d_cur=0 topologically)
    SA_N_1   = 9  // N=1 degenerate 1-word floor, cyc=1, W=0, M[0] only
} sa_nid_t;

#define SA_NUM_NIDS 10

static const char *const SA_NID_NAMES[SA_NUM_NIDS] = {
    "256", "64", "32", "16", "8", "4", "3", "3m", "2", "1"
};

static const uint32_t SA_NID_N[SA_NUM_NIDS] = {
    256u, 64u, 32u, 16u, 8u, 4u, 3u, 3u, 2u, 1u
};

static const uint32_t SA_NID_CYC[SA_NUM_NIDS] = {
    255u, 63u, 31u, 15u, 7u, 3u, 2u, 2u, 1u, 1u
};

static const uint32_t SA_NID_DEFAULT_W[SA_NUM_NIDS] = {
    7u, 7u, 7u, 7u, 7u, 3u, 2u, 2u, 1u, 0u
};

typedef enum {
    SA_DMODE_MASK  = 0, // c & (N - 1) for power-of-two N >= 4
    SA_DMODE_MOD3  = 1, // c % 3u for N = 3
    SA_DMODE_MASK1 = 2, // c & 1u for N = 3m control
    SA_DMODE_ZERO  = 3  // 0u for N <= 2 or SA_RF_NO_D_FB
} sa_dmode_t;

static inline uint32_t sa_effective_w(sa_nid_t nid, uint32_t rflags) {
    uint32_t def_w = SA_NID_DEFAULT_W[nid];
    if (def_w == 0u || (rflags & SA_RF_WIN_W0)) return 0u;
    if (rflags & SA_RF_WIN_W1) return 1u;
    return def_w;
}

static inline uint32_t sa_m_footprint(sa_nid_t nid, uint32_t rflags) {
    uint32_t N = SA_NID_N[nid];
    uint32_t W = sa_effective_w(nid, rflags);
    return (W == 0u) ? N : (N + W);
}

// ----------------------------------------------------------------------
// Bit-Exact Scalar & AVX2 Primitives (Matching Stage C / Opsi_A3)
// ----------------------------------------------------------------------

#define SA_IDX_OFF  1u
#define SA_GUARD_L  0x38916df4u
#define SA_GUARD_M  0x6c26fc92u
#define SA_GUARD_L2 0x3eb13b90u
#define SA_GUARD_M2 0x392456deu
#define SA_CANARY   0xdeadc0deu
#define SA_M_PRE    8u
#define SA_M_CAP    (256u + 16u)

static inline __attribute__((always_inline)) uint32_t sa_rot32(uint32_t n, uint32_t r) {
    uint32_t s = r & 31u;
    return (n << s) | (n >> ((-s) & 31u));
}

static inline __attribute__((always_inline)) uint32_t sa_fmix32(uint32_t h) {
    h ^= h >> 16;
    h *= 0x85ebca6bu;
    h ^= h >> 13;
    h *= 0xc2b2ae35u;
    h ^= h >> 16;
    return h;
}

static inline __attribute__((always_inline)) void sa_derive_m_A3(
    uint32_t key, uint32_t addr_hi, uint32_t *step_m_out, uint32_t *k_mix_out) {
    uint32_t p_addr = 0x9e3779b1u * addr_hi;
    uint32_t u_m = (0x06a0dd9bu * key) + p_addr;
    uint32_t v_m = p_addr ^ sa_rot32(key, 17u);
    uint32_t km_k = sa_fmix32(SA_GUARD_M  ^ u_m);
    uint32_t km_p = sa_fmix32(SA_GUARD_M2 ^ v_m);
    *k_mix_out  = km_k ^ sa_rot32(km_p, 13u);
    *step_m_out = (0x06a0dd9bu * (km_k + km_p)) | 1u;
}

static inline __attribute__((always_inline)) uint32_t sa_derive_l_A3(
    uint32_t key, uint32_t addr_hi) {
    uint32_t p_addr = 0x85ebca77u * addr_hi;
    uint32_t u_l = (0x9e3779b7u * key) + p_addr;
    uint32_t v_l = p_addr ^ sa_rot32(key, 15u);
    uint32_t kl_k = sa_fmix32(SA_GUARD_L  ^ u_l);
    uint32_t kl_p = sa_fmix32(SA_GUARD_L2 ^ v_l);
    return (0x9e3779b7u * (kl_k + kl_p)) | 1u;
}

static inline __attribute__((always_inline)) uint32_t sa_adc32(
    uint32_t a, uint32_t b, uint32_t cin, uint32_t *cout) {
    uint32_t sum = a + b + cin;
    *cout = ((a & b) | ((a | b) & ~sum)) >> 31u;
    return sum;
}

static inline __attribute__((always_inline)) uint32_t sa_weyl128_fold(const uint32_t wc[4]) {
    return wc[0]
         ^ sa_rot32(wc[1], 7u)
         ^ sa_rot32(wc[2], 13u)
         ^ sa_rot32(wc[3], 23u);
}

static inline __attribute__((always_inline)) uint32_t sa_weyl256_fold(const uint32_t wc[8]) {
    return wc[0]
         ^ sa_rot32(wc[1], 5u)
         ^ sa_rot32(wc[2], 11u)
         ^ sa_rot32(wc[3], 17u)
         ^ sa_rot32(wc[4], 23u)
         ^ sa_rot32(wc[5], 3u)
         ^ sa_rot32(wc[6], 15u)
         ^ sa_rot32(wc[7], 29u);
}

static inline __attribute__((always_inline)) void sa_weyl_step(
    uint32_t *wc, const uint32_t *sc, int limbs) {
    uint32_t carry = 0u;
    for (int j = 0; j < limbs; ++j) {
        wc[j] = sa_adc32(wc[j], sc[j], carry, &carry);
    }
}

typedef uint32_t sa_u32x8 __attribute__((vector_size(32)));

static inline __attribute__((always_inline)) sa_u32x8 sa_splat_x8(uint32_t x) {
    return (sa_u32x8){x, x, x, x, x, x, x, x};
}

static inline __attribute__((always_inline)) sa_u32x8 sa_rot32_x8(sa_u32x8 n, sa_u32x8 r) {
    sa_u32x8 s = r & 31u;
    sa_u32x8 ns = (0u - s) & 31u;
    return (n << s) | (n >> ns);
}

static inline __attribute__((always_inline)) sa_u32x8 sa_rot32_const_x8(sa_u32x8 n, uint32_t s) {
    return (n << s) | (n >> (32u - s));
}

static inline __attribute__((always_inline)) sa_u32x8 sa_fmix32_x8(sa_u32x8 h) {
    h ^= h >> 16;
    h *= 0x85ebca6bu;
    h ^= h >> 13;
    h *= 0xc2b2ae35u;
    h ^= h >> 16;
    return h;
}

static inline __attribute__((always_inline)) void sa_derive_m_x8_A3(
    sa_u32x8 vkey, sa_u32x8 vaddr, sa_u32x8 *step_m_out, sa_u32x8 *k_mix_out) {
    sa_u32x8 p_addr = vaddr * 0x9e3779b1u;
    sa_u32x8 u_m = (vkey * 0x06a0dd9bu) + p_addr;
    sa_u32x8 v_m = p_addr ^ sa_rot32_const_x8(vkey, 17u);
    sa_u32x8 km_k = sa_fmix32_x8(sa_splat_x8(SA_GUARD_M)  ^ u_m);
    sa_u32x8 km_p = sa_fmix32_x8(sa_splat_x8(SA_GUARD_M2) ^ v_m);
    *k_mix_out  = km_k ^ sa_rot32_const_x8(km_p, 13u);
    *step_m_out = ((km_k + km_p) * 0x06a0dd9bu) | 1u;
}

static inline __attribute__((always_inline)) sa_u32x8 sa_derive_l_x8_A3(
    sa_u32x8 vkey, sa_u32x8 vaddr) {
    sa_u32x8 p_addr = vaddr * 0x85ebca77u;
    sa_u32x8 u_l = (vkey * 0x9e3779b7u) + p_addr;
    sa_u32x8 v_l = p_addr ^ sa_rot32_const_x8(vkey, 15u);
    sa_u32x8 kl_k = sa_fmix32_x8(sa_splat_x8(SA_GUARD_L)  ^ u_l);
    sa_u32x8 kl_p = sa_fmix32_x8(sa_splat_x8(SA_GUARD_L2) ^ v_l);
    return ((kl_k + kl_p) * 0x9e3779b7u) | 1u;
}

static inline __attribute__((always_inline)) sa_u32x8 sa_adc32_x8(
    sa_u32x8 a, sa_u32x8 b, sa_u32x8 cin, sa_u32x8 *cout) {
    sa_u32x8 sum = a + b + cin;
    *cout = ((a & b) | ((a | b) & ~sum)) >> 31u;
    return sum;
}

static inline __attribute__((always_inline)) sa_u32x8 sa_weyl128_fold_x8(const sa_u32x8 wc[4]) {
    return wc[0]
         ^ sa_rot32_const_x8(wc[1], 7u)
         ^ sa_rot32_const_x8(wc[2], 13u)
         ^ sa_rot32_const_x8(wc[3], 23u);
}

static inline __attribute__((always_inline)) sa_u32x8 sa_weyl256_fold_x8(const sa_u32x8 wc[8]) {
    return wc[0]
         ^ sa_rot32_const_x8(wc[1], 5u)
         ^ sa_rot32_const_x8(wc[2], 11u)
         ^ sa_rot32_const_x8(wc[3], 17u)
         ^ sa_rot32_const_x8(wc[4], 23u)
         ^ sa_rot32_const_x8(wc[5], 3u)
         ^ sa_rot32_const_x8(wc[6], 15u)
         ^ sa_rot32_const_x8(wc[7], 29u);
}

static inline __attribute__((always_inline)) void sa_weyl_step_x8(
    sa_u32x8 *wc, const sa_u32x8 *sc, int limbs) {
    sa_u32x8 carry = sa_splat_x8(0u);
    for (int j = 0; j < limbs; ++j) {
        wc[j] = sa_adc32_x8(wc[j], sc[j], carry, &carry);
    }
}

// Exact x % 3u for all uint32_t lanes via reciprocal 0xaaaaaaab >> 33.
static inline __attribute__((always_inline)) sa_u32x8 sa_mod3_x8(sa_u32x8 x) {
#if defined(__AVX2__)
    __m256i vx, magic, lo, hi, q_even, q_odd, q;
    memcpy(&vx, &x, 32);
    magic = _mm256_set1_epi32((int)0xaaaaaaabu);
    lo = _mm256_mul_epu32(vx, magic);
    hi = _mm256_mul_epu32(_mm256_srli_epi64(vx, 32), magic);
    q_even = _mm256_srli_epi64(lo, 33);
    q_odd  = _mm256_srli_epi64(hi, 33);
    q = _mm256_or_si256(q_even, _mm256_slli_epi64(q_odd, 32));
    sa_u32x8 vq;
    memcpy(&vq, &q, 32);
    return x - (vq * 3u);
#else
    sa_u32x8 out;
    for (int lane = 0; lane < 8; ++lane) out[lane] = x[lane] % 3u;
    return out;
#endif
}

// ----------------------------------------------------------------------
// Unified State Structs (with built-in canary region around M)
// ----------------------------------------------------------------------

typedef struct {
    sa_base_t  base;
    sa_li_t    li_var;
    sa_round_t rvar;
    sa_nid_t   nid;
    uint32_t   cons;
    uint32_t   step_l;
    uint32_t   wl;
    uint32_t   wc[8];
    uint32_t   sc[8];
    alignas(64) uint32_t M_raw[SA_M_PRE + SA_M_CAP];
} sa_state_t;

typedef struct {
    sa_base_t  base;
    sa_li_t    li_var;
    sa_round_t rvar;
    sa_nid_t   nid;
    sa_u32x8   cons;
    sa_u32x8   step_l;
    sa_u32x8   wl;
    sa_u32x8   wc[8];
    sa_u32x8   sc[8];
    alignas(32) sa_u32x8 M_raw[SA_M_PRE + SA_M_CAP];
} sa_state_x8_t;

static inline uint32_t *sa_state_M(sa_state_t *st) { return &st->M_raw[SA_M_PRE]; }
static inline const uint32_t *sa_state_Mc(const sa_state_t *st) { return &st->M_raw[SA_M_PRE]; }
static inline sa_u32x8 *sa_state_x8_M(sa_state_x8_t *st) { return &st->M_raw[SA_M_PRE]; }
static inline const sa_u32x8 *sa_state_x8_Mc(const sa_state_x8_t *st) { return &st->M_raw[SA_M_PRE]; }

static inline void sa_fill_canaries(sa_state_t *st) {
    for (size_t k = 0; k < SA_M_PRE + SA_M_CAP; ++k) st->M_raw[k] = SA_CANARY;
}

static inline bool sa_check_canaries(const sa_state_t *st) {
    uint32_t fp = sa_m_footprint(st->nid, sa_round_flags(st->rvar));
    for (uint32_t k = 0; k < SA_M_PRE; ++k) {
        if (st->M_raw[k] != SA_CANARY) return false;
    }
    for (uint32_t k = fp; k < SA_M_CAP; ++k) {
        if (st->M_raw[SA_M_PRE + k] != SA_CANARY) return false;
    }
    return true;
}

// ----------------------------------------------------------------------
// Inline Round & Mixer Helpers (Constant-Propagated by Compiler)
// ----------------------------------------------------------------------

static inline __attribute__((always_inline)) uint32_t sa_map_d_scalar(
    uint32_t x, uint32_t mask, sa_dmode_t dmode) {
    if (dmode == SA_DMODE_ZERO)  return 0u;
    if (dmode == SA_DMODE_MOD3)  return x % 3u;
    if (dmode == SA_DMODE_MASK1) return x & 1u;
    return x & mask;
}

static inline __attribute__((always_inline)) sa_u32x8 sa_map_d_x8(
    sa_u32x8 x, sa_u32x8 vmask, sa_dmode_t dmode) {
    if (dmode == SA_DMODE_ZERO)  return sa_splat_x8(0u);
    if (dmode == SA_DMODE_MOD3)  return sa_mod3_x8(x);
    if (dmode == SA_DMODE_MASK1) return x & 1u;
    return x & vmask;
}

static inline __attribute__((always_inline)) uint32_t sa_eval_round_scalar(
    uint32_t o, uint32_t d_cur, uint32_t cons, uint32_t *s_io, uint32_t rflags) {
    uint32_t a, b;
    if (rflags & SA_RF_NO_ACCUM_S) {
        a = d_cur ^ o;
        if (rflags & SA_RF_XOR_OD_IN_B) {
            b = cons ^ o ^ d_cur;
        } else {
            b = cons ^ (o + d_cur);
        }
    } else {
        uint32_t s = *s_io;
        a = (d_cur ^ o) ^ s;
        s = cons + a;
        *s_io = s;
        if (rflags & SA_RF_XOR_OD_IN_B) {
            b = s ^ o ^ d_cur;
        } else {
            b = s ^ (o + d_cur);
        }
    }
    uint32_t u = (rflags & SA_RF_NO_XS_IN) ? a : ((a >> 13) ^ a);
    uint32_t c;
    if (rflags & SA_RF_NO_ROT_ALL) {
        c = u + b;
    } else if (rflags & SA_RF_NO_ROT_DYN) {
        c = sa_rot32(u, 11u) ^ b;
    } else {
        c = sa_rot32(u, b);
    }
    if (!(rflags & SA_RF_NO_XS_OUT)) {
        c ^= c >> 17u;
    }
    return c;
}

static inline __attribute__((always_inline)) sa_u32x8 sa_eval_round_x8(
    sa_u32x8 o, sa_u32x8 d_cur, sa_u32x8 cons, sa_u32x8 *s_io, uint32_t rflags) {
    sa_u32x8 a, b;
    if (rflags & SA_RF_NO_ACCUM_S) {
        a = d_cur ^ o;
        if (rflags & SA_RF_XOR_OD_IN_B) {
            b = cons ^ o ^ d_cur;
        } else {
            b = cons ^ (o + d_cur);
        }
    } else {
        sa_u32x8 s = *s_io;
        a = (d_cur ^ o) ^ s;
        s = cons + a;
        *s_io = s;
        if (rflags & SA_RF_XOR_OD_IN_B) {
            b = s ^ o ^ d_cur;
        } else {
            b = s ^ (o + d_cur);
        }
    }
    sa_u32x8 u = (rflags & SA_RF_NO_XS_IN) ? a : ((a >> 13) ^ a);
    sa_u32x8 c;
    if (rflags & SA_RF_NO_ROT_ALL) {
        c = u + b;
    } else if (rflags & SA_RF_NO_ROT_DYN) {
        c = sa_rot32_const_x8(u, 11u) ^ b;
    } else {
        c = sa_rot32_x8(u, b);
    }
    if (!(rflags & SA_RF_NO_XS_OUT)) {
        c ^= c >> 17u;
    }
    return c;
}

static inline __attribute__((always_inline)) uint32_t sa_eval_li_scalar(
    uint32_t wl, uint32_t c_prev, uint32_t cons, uint32_t i, sa_li_t li_var) {
    uint32_t x = wl ^ c_prev;
    if (li_var == SA_LI_L0) return sa_rot32(x, cons ^ i);
    if (li_var == SA_LI_L1) return sa_rot32(x, 13u) + (cons ^ i);
    if (li_var == SA_LI_L2) return sa_rot32(x, 13u);
    return x;
}

static inline __attribute__((always_inline)) sa_u32x8 sa_eval_li_x8(
    sa_u32x8 wl, sa_u32x8 c_prev, sa_u32x8 cons, uint32_t i, sa_li_t li_var) {
    sa_u32x8 x = wl ^ c_prev;
    if (li_var == SA_LI_L0) return sa_rot32_x8(x, cons ^ sa_splat_x8(i));
    if (li_var == SA_LI_L1) return sa_rot32_const_x8(x, 13u) + (cons ^ sa_splat_x8(i));
    if (li_var == SA_LI_L2) return sa_rot32_const_x8(x, 13u);
    return x;
}

// ----------------------------------------------------------------------
// Scalar Initialization
// ----------------------------------------------------------------------

static inline void sa_init_single(
    sa_state_t *st, sa_nid_t nid, sa_round_t rvar, uint32_t key, uint32_t addr_hi) {
    uint32_t N = SA_NID_N[nid];
    uint32_t W = sa_effective_w(nid, sa_round_flags(rvar));
    uint32_t step_m, k_mix;
    sa_derive_m_A3(key, addr_hi, &step_m, &k_mix);
    st->base = SA_BASE_C5;
    st->li_var = SA_LI_L0;
    st->rvar = rvar;
    st->nid = nid;
    st->cons = k_mix;
    uint32_t *M = sa_state_M(st);
    uint32_t acc_m = SA_IDX_OFF * step_m;
    for (uint32_t idx = 0; idx < N; ++idx) {
        M[idx] = sa_rot32(acc_m, k_mix ^ idx);
        acc_m += step_m;
    }
    if (W >= 1u) {
        M[N] = M[1];
        for (uint32_t g = 1u; g < W; ++g) {
            M[N + g] = 0u;
        }
    }
}

static inline void sa_init(
    sa_state_t *st, sa_base_t base, sa_li_t li_var, sa_round_t rvar, sa_nid_t nid,
    uint32_t key, uint32_t addr_hi) {
    uint32_t N = SA_NID_N[nid];
    uint32_t W = sa_effective_w(nid, sa_round_flags(rvar));
    uint32_t step_m, k_mix;
    sa_derive_m_A3(key, addr_hi, &step_m, &k_mix);
    uint32_t step_l = (base == SA_BASE_DEAD) ? 0u : sa_derive_l_A3(key, addr_hi);
    st->base = base;
    st->li_var = li_var;
    st->rvar = rvar;
    st->nid = nid;
    st->cons = k_mix;
    st->step_l = step_l;
    st->wl = SA_IDX_OFF * step_l;
    uint32_t *M = sa_state_M(st);
    uint32_t acc_m = SA_IDX_OFF * step_m;
    for (uint32_t idx = 0; idx < N; ++idx) {
        M[idx] = sa_rot32(acc_m, k_mix ^ idx);
        acc_m += step_m;
    }
    if (W >= 1u) {
        M[N] = M[1];
        for (uint32_t g = 1u; g < W; ++g) {
            M[N + g] = 0u;
        }
    }
    if (base == SA_BASE_C5 || base == SA_BASE_C6) {
        int limbs = (base == SA_BASE_C5) ? 4 : 8;
        st->sc[0] = step_l;
        st->wc[0] = SA_IDX_OFF * step_l;
        for (int j = 1; j < limbs; ++j) {
            uint32_t ju = (uint32_t)j;
            st->sc[j] = sa_fmix32(step_l ^ (k_mix + (ju * 0x9e3779b9u)));
            st->wc[j] = sa_fmix32(k_mix  ^ (step_l + (ju * 0x85ebca6bu)));
        }
        for (int j = limbs; j < 8; ++j) {
            st->sc[j] = 0u;
            st->wc[j] = 0u;
        }
    } else {
        for (int j = 0; j < 8; ++j) {
            st->sc[j] = 0u;
            st->wc[j] = 0u;
        }
    }
}

// ----------------------------------------------------------------------
// Scalar Core Cycle Engine (Shared C5/C6 inner loop, branchless on LI & RFLAGS)
// ----------------------------------------------------------------------

static inline __attribute__((always_inline)) void sa_full_cycle_n1_scalar(
    sa_state_t * restrict st, uint32_t * restrict out) {
    uint32_t * restrict M = sa_state_M(st);
    const uint32_t rflags = sa_round_flags(st->rvar);
    uint32_t cons = st->cons;
    uint32_t s = (rflags & SA_RF_NO_ACCUM_S) ? 0u : (cons << 1);
    uint32_t wl = 0u;
    if (st->base == SA_BASE_C5)      wl = sa_weyl128_fold(st->wc);
    else if (st->base == SA_BASE_C6) wl = sa_weyl256_fold(st->wc);
    const uint32_t step_l = st->step_l;

    uint32_t c = sa_eval_round_scalar(M[0], 0u, cons, &s, rflags);
    *out = c;

    uint32_t l0_term = 0u;
    if (st->base != SA_BASE_DEAD) {
        wl += step_l;
        uint32_t li = sa_eval_li_scalar(wl, cons, cons, 0u, st->li_var);
        wl += step_l;
        l0_term = wl;
        if (st->base == SA_BASE_C5) sa_weyl_step(st->wc, st->sc, 4);
        else                        sa_weyl_step(st->wc, st->sc, 8);
        M[0] += li + l0_term;
    }
    st->cons = cons ^ (c + s + l0_term);
    st->wl = wl;
}

// Helper macro for compile-time constant W_C >= 2 with power-of-2 mask or zero d feedback
#define SA_SCALAR_RUN_CYCLES_W(W_C, HAS_D) do {                                           \
    for (size_t _cy = 0; _cy < n_cycles; ++_cy) {                                         \
        uint32_t cons = st->cons;                                                         \
        uint32_t s = (RFLAGS & SA_RF_NO_ACCUM_S) ? 0u : (cons << 1);                      \
        uint32_t wl = 0u;                                                                 \
        if (HAS_WEYL) {                                                                   \
            wl = (st->base == SA_BASE_C5) ? sa_weyl128_fold(st->wc) : sa_weyl256_fold(st->wc); \
        }                                                                                 \
        uint32_t c_prev = cons;                                                           \
        uint32_t d_cur = 0u;                                                              \
        uint32_t d_next = (HAS_D) ? (sa_rot32(cons, 15u) ^ 0x55u) & MASK : 0u;            \
        uint32_t o = M[N - 1u] ^ (M[N] << 1);                                             \
        uint32_t o_termW = 0u;                                                            \
        uint32_t c_last = 0u;                                                             \
        for (uint32_t i = N - 1u; i >= 1u; --i) {                                         \
            uint32_t c = sa_eval_round_scalar(o, (HAS_D) ? d_cur : 0u, cons, &s, RFLAGS); \
            *out++ = c;                                                                   \
            c_last = c;                                                                   \
            if (i >= 2u) {                                                                \
                o = M[i - 1u] ^ ((o ^ o_termW) << 1);                                     \
                o_termW = M[i + ((W_C) - 1u)] << (W_C);                                   \
            }                                                                             \
            if (HAS_WEYL) {                                                               \
                wl += step_l;                                                             \
                M[i + (W_C)] += sa_eval_li_scalar(wl, c_prev, cons, i, LI_VAR);           \
                c_prev = c;                                                               \
            }                                                                             \
            if (HAS_D) {                                                                  \
                d_cur = d_next;                                                           \
                d_next = c & MASK;                                                        \
            }                                                                             \
        }                                                                                 \
        uint32_t l0_term = 0u;                                                            \
        if (HAS_WEYL) {                                                                   \
            wl += step_l;                                                                 \
            l0_term = wl;                                                                 \
            if (st->base == SA_BASE_C5) sa_weyl_step(st->wc, st->sc, 4);                  \
            else                        sa_weyl_step(st->wc, st->sc, 8);                  \
        }                                                                                 \
        M[0] += M[N] - M[1];                                                              \
        for (uint32_t g = 1u; g < (W_C); ++g) {                                           \
            M[g] += M[N + g];                                                             \
            M[N + g] = 0u;                                                                \
        }                                                                                 \
        M[(W_C)] += l0_term;                                                              \
        M[N] = M[1];                                                                      \
        st->cons = cons ^ (c_last + s + l0_term);                                         \
        st->wl = wl;                                                                      \
    }                                                                                     \
} while (0)

static inline __attribute__((always_inline)) void sa_run_cycles_core_scalar(
    sa_state_t * restrict st,
    bool HAS_WEYL,
    sa_li_t LI_VAR,
    uint32_t RFLAGS,
    size_t n_cycles,
    uint32_t * restrict out) {

    const uint32_t N = SA_NID_N[st->nid];
    const uint32_t W_EFF = sa_effective_w(st->nid, RFLAGS);
    uint32_t * restrict M = sa_state_M(st);
    const uint32_t step_l = st->step_l;
    const uint32_t MASK = N - 1u;
    sa_dmode_t eff_dmode = SA_DMODE_MASK;
    if ((RFLAGS & SA_RF_NO_D_FB) || N <= 2u) eff_dmode = SA_DMODE_ZERO;
    else if (st->nid == SA_N_3)              eff_dmode = SA_DMODE_MOD3;
    else if (st->nid == SA_N_3M)             eff_dmode = SA_DMODE_MASK1;

    if (eff_dmode == SA_DMODE_MASK) {
        switch (W_EFF) {
            case 7u: SA_SCALAR_RUN_CYCLES_W(7u, true); return;
            case 6u: SA_SCALAR_RUN_CYCLES_W(6u, true); return;
            case 5u: SA_SCALAR_RUN_CYCLES_W(5u, true); return;
            case 4u: SA_SCALAR_RUN_CYCLES_W(4u, true); return;
            case 3u: SA_SCALAR_RUN_CYCLES_W(3u, true); return;
            case 2u: SA_SCALAR_RUN_CYCLES_W(2u, true); return;
            default: break;
        }
    } else if (eff_dmode == SA_DMODE_ZERO) {
        switch (W_EFF) {
            case 7u: SA_SCALAR_RUN_CYCLES_W(7u, false); return;
            case 6u: SA_SCALAR_RUN_CYCLES_W(6u, false); return;
            case 5u: SA_SCALAR_RUN_CYCLES_W(5u, false); return;
            case 4u: SA_SCALAR_RUN_CYCLES_W(4u, false); return;
            case 3u: SA_SCALAR_RUN_CYCLES_W(3u, false); return;
            case 2u: SA_SCALAR_RUN_CYCLES_W(2u, false); return;
            default: break;
        }
    }

    for (size_t _cy = 0; _cy < n_cycles; ++_cy) {
        uint32_t cons = st->cons;
        uint32_t s = (RFLAGS & SA_RF_NO_ACCUM_S) ? 0u : (cons << 1);
        uint32_t wl = 0u;
        if (HAS_WEYL) {
            wl = (st->base == SA_BASE_C5) ? sa_weyl128_fold(st->wc) : sa_weyl256_fold(st->wc);
        }
        uint32_t c_prev = cons;
        uint32_t d_cur = 0u;
        uint32_t d_next = (eff_dmode == SA_DMODE_ZERO)
            ? 0u
            : sa_map_d_scalar(sa_rot32(cons, 15u) ^ 0x55u, MASK, eff_dmode);

        uint32_t o = (W_EFF == 0u) ? M[N - 1u] : (M[N - 1u] ^ (M[N] << 1));
        uint32_t o_termW = 0u;
        uint32_t c_last = 0u;

        if (W_EFF == 0u) {
            for (uint32_t i = N - 1u; i >= 1u; --i) {
                uint32_t c = sa_eval_round_scalar(o, d_cur, cons, &s, RFLAGS);
                *out++ = c;
                c_last = c;
                if (HAS_WEYL) {
                    wl += step_l;
                    M[i] += sa_eval_li_scalar(wl, c_prev, cons, i, LI_VAR);
                    c_prev = c;
                }
                if (i >= 2u) o = M[i - 1u];
                if (eff_dmode != SA_DMODE_ZERO) {
                    d_cur = d_next;
                    d_next = sa_map_d_scalar(c, MASK, eff_dmode);
                }
            }
        } else if (W_EFF == 1u) {
            for (uint32_t i = N - 1u; i >= 1u; --i) {
                uint32_t c = sa_eval_round_scalar(o, d_cur, cons, &s, RFLAGS);
                *out++ = c;
                c_last = c;
                if (i >= 2u) o = M[i - 1u] ^ (M[i] << 1);
                if (HAS_WEYL) {
                    wl += step_l;
                    M[i + 1u] += sa_eval_li_scalar(wl, c_prev, cons, i, LI_VAR);
                    c_prev = c;
                }
                if (eff_dmode != SA_DMODE_ZERO) {
                    d_cur = d_next;
                    d_next = sa_map_d_scalar(c, MASK, eff_dmode);
                }
            }
        } else {
            // N=3 / N=3m with W_EFF=2 and mod3/mask1
            for (uint32_t i = N - 1u; i >= 1u; --i) {
                uint32_t c = sa_eval_round_scalar(o, d_cur, cons, &s, RFLAGS);
                *out++ = c;
                c_last = c;
                if (i >= 2u) {
                    o = M[i - 1u] ^ ((o ^ o_termW) << 1);
                    o_termW = M[i + 1u] << 2u;
                }
                if (HAS_WEYL) {
                    wl += step_l;
                    M[i + 2u] += sa_eval_li_scalar(wl, c_prev, cons, i, LI_VAR);
                    c_prev = c;
                }
                d_cur = d_next;
                d_next = sa_map_d_scalar(c, MASK, eff_dmode);
            }
        }

        uint32_t l0_term = 0u;
        if (HAS_WEYL) {
            wl += step_l;
            l0_term = wl;
            if (st->base == SA_BASE_C5) sa_weyl_step(st->wc, st->sc, 4);
            else                        sa_weyl_step(st->wc, st->sc, 8);
        }

        if (W_EFF == 0u) {
            M[0] += l0_term;
        } else {
            M[0] += M[N] - M[1];
            for (uint32_t g = 1u; g < W_EFF; ++g) {
                M[g] += M[N + g];
                M[N + g] = 0u;
            }
            M[W_EFF] += l0_term;
            M[N] = M[1];
        }

        st->cons = cons ^ (c_last + s + l0_term);
        st->wl = wl;
    }
}

static void sa_tail_cycle(const sa_state_t * restrict st, size_t rem, uint32_t * restrict out) {
    const uint32_t N = SA_NID_N[st->nid];
    const uint32_t rflags = sa_round_flags(st->rvar);
    const uint32_t W_EFF = sa_effective_w(st->nid, rflags);
    const uint32_t * restrict M = sa_state_Mc(st);
    uint32_t cons = st->cons;
    uint32_t s = (rflags & SA_RF_NO_ACCUM_S) ? 0u : (cons << 1);

    if (N == 1u) {
        if (rem >= 1u) *out = sa_eval_round_scalar(M[0], 0u, cons, &s, rflags);
        return;
    }

    const uint32_t MASK = N - 1u;
    sa_dmode_t eff_dmode = SA_DMODE_MASK;
    if ((rflags & SA_RF_NO_D_FB) || N <= 2u) eff_dmode = SA_DMODE_ZERO;
    else if (st->nid == SA_N_3)              eff_dmode = SA_DMODE_MOD3;
    else if (st->nid == SA_N_3M)             eff_dmode = SA_DMODE_MASK1;

    uint32_t d_cur = 0u;
    uint32_t d_next = (eff_dmode == SA_DMODE_ZERO)
        ? 0u
        : sa_map_d_scalar(sa_rot32(cons, 15u) ^ 0x55u, MASK, eff_dmode);

    uint32_t o = (W_EFF == 0u) ? M[N - 1u] : (M[N - 1u] ^ (M[N] << 1));
    uint32_t o_termW = 0u;
    uint32_t i = N - 1u;

    for (size_t k = 0; k < rem; ++k, --i) {
        uint32_t c = sa_eval_round_scalar(o, d_cur, cons, &s, rflags);
        *out++ = c;
        if (k + 1u < rem) {
            if (W_EFF == 0u)      o = M[i - 1u];
            else if (W_EFF == 1u) o = M[i - 1u] ^ (M[i] << 1);
            else {
                o = M[i - 1u] ^ ((o ^ o_termW) << 1);
                o_termW = M[i + (W_EFF - 1u)] << W_EFF;
            }
            if (eff_dmode != SA_DMODE_ZERO) {
                d_cur = d_next;
                d_next = sa_map_d_scalar(c, MASK, eff_dmode);
            }
        }
    }
}

// ----------------------------------------------------------------------
// AVX2 8-Way Lockstep Initialization & Core Cycle Engine
// ----------------------------------------------------------------------

static inline void sa_init_single_x8(
    sa_state_x8_t *st, sa_nid_t nid, sa_round_t rvar,
    const uint32_t keys[8], const uint32_t addr_his[8]) {
    uint32_t N = SA_NID_N[nid];
    uint32_t W = sa_effective_w(nid, sa_round_flags(rvar));
    sa_u32x8 vkey, vaddr;
    memcpy(&vkey, keys, 32);
    memcpy(&vaddr, addr_his, 32);
    sa_u32x8 step_m, k_mix;
    sa_derive_m_x8_A3(vkey, vaddr, &step_m, &k_mix);
    st->base = SA_BASE_C5;
    st->li_var = SA_LI_L0;
    st->rvar = rvar;
    st->nid = nid;
    st->cons = k_mix;
    sa_u32x8 *M = sa_state_x8_M(st);
    sa_u32x8 acc_m = step_m * SA_IDX_OFF;
    for (uint32_t idx = 0; idx < N; ++idx) {
        M[idx] = sa_rot32_x8(acc_m, k_mix ^ sa_splat_x8(idx));
        acc_m += step_m;
    }
    if (W >= 1u) {
        M[N] = M[1];
        sa_u32x8 z = sa_splat_x8(0u);
        for (uint32_t g = 1u; g < W; ++g) {
            M[N + g] = z;
        }
    }
}

static inline void sa_init_x8(
    sa_state_x8_t *st, sa_base_t base, sa_li_t li_var, sa_round_t rvar, sa_nid_t nid,
    const uint32_t keys[8], const uint32_t addr_his[8]) {
    uint32_t N = SA_NID_N[nid];
    uint32_t W = sa_effective_w(nid, sa_round_flags(rvar));
    sa_u32x8 vkey, vaddr;
    memcpy(&vkey, keys, 32);
    memcpy(&vaddr, addr_his, 32);
    sa_u32x8 step_m, k_mix;
    sa_derive_m_x8_A3(vkey, vaddr, &step_m, &k_mix);
    sa_u32x8 z = sa_splat_x8(0u);
    sa_u32x8 step_l = (base == SA_BASE_DEAD) ? z : sa_derive_l_x8_A3(vkey, vaddr);
    st->base = base;
    st->li_var = li_var;
    st->rvar = rvar;
    st->nid = nid;
    st->cons = k_mix;
    st->step_l = step_l;
    st->wl = step_l * SA_IDX_OFF;
    sa_u32x8 *M = sa_state_x8_M(st);
    sa_u32x8 acc_m = step_m * SA_IDX_OFF;
    for (uint32_t idx = 0; idx < N; ++idx) {
        M[idx] = sa_rot32_x8(acc_m, k_mix ^ sa_splat_x8(idx));
        acc_m += step_m;
    }
    if (W >= 1u) {
        M[N] = M[1];
        for (uint32_t g = 1u; g < W; ++g) {
            M[N + g] = z;
        }
    }
    if (base == SA_BASE_C5 || base == SA_BASE_C6) {
        int limbs = (base == SA_BASE_C5) ? 4 : 8;
        st->sc[0] = step_l;
        st->wc[0] = step_l * SA_IDX_OFF;
        for (int j = 1; j < limbs; ++j) {
            uint32_t ju = (uint32_t)j;
            st->sc[j] = sa_fmix32_x8(step_l ^ (k_mix + sa_splat_x8(ju * 0x9e3779b9u)));
            st->wc[j] = sa_fmix32_x8(k_mix  ^ (step_l + sa_splat_x8(ju * 0x85ebca6bu)));
        }
        for (int j = limbs; j < 8; ++j) {
            st->sc[j] = z;
            st->wc[j] = z;
        }
    } else {
        for (int j = 0; j < 8; ++j) {
            st->sc[j] = z;
            st->wc[j] = z;
        }
    }
}

static inline __attribute__((always_inline)) void sa_full_cycle_n1_x8(
    sa_state_x8_t * restrict st, uint32_t * restrict out) {
    sa_u32x8 * restrict M = sa_state_x8_M(st);
    const uint32_t rflags = sa_round_flags(st->rvar);
    sa_u32x8 z = sa_splat_x8(0u);
    sa_u32x8 cons = st->cons;
    sa_u32x8 s = (rflags & SA_RF_NO_ACCUM_S) ? z : (cons << 1);
    sa_u32x8 wl = z;
    if (st->base == SA_BASE_C5)      wl = sa_weyl128_fold_x8(st->wc);
    else if (st->base == SA_BASE_C6) wl = sa_weyl256_fold_x8(st->wc);
    const sa_u32x8 step_l = st->step_l;

    sa_u32x8 c = sa_eval_round_x8(M[0], z, cons, &s, rflags);
    memcpy(out, &c, 32);

    sa_u32x8 l0_term = z;
    if (st->base != SA_BASE_DEAD) {
        wl += step_l;
        sa_u32x8 li = sa_eval_li_x8(wl, cons, cons, 0u, st->li_var);
        wl += step_l;
        l0_term = wl;
        if (st->base == SA_BASE_C5) sa_weyl_step_x8(st->wc, st->sc, 4);
        else                        sa_weyl_step_x8(st->wc, st->sc, 8);
        M[0] += li + l0_term;
    }
    st->cons = cons ^ (c + s + l0_term);
    st->wl = wl;
}

#define SA_X8_RUN_CYCLES_W(W_C, HAS_D) do {                                               \
    for (size_t _cy = 0; _cy < n_cycles; ++_cy) {                                         \
        sa_u32x8 cons = st->cons;                                                         \
        sa_u32x8 s = (RFLAGS & SA_RF_NO_ACCUM_S) ? z : (cons << 1);                       \
        sa_u32x8 wl = z;                                                                  \
        if (HAS_WEYL) {                                                                   \
            wl = (st->base == SA_BASE_C5) ? sa_weyl128_fold_x8(st->wc) : sa_weyl256_fold_x8(st->wc); \
        }                                                                                 \
        sa_u32x8 c_prev = cons;                                                           \
        sa_u32x8 d_cur = z;                                                               \
        sa_u32x8 d_next = (HAS_D) ? (sa_rot32_const_x8(cons, 15u) ^ 0x55u) & vmask : z;   \
        sa_u32x8 o = M[N - 1u] ^ (M[N] << 1);                                             \
        sa_u32x8 o_termW = z;                                                             \
        sa_u32x8 c_last = z;                                                              \
        for (uint32_t i = N - 1u; i >= 1u; --i) {                                         \
            sa_u32x8 c = sa_eval_round_x8(o, (HAS_D) ? d_cur : z, cons, &s, RFLAGS);      \
            memcpy(out, &c, 32); out += 8; c_last = c;                                    \
            if (i >= 2u) {                                                                \
                o = M[i - 1u] ^ ((o ^ o_termW) << 1);                                     \
                o_termW = M[i + ((W_C) - 1u)] << (W_C);                                   \
            }                                                                             \
            if (HAS_WEYL) {                                                               \
                wl += step_l;                                                             \
                M[i + (W_C)] += sa_eval_li_x8(wl, c_prev, cons, i, LI_VAR);               \
                c_prev = c;                                                               \
            }                                                                             \
            if (HAS_D) {                                                                  \
                d_cur = d_next;                                                           \
                d_next = c & vmask;                                                       \
            }                                                                             \
        }                                                                                 \
        sa_u32x8 l0_term = z;                                                             \
        if (HAS_WEYL) {                                                                   \
            wl += step_l;                                                                 \
            l0_term = wl;                                                                 \
            if (st->base == SA_BASE_C5) sa_weyl_step_x8(st->wc, st->sc, 4);               \
            else                        sa_weyl_step_x8(st->wc, st->sc, 8);               \
        }                                                                                 \
        M[0] += M[N] - M[1];                                                              \
        for (uint32_t g = 1u; g < (W_C); ++g) {                                           \
            M[g] += M[N + g];                                                             \
            M[N + g] = z;                                                                 \
        }                                                                                 \
        M[(W_C)] += l0_term;                                                              \
        M[N] = M[1];                                                                      \
        st->cons = cons ^ (c_last + s + l0_term);                                         \
        st->wl = wl;                                                                      \
    }                                                                                     \
} while (0)

static inline __attribute__((always_inline)) void sa_run_cycles_core_x8(
    sa_state_x8_t * restrict st,
    bool HAS_WEYL,
    sa_li_t LI_VAR,
    uint32_t RFLAGS,
    size_t n_cycles,
    uint32_t * restrict out) {

    const uint32_t N = SA_NID_N[st->nid];
    const uint32_t W_EFF = sa_effective_w(st->nid, RFLAGS);
    sa_u32x8 * restrict M = sa_state_x8_M(st);
    const sa_u32x8 z = sa_splat_x8(0u);
    const sa_u32x8 step_l = st->step_l;
    const sa_u32x8 vmask = sa_splat_x8(N - 1u);
    sa_dmode_t eff_dmode = SA_DMODE_MASK;
    if ((RFLAGS & SA_RF_NO_D_FB) || N <= 2u) eff_dmode = SA_DMODE_ZERO;
    else if (st->nid == SA_N_3)              eff_dmode = SA_DMODE_MOD3;
    else if (st->nid == SA_N_3M)             eff_dmode = SA_DMODE_MASK1;

    if (eff_dmode == SA_DMODE_MASK) {
        switch (W_EFF) {
            case 7u: SA_X8_RUN_CYCLES_W(7u, true); return;
            case 6u: SA_X8_RUN_CYCLES_W(6u, true); return;
            case 5u: SA_X8_RUN_CYCLES_W(5u, true); return;
            case 4u: SA_X8_RUN_CYCLES_W(4u, true); return;
            case 3u: SA_X8_RUN_CYCLES_W(3u, true); return;
            case 2u: SA_X8_RUN_CYCLES_W(2u, true); return;
            default: break;
        }
    } else if (eff_dmode == SA_DMODE_ZERO) {
        switch (W_EFF) {
            case 7u: SA_X8_RUN_CYCLES_W(7u, false); return;
            case 6u: SA_X8_RUN_CYCLES_W(6u, false); return;
            case 5u: SA_X8_RUN_CYCLES_W(5u, false); return;
            case 4u: SA_X8_RUN_CYCLES_W(4u, false); return;
            case 3u: SA_X8_RUN_CYCLES_W(3u, false); return;
            case 2u: SA_X8_RUN_CYCLES_W(2u, false); return;
            default: break;
        }
    }

    for (size_t _cy = 0; _cy < n_cycles; ++_cy) {
        sa_u32x8 cons = st->cons;
        sa_u32x8 s = (RFLAGS & SA_RF_NO_ACCUM_S) ? z : (cons << 1);
        sa_u32x8 wl = z;
        if (HAS_WEYL) {
            wl = (st->base == SA_BASE_C5) ? sa_weyl128_fold_x8(st->wc) : sa_weyl256_fold_x8(st->wc);
        }
        sa_u32x8 c_prev = cons;
        sa_u32x8 d_cur = z;
        sa_u32x8 d_next = (eff_dmode == SA_DMODE_ZERO)
            ? z
            : sa_map_d_x8(sa_rot32_const_x8(cons, 15u) ^ 0x55u, vmask, eff_dmode);

        sa_u32x8 o = (W_EFF == 0u) ? M[N - 1u] : (M[N - 1u] ^ (M[N] << 1));
        sa_u32x8 o_termW = z;
        sa_u32x8 c_last = z;

        if (W_EFF == 0u) {
            for (uint32_t i = N - 1u; i >= 1u; --i) {
                sa_u32x8 c = sa_eval_round_x8(o, d_cur, cons, &s, RFLAGS);
                memcpy(out, &c, 32); out += 8; c_last = c;
                if (HAS_WEYL) {
                    wl += step_l;
                    M[i] += sa_eval_li_x8(wl, c_prev, cons, i, LI_VAR);
                    c_prev = c;
                }
                if (i >= 2u) o = M[i - 1u];
                if (eff_dmode != SA_DMODE_ZERO) {
                    d_cur = d_next;
                    d_next = sa_map_d_x8(c, vmask, eff_dmode);
                }
            }
        } else if (W_EFF == 1u) {
            for (uint32_t i = N - 1u; i >= 1u; --i) {
                sa_u32x8 c = sa_eval_round_x8(o, d_cur, cons, &s, RFLAGS);
                memcpy(out, &c, 32); out += 8; c_last = c;
                if (i >= 2u) o = M[i - 1u] ^ (M[i] << 1);
                if (HAS_WEYL) {
                    wl += step_l;
                    M[i + 1u] += sa_eval_li_x8(wl, c_prev, cons, i, LI_VAR);
                    c_prev = c;
                }
                if (eff_dmode != SA_DMODE_ZERO) {
                    d_cur = d_next;
                    d_next = sa_map_d_x8(c, vmask, eff_dmode);
                }
            }
        } else {
            for (uint32_t i = N - 1u; i >= 1u; --i) {
                sa_u32x8 c = sa_eval_round_x8(o, d_cur, cons, &s, RFLAGS);
                memcpy(out, &c, 32); out += 8; c_last = c;
                if (i >= 2u) {
                    o = M[i - 1u] ^ ((o ^ o_termW) << 1);
                    o_termW = M[i + 1u] << 2u;
                }
                if (HAS_WEYL) {
                    wl += step_l;
                    M[i + 2u] += sa_eval_li_x8(wl, c_prev, cons, i, LI_VAR);
                    c_prev = c;
                }
                d_cur = d_next;
                d_next = sa_map_d_x8(c, vmask, eff_dmode);
            }
        }

        sa_u32x8 l0_term = z;
        if (HAS_WEYL) {
            wl += step_l;
            l0_term = wl;
            if (st->base == SA_BASE_C5) sa_weyl_step_x8(st->wc, st->sc, 4);
            else                        sa_weyl_step_x8(st->wc, st->sc, 8);
        }

        if (W_EFF == 0u) {
            M[0] += l0_term;
        } else {
            M[0] += M[N] - M[1];
            for (uint32_t g = 1u; g < W_EFF; ++g) {
                M[g] += M[N + g];
                M[N + g] = z;
            }
            M[W_EFF] += l0_term;
            M[N] = M[1];
        }

        st->cons = cons ^ (c_last + s + l0_term);
        st->wl = wl;
    }
}

static void sa_tail_cycle_x8(const sa_state_x8_t * restrict st, size_t rem, uint32_t * restrict out) {
    const uint32_t N = SA_NID_N[st->nid];
    const uint32_t rflags = sa_round_flags(st->rvar);
    const uint32_t W_EFF = sa_effective_w(st->nid, rflags);
    const sa_u32x8 * restrict M = sa_state_x8_Mc(st);
    sa_u32x8 z = sa_splat_x8(0u);
    sa_u32x8 cons = st->cons;
    sa_u32x8 s = (rflags & SA_RF_NO_ACCUM_S) ? z : (cons << 1);

    if (N == 1u) {
        if (rem >= 1u) {
            sa_u32x8 c = sa_eval_round_x8(M[0], z, cons, &s, rflags);
            memcpy(out, &c, 32);
        }
        return;
    }

    const sa_u32x8 vmask = sa_splat_x8(N - 1u);
    sa_dmode_t eff_dmode = SA_DMODE_MASK;
    if ((rflags & SA_RF_NO_D_FB) || N <= 2u) eff_dmode = SA_DMODE_ZERO;
    else if (st->nid == SA_N_3)              eff_dmode = SA_DMODE_MOD3;
    else if (st->nid == SA_N_3M)             eff_dmode = SA_DMODE_MASK1;

    sa_u32x8 d_cur = z;
    sa_u32x8 d_next = (eff_dmode == SA_DMODE_ZERO)
        ? z
        : sa_map_d_x8(sa_rot32_const_x8(cons, 15u) ^ 0x55u, vmask, eff_dmode);

    sa_u32x8 o = (W_EFF == 0u) ? M[N - 1u] : (M[N - 1u] ^ (M[N] << 1));
    sa_u32x8 o_termW = z;
    uint32_t i = N - 1u;

    for (size_t k = 0; k < rem; ++k, --i) {
        sa_u32x8 c = sa_eval_round_x8(o, d_cur, cons, &s, rflags);
        memcpy(out, &c, 32);
        out += 8;
        if (k + 1u < rem) {
            if (W_EFF == 0u)      o = M[i - 1u];
            else if (W_EFF == 1u) o = M[i - 1u] ^ (M[i] << 1);
            else {
                o = M[i - 1u] ^ ((o ^ o_termW) << 1);
                o_termW = M[i + (W_EFF - 1u)] << W_EFF;
            }
            if (eff_dmode != SA_DMODE_ZERO) {
                d_cur = d_next;
                d_next = sa_map_d_x8(c, vmask, eff_dmode);
            }
        }
    }
}

// ----------------------------------------------------------------------
// Compact Top-Level Dispatchers (per-kernel noinline for L1i + fast compile)
// ----------------------------------------------------------------------

typedef void (*sa_batch_sc_fn_t)(sa_state_t * restrict, size_t, uint32_t * restrict);
typedef void (*sa_batch_x8_fn_t)(sa_state_x8_t * restrict, size_t, uint32_t * restrict);

static __attribute__((noinline)) void sa_batch_sc_n1(
    sa_state_t * restrict st, size_t n_cycles, uint32_t * restrict out) {
    for (size_t i = 0; i < n_cycles; ++i) sa_full_cycle_n1_scalar(st, out + i);
}
static __attribute__((noinline)) void sa_batch_x8_n1(
    sa_state_x8_t * restrict st, size_t n_cycles, uint32_t * restrict out) {
    for (size_t i = 0; i < n_cycles; ++i) sa_full_cycle_n1_x8(st, out + i * 8u);
}

#define SA_DEF_BATCH_PAIR(RNAME, RF)                                                               \
static __attribute__((noinline)) void sa_bsc_##RNAME##_DEAD(                                       \
    sa_state_t * restrict st, size_t n, uint32_t * restrict o) {                                   \
    sa_run_cycles_core_scalar(st, false, SA_LI_L0, (RF), n, o); }                                  \
static __attribute__((noinline)) void sa_bsc_##RNAME##_L0(                                         \
    sa_state_t * restrict st, size_t n, uint32_t * restrict o) {                                   \
    sa_run_cycles_core_scalar(st, true, SA_LI_L0, (RF), n, o); }                                   \
static __attribute__((noinline)) void sa_bsc_##RNAME##_L1(                                         \
    sa_state_t * restrict st, size_t n, uint32_t * restrict o) {                                   \
    sa_run_cycles_core_scalar(st, true, SA_LI_L1, (RF), n, o); }                                   \
static __attribute__((noinline)) void sa_bsc_##RNAME##_L2(                                         \
    sa_state_t * restrict st, size_t n, uint32_t * restrict o) {                                   \
    sa_run_cycles_core_scalar(st, true, SA_LI_L2, (RF), n, o); }                                   \
static __attribute__((noinline)) void sa_bsc_##RNAME##_L3(                                         \
    sa_state_t * restrict st, size_t n, uint32_t * restrict o) {                                   \
    sa_run_cycles_core_scalar(st, true, SA_LI_L3, (RF), n, o); }                                   \
static __attribute__((noinline)) void sa_bx8_##RNAME##_DEAD(                                       \
    sa_state_x8_t * restrict st, size_t n, uint32_t * restrict o) {                                \
    sa_run_cycles_core_x8(st, false, SA_LI_L0, (RF), n, o); }                                      \
static __attribute__((noinline)) void sa_bx8_##RNAME##_L0(                                         \
    sa_state_x8_t * restrict st, size_t n, uint32_t * restrict o) {                                \
    sa_run_cycles_core_x8(st, true, SA_LI_L0, (RF), n, o); }                                       \
static __attribute__((noinline)) void sa_bx8_##RNAME##_L1(                                         \
    sa_state_x8_t * restrict st, size_t n, uint32_t * restrict o) {                                \
    sa_run_cycles_core_x8(st, true, SA_LI_L1, (RF), n, o); }                                       \
static __attribute__((noinline)) void sa_bx8_##RNAME##_L2(                                         \
    sa_state_x8_t * restrict st, size_t n, uint32_t * restrict o) {                                \
    sa_run_cycles_core_x8(st, true, SA_LI_L2, (RF), n, o); }                                       \
static __attribute__((noinline)) void sa_bx8_##RNAME##_L3(                                         \
    sa_state_x8_t * restrict st, size_t n, uint32_t * restrict o) {                                \
    sa_run_cycles_core_x8(st, true, SA_LI_L3, (RF), n, o); }

SA_DEF_BATCH_PAIR(R0,  SA_RF_NONE)
SA_DEF_BATCH_PAIR(R1,  SA_RF_NO_ROT_DYN)
SA_DEF_BATCH_PAIR(R2,  SA_RF_NO_ROT_ALL)
SA_DEF_BATCH_PAIR(R3,  SA_RF_XOR_OD_IN_B)
SA_DEF_BATCH_PAIR(R4,  SA_RF_NO_XS_IN)
SA_DEF_BATCH_PAIR(R5,  SA_RF_NO_XS_OUT)
SA_DEF_BATCH_PAIR(R6,  SA_RF_NO_ACCUM_S)
SA_DEF_BATCH_PAIR(R7,  SA_RF_NO_D_FB)
SA_DEF_BATCH_PAIR(R8A, SA_RF_WIN_W1)
SA_DEF_BATCH_PAIR(R8B, SA_RF_WIN_W0)
SA_DEF_BATCH_PAIR(R9,  SA_R9_FLAGS)
SA_DEF_BATCH_PAIR(R10, SA_R10_FLAGS)
SA_DEF_BATCH_PAIR(R11, SA_R11_FLAGS)

#define SA_ROW_SC(RNAME) { sa_bsc_##RNAME##_L0, sa_bsc_##RNAME##_L1, sa_bsc_##RNAME##_L2, sa_bsc_##RNAME##_L3, sa_bsc_##RNAME##_DEAD }
#define SA_ROW_X8(RNAME) { sa_bx8_##RNAME##_L0, sa_bx8_##RNAME##_L1, sa_bx8_##RNAME##_L2, sa_bx8_##RNAME##_L3, sa_bx8_##RNAME##_DEAD }

static const sa_batch_sc_fn_t SA_BATCH_SC_TBL[SA_NUM_ROUNDS][5] = {
    SA_ROW_SC(R0), SA_ROW_SC(R1), SA_ROW_SC(R2), SA_ROW_SC(R3), SA_ROW_SC(R4),
    SA_ROW_SC(R5), SA_ROW_SC(R6), SA_ROW_SC(R7), SA_ROW_SC(R8A), SA_ROW_SC(R8B),
    SA_ROW_SC(R9), SA_ROW_SC(R10), SA_ROW_SC(R11)
};
static const sa_batch_x8_fn_t SA_BATCH_X8_TBL[SA_NUM_ROUNDS][5] = {
    SA_ROW_X8(R0), SA_ROW_X8(R1), SA_ROW_X8(R2), SA_ROW_X8(R3), SA_ROW_X8(R4),
    SA_ROW_X8(R5), SA_ROW_X8(R6), SA_ROW_X8(R7), SA_ROW_X8(R8A), SA_ROW_X8(R8B),
    SA_ROW_X8(R9), SA_ROW_X8(R10), SA_ROW_X8(R11)
};

static inline sa_batch_sc_fn_t sa_resolve_batch_sc(const sa_state_t *st) {
    if (st->nid == SA_N_1) return sa_batch_sc_n1;
    uint32_t col = (st->base == SA_BASE_DEAD) ? 4u : (uint32_t)st->li_var;
    return SA_BATCH_SC_TBL[st->rvar][col];
}
static inline sa_batch_x8_fn_t sa_resolve_batch_x8(const sa_state_x8_t *st) {
    if (st->nid == SA_N_1) return sa_batch_x8_n1;
    uint32_t col = (st->base == SA_BASE_DEAD) ? 4u : (uint32_t)st->li_var;
    return SA_BATCH_X8_TBL[st->rvar][col];
}

static inline void sa_full_cycle(sa_state_t * restrict st, uint32_t * restrict out) {
    sa_resolve_batch_sc(st)(st, 1u, out);
}

static inline void sa_full_cycle_x8(sa_state_x8_t * restrict st, uint32_t * restrict out) {
    sa_resolve_batch_x8(st)(st, 1u, out);
}

static void sa_orbit_buf(
    sa_base_t base, sa_li_t li_var, sa_round_t rvar, sa_nid_t nid,
    uint32_t key, uint32_t addr_hi, size_t count, uint32_t *out) {
    if (count == 0u) return;
    const size_t max_single = (size_t)SA_NID_CYC[nid];
    sa_state_t st;
    if (count <= max_single) {
        sa_init_single(&st, nid, rvar, key, addr_hi);
        sa_tail_cycle(&st, count, out);
        return;
    }
    sa_init(&st, base, li_var, rvar, nid, key, addr_hi);
    size_t n_full = (count - 1u) / max_single;
    if (n_full > 0u) {
        sa_resolve_batch_sc(&st)(&st, n_full, out);
        out += n_full * max_single;
        count -= n_full * max_single;
    }
    if (count > 0u) {
        sa_tail_cycle(&st, count, out);
    }
}

static void sa_orbit_x8_buf(
    sa_base_t base, sa_li_t li_var, sa_round_t rvar, sa_nid_t nid,
    const uint32_t keys[8], const uint32_t addr_his[8],
    size_t count, uint32_t *out_interleaved) {
    if (count == 0u) return;
    const size_t max_single = (size_t)SA_NID_CYC[nid];
    sa_state_x8_t st;
    if (count <= max_single) {
        sa_init_single_x8(&st, nid, rvar, keys, addr_his);
        sa_tail_cycle_x8(&st, count, out_interleaved);
        return;
    }
    sa_init_x8(&st, base, li_var, rvar, nid, keys, addr_his);
    size_t n_full = (count - 1u) / max_single;
    if (n_full > 0u) {
        sa_resolve_batch_x8(&st)(&st, n_full, out_interleaved);
        out_interleaved += n_full * max_single * 8u;
        count -= n_full * max_single;
    }
    if (count > 0u) {
        sa_tail_cycle_x8(&st, count, out_interleaved);
    }
}

#endif // STAGE_A_KERNELS_H
