// stage_c_kernels.h
// Parametric multi-cycle Stage C kernels (C0..C6 x N in {256, 64, 32, 16, 8, 4})
// with W = min(7, N - 1), Opsi_A3 key-mixing, W2_D2_xag_opt round core,
// and lockstep 8-way AVX2 (u32x8) variants.
//
// Isolated experimental header — does NOT modify src/ra_core/c/ra_core.h.

#ifndef STAGE_C_KERNELS_H
#define STAGE_C_KERNELS_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdalign.h>

#if defined(__AVX2__)
#include <immintrin.h>
#endif

typedef enum {
    SC_C0_SWAP = 0,     // Baseline v2: swap(L[i], L[d_next]); li = L[i]
    SC_C1_READONLY = 1, // Read-only L: li = L[d_next] (no swap)
    SC_C2_WEYL = 2,     // Weyl-walk + local feedback (no L array, -50% state)
    SC_C3_RING4 = 3,    // 4-word ARX register ring (no L array, 0 L mem access)
    SC_C4_DEAD = 4,     // Negative control: li = 0, l0_term = 0
    SC_C5_WEYL128 = 5,  // 128-bit cycle-Weyl + per-step walk (no L, min period >= 2^128 cycles)
    SC_C6_WEYL256 = 6   // 256-bit cycle-Weyl + per-step walk (no L, min period >= 2^256 cycles)
} sc_cand_t;

#define SC_NUM_CANDS 7

static const char *const SC_CAND_NAMES[SC_NUM_CANDS] = {
    "C0", "C1", "C2", "C3", "C4", "C5", "C6"
};

#define SC_IDX_OFF  1u
#define SC_GUARD_L  0x38916df4u
#define SC_GUARD_M  0x6c26fc92u
#define SC_GUARD_L2 0x3eb13b90u
#define SC_GUARD_M2 0x392456deu

static inline __attribute__((always_inline)) uint32_t sc_rot32(uint32_t n, uint32_t r) {
    uint32_t s = r & 31u;
    return (n << s) | (n >> ((-s) & 31u));
}

static inline __attribute__((always_inline)) uint32_t sc_fmix32(uint32_t h) {
    h ^= h >> 16;
    h *= 0x85ebca6bu;
    h ^= h >> 13;
    h *= 0xc2b2ae35u;
    h ^= h >> 16;
    return h;
}

static inline __attribute__((always_inline)) void sc_derive_m_A3(
    uint32_t key, uint32_t addr_hi, uint32_t *step_m_out, uint32_t *k_mix_out) {
    uint32_t p_addr = 0x9e3779b1u * addr_hi;
    uint32_t u_m = (0x06a0dd9bu * key) + p_addr;
    uint32_t v_m = p_addr ^ sc_rot32(key, 17);
    uint32_t km_k = sc_fmix32(SC_GUARD_M  ^ u_m);
    uint32_t km_p = sc_fmix32(SC_GUARD_M2 ^ v_m);
    *k_mix_out  = km_k ^ sc_rot32(km_p, 13);
    *step_m_out = (0x06a0dd9bu * (km_k + km_p)) | 1u;
}

static inline __attribute__((always_inline)) uint32_t sc_derive_l_A3(
    uint32_t key, uint32_t addr_hi) {
    uint32_t p_addr = 0x85ebca77u * addr_hi;
    uint32_t u_l = (0x9e3779b7u * key) + p_addr;
    uint32_t v_l = p_addr ^ sc_rot32(key, 15);
    uint32_t kl_k = sc_fmix32(SC_GUARD_L  ^ u_l);
    uint32_t kl_p = sc_fmix32(SC_GUARD_L2 ^ v_l);
    return (0x9e3779b7u * (kl_k + kl_p)) | 1u;
}

typedef uint32_t sc_u32x8 __attribute__((vector_size(32)));

static inline __attribute__((always_inline)) sc_u32x8 sc_splat_x8(uint32_t x) {
    return (sc_u32x8){x, x, x, x, x, x, x, x};
}

static inline __attribute__((always_inline)) sc_u32x8 sc_rot32_x8(sc_u32x8 n, sc_u32x8 r) {
    sc_u32x8 s = r & 31u;
    sc_u32x8 ns = (0u - s) & 31u;
    return (n << s) | (n >> ns);
}

static inline __attribute__((always_inline)) sc_u32x8 sc_fmix32_x8(sc_u32x8 h) {
    h ^= h >> 16;
    h *= 0x85ebca6bu;
    h ^= h >> 13;
    h *= 0xc2b2ae35u;
    h ^= h >> 16;
    return h;
}

static inline __attribute__((always_inline)) void sc_derive_m_x8_A3(
    sc_u32x8 vkey, sc_u32x8 vaddr, sc_u32x8 *step_m_out, sc_u32x8 *k_mix_out) {
    sc_u32x8 p_addr = vaddr * 0x9e3779b1u;
    sc_u32x8 u_m = (vkey * 0x06a0dd9bu) + p_addr;
    sc_u32x8 v_m = p_addr ^ sc_rot32_x8(vkey, sc_splat_x8(17u));
    sc_u32x8 km_k = sc_fmix32_x8(sc_splat_x8(SC_GUARD_M)  ^ u_m);
    sc_u32x8 km_p = sc_fmix32_x8(sc_splat_x8(SC_GUARD_M2) ^ v_m);
    *k_mix_out  = km_k ^ sc_rot32_x8(km_p, sc_splat_x8(13u));
    *step_m_out = ((km_k + km_p) * 0x06a0dd9bu) | 1u;
}

static inline __attribute__((always_inline)) sc_u32x8 sc_derive_l_x8_A3(
    sc_u32x8 vkey, sc_u32x8 vaddr) {
    sc_u32x8 p_addr = vaddr * 0x85ebca77u;
    sc_u32x8 u_l = (vkey * 0x9e3779b7u) + p_addr;
    sc_u32x8 v_l = p_addr ^ sc_rot32_x8(vkey, sc_splat_x8(15u));
    sc_u32x8 kl_k = sc_fmix32_x8(sc_splat_x8(SC_GUARD_L)  ^ u_l);
    sc_u32x8 kl_p = sc_fmix32_x8(sc_splat_x8(SC_GUARD_L2) ^ v_l);
    return ((kl_k + kl_p) * 0x9e3779b7u) | 1u;
}

static inline __attribute__((always_inline)) uint32_t sc_adc32(
    uint32_t a, uint32_t b, uint32_t cin, uint32_t *cout) {
    uint32_t sum = a + b + cin;
    *cout = ((a & b) | ((a | b) & ~sum)) >> 31u;
    return sum;
}

static inline __attribute__((always_inline)) sc_u32x8 sc_adc32_x8(
    sc_u32x8 a, sc_u32x8 b, sc_u32x8 cin, sc_u32x8 *cout) {
    sc_u32x8 sum = a + b + cin;
    *cout = ((a & b) | ((a | b) & ~sum)) >> 31u;
    return sum;
}

static inline __attribute__((always_inline)) uint32_t sc_weyl128_fold(const uint32_t wc[4]) {
    return wc[0]
         ^ sc_rot32(wc[1], 7u)
         ^ sc_rot32(wc[2], 13u)
         ^ sc_rot32(wc[3], 23u);
}

static inline __attribute__((always_inline)) uint32_t sc_weyl256_fold(const uint32_t wc[8]) {
    return wc[0]
         ^ sc_rot32(wc[1], 5u)
         ^ sc_rot32(wc[2], 11u)
         ^ sc_rot32(wc[3], 17u)
         ^ sc_rot32(wc[4], 23u)
         ^ sc_rot32(wc[5], 3u)
         ^ sc_rot32(wc[6], 15u)
         ^ sc_rot32(wc[7], 29u);
}

static inline __attribute__((always_inline)) void sc_weyl_step(
    uint32_t *wc, const uint32_t *sc, int limbs) {
    uint32_t carry = 0u;
    for (int j = 0; j < limbs; ++j) {
        wc[j] = sc_adc32(wc[j], sc[j], carry, &carry);
    }
}

static inline __attribute__((always_inline)) sc_u32x8 sc_weyl128_fold_x8(const sc_u32x8 wc[4]) {
    return wc[0]
         ^ sc_rot32_x8(wc[1], sc_splat_x8(7u))
         ^ sc_rot32_x8(wc[2], sc_splat_x8(13u))
         ^ sc_rot32_x8(wc[3], sc_splat_x8(23u));
}

static inline __attribute__((always_inline)) sc_u32x8 sc_weyl256_fold_x8(const sc_u32x8 wc[8]) {
    return wc[0]
         ^ sc_rot32_x8(wc[1], sc_splat_x8(5u))
         ^ sc_rot32_x8(wc[2], sc_splat_x8(11u))
         ^ sc_rot32_x8(wc[3], sc_splat_x8(17u))
         ^ sc_rot32_x8(wc[4], sc_splat_x8(23u))
         ^ sc_rot32_x8(wc[5], sc_splat_x8(3u))
         ^ sc_rot32_x8(wc[6], sc_splat_x8(15u))
         ^ sc_rot32_x8(wc[7], sc_splat_x8(29u));
}

static inline __attribute__((always_inline)) void sc_weyl_step_x8(
    sc_u32x8 *wc, const sc_u32x8 *sc, int limbs) {
    sc_u32x8 carry = sc_splat_x8(0u);
    for (int j = 0; j < limbs; ++j) {
        wc[j] = sc_adc32_x8(wc[j], sc[j], carry, &carry);
    }
}

// ----------------------------------------------------------------------
// Macro generator for each (SC_N, SC_W) with SC_W = min(7, SC_N - 1)
// ----------------------------------------------------------------------

#define DEFINE_STAGE_C_N(SC_N, SC_W)                                                     \
                                                                                         \
typedef struct {                                                                         \
    sc_cand_t cand;                                                                      \
    uint32_t cons;                                                                       \
    uint32_t step_l;                                                                     \
    uint32_t wl;                                                                         \
    uint32_t r[4];                                                                       \
    uint32_t r_idx;                                                                      \
    uint32_t wc[8];                                                                      \
    uint32_t sc[8];                                                                      \
    alignas(64) uint32_t L[SC_N];                                                        \
    alignas(64) uint32_t M[SC_N + 8];                                                    \
} sc_state_##SC_N##_t;                                                                   \
                                                                                         \
static inline void sc_init_single_##SC_N(                                                \
    sc_state_##SC_N##_t *st, uint32_t key, uint32_t addr_hi) {                           \
    uint32_t step_m, k_mix;                                                              \
    sc_derive_m_A3(key, addr_hi, &step_m, &k_mix);                                       \
    st->cons = k_mix;                                                                    \
    uint32_t acc_m = SC_IDX_OFF * step_m;                                                \
    for (uint32_t idx = 0; idx < (uint32_t)(SC_N); ++idx) {                              \
        st->M[idx] = sc_rot32(acc_m, k_mix ^ idx);                                       \
        acc_m += step_m;                                                                 \
    }                                                                                    \
    st->M[SC_N] = st->M[1];                                                              \
    for (int g = 1; g < (SC_W); ++g) {                                                   \
        st->M[SC_N + g] = 0u;                                                            \
    }                                                                                    \
}                                                                                        \
                                                                                         \
static inline void sc_init_##SC_N(                                                       \
    sc_state_##SC_N##_t *st, sc_cand_t cand, uint32_t key, uint32_t addr_hi) {           \
    uint32_t step_m, k_mix;                                                              \
    sc_derive_m_A3(key, addr_hi, &step_m, &k_mix);                                       \
    uint32_t step_l = (cand == SC_C4_DEAD) ? 0u : sc_derive_l_A3(key, addr_hi);          \
    st->cand = cand;                                                                     \
    st->cons = k_mix;                                                                    \
    st->step_l = step_l;                                                                 \
    st->wl = SC_IDX_OFF * step_l;                                                        \
    st->r_idx = 0u;                                                                      \
    uint32_t acc_m = SC_IDX_OFF * step_m;                                                \
    for (uint32_t idx = 0; idx < (uint32_t)(SC_N); ++idx) {                              \
        st->M[idx] = sc_rot32(acc_m, k_mix ^ idx);                                       \
        acc_m += step_m;                                                                 \
    }                                                                                    \
    st->M[SC_N] = st->M[1];                                                              \
    for (int g = 1; g < (SC_W); ++g) {                                                   \
        st->M[SC_N + g] = 0u;                                                            \
    }                                                                                    \
    if (cand == SC_C0_SWAP || cand == SC_C1_READONLY) {                                  \
        uint32_t acc_l = SC_IDX_OFF * step_l;                                            \
        for (uint32_t idx = 0; idx < (uint32_t)(SC_N); ++idx) {                          \
            st->L[idx] = sc_rot32(acc_l, k_mix ^ idx);                                   \
            acc_l += step_l;                                                             \
        }                                                                                \
    } else if (cand == SC_C3_RING4) {                                                    \
        uint32_t acc_l = SC_IDX_OFF * step_l;                                            \
        for (uint32_t idx = 0; idx < 4u; ++idx) {                                        \
            st->r[idx] = sc_rot32(acc_l, k_mix ^ idx);                                   \
            acc_l += step_l;                                                             \
        }                                                                                \
    } else if (cand == SC_C5_WEYL128 || cand == SC_C6_WEYL256) {                         \
        int limbs = (cand == SC_C5_WEYL128) ? 4 : 8;                                     \
        st->sc[0] = step_l;                                                              \
        st->wc[0] = SC_IDX_OFF * step_l;                                                 \
        for (int j = 1; j < limbs; ++j) {                                                \
            uint32_t ju = (uint32_t)j;                                                   \
            st->sc[j] = sc_fmix32(step_l ^ (k_mix + (ju * 0x9e3779b9u)));                \
            st->wc[j] = sc_fmix32(k_mix  ^ (step_l + (ju * 0x85ebca6bu)));               \
        }                                                                                \
        for (int j = limbs; j < 8; ++j) {                                                \
            st->sc[j] = 0u;                                                              \
            st->wc[j] = 0u;                                                              \
        }                                                                                \
    }                                                                                    \
}                                                                                        \
                                                                                         \
static inline void sc_full_cycle_impl_##SC_N(                                            \
    sc_state_##SC_N##_t * restrict st, sc_cand_t cand, uint32_t * restrict out) {        \
    const uint32_t MASK = (uint32_t)((SC_N) - 1u);                                       \
    uint32_t * restrict M = st->M;                                                       \
    uint32_t * restrict L = st->L;                                                       \
    uint32_t cons = st->cons;                                                            \
    uint32_t s = cons << 1;                                                              \
    uint32_t d_cur = 0u;                                                                 \
    uint32_t d_next = (sc_rot32(cons, 15) ^ 0x55u) & MASK;                               \
    uint32_t o = M[(SC_N) - 1] ^ (M[SC_N] << 1);                                         \
    uint32_t o_termW = 0u;                                                               \
    uint32_t c_prev = cons;                                                              \
    uint32_t wl = st->wl;                                                                \
    if (cand == SC_C5_WEYL128) {                                                         \
        wl = sc_weyl128_fold(st->wc);                                                    \
    } else if (cand == SC_C6_WEYL256) {                                                  \
        wl = sc_weyl256_fold(st->wc);                                                    \
    }                                                                                    \
    const uint32_t step_l = st->step_l;                                                  \
    uint32_t r0 = st->r[0], r1 = st->r[1], r2 = st->r[2], r3 = st->r[3];                 \
    uint32_t r_idx = st->r_idx;                                                          \
    uint32_t c_last = 0u;                                                                \
                                                                                         \
    for (uint32_t i = (uint32_t)((SC_N) - 1u); i >= 1u; --i) {                           \
        uint32_t a = (d_cur ^ o) ^ s;                                                    \
        s = cons + a;                                                                    \
        uint32_t b = s ^ (o + d_cur);                                                    \
        uint32_t u = (a >> 13) ^ a;                                                      \
        uint32_t c = sc_rot32(u, b);                                                     \
        c ^= c >> 17u;                                                                   \
        *out++ = c;                                                                      \
        c_last = c;                                                                      \
                                                                                         \
        if (i >= 2u) {                                                                   \
            o = M[i - 1u] ^ ((o ^ o_termW) << 1);                                        \
            o_termW = M[i + (uint32_t)((SC_W) - 1)] << (SC_W);                           \
        }                                                                                \
                                                                                         \
        if (cand == SC_C0_SWAP) {                                                        \
            uint32_t tmp = L[i];                                                         \
            uint32_t li = L[d_next];                                                     \
            L[i] = li;                                                                   \
            L[d_next] = tmp;                                                             \
            M[i + (uint32_t)(SC_W)] += li;                                               \
        } else if (cand == SC_C1_READONLY) {                                             \
            uint32_t li = L[d_next];                                                     \
            M[i + (uint32_t)(SC_W)] += li;                                               \
        } else if (cand == SC_C2_WEYL || cand == SC_C5_WEYL128 || cand == SC_C6_WEYL256) { \
            wl += step_l;                                                                \
            uint32_t li = sc_rot32(wl ^ c_prev, cons ^ i);                               \
            M[i + (uint32_t)(SC_W)] += li;                                               \
            c_prev = c;                                                                  \
        } else if (cand == SC_C3_RING4) {                                                \
            uint32_t li;                                                                 \
            uint32_t t = r_idx & 3u;                                                     \
            if (t == 0u)      { r0 = sc_rot32(r0 + r1, 7u) ^ c_prev; li = r0; }          \
            else if (t == 1u) { r1 = sc_rot32(r1 + r2, 7u) ^ c_prev; li = r1; }          \
            else if (t == 2u) { r2 = sc_rot32(r2 + r3, 7u) ^ c_prev; li = r2; }          \
            else              { r3 = sc_rot32(r3 + r0, 7u) ^ c_prev; li = r3; }          \
            r_idx++;                                                                     \
            M[i + (uint32_t)(SC_W)] += li;                                               \
            c_prev = c;                                                                  \
        }                                                                                \
                                                                                         \
        d_cur = d_next;                                                                  \
        d_next = c & MASK;                                                               \
    }                                                                                    \
                                                                                         \
    uint32_t l0_term = 0u;                                                               \
    if (cand == SC_C0_SWAP || cand == SC_C1_READONLY) {                                  \
        l0_term = L[0];                                                                  \
    } else if (cand == SC_C2_WEYL) {                                                     \
        wl += step_l;                                                                    \
        l0_term = wl;                                                                    \
    } else if (cand == SC_C5_WEYL128) {                                                  \
        wl += step_l;                                                                    \
        l0_term = wl;                                                                    \
        sc_weyl_step(st->wc, st->sc, 4);                                                 \
    } else if (cand == SC_C6_WEYL256) {                                                  \
        wl += step_l;                                                                    \
        l0_term = wl;                                                                    \
        sc_weyl_step(st->wc, st->sc, 8);                                                 \
    } else if (cand == SC_C3_RING4) {                                                    \
        l0_term = r0;                                                                    \
    }                                                                                    \
                                                                                         \
    M[0] += M[SC_N] - M[1];                                                              \
    for (int g = 1; g < (SC_W); ++g) {                                                   \
        M[g] += M[SC_N + g];                                                             \
        M[SC_N + g] = 0u;                                                                \
    }                                                                                    \
    M[SC_W] += l0_term;                                                                  \
    M[SC_N] = M[1];                                                                      \
                                                                                         \
    st->cons = cons ^ (c_last + s + l0_term);                                            \
    st->wl = wl;                                                                         \
    st->r[0] = r0; st->r[1] = r1; st->r[2] = r2; st->r[3] = r3;                          \
    st->r_idx = r_idx;                                                                   \
}                                                                                        \
                                                                                         \
static void sc_full_cycle_##SC_N(                                                        \
    sc_state_##SC_N##_t * restrict st, uint32_t * restrict out) {                        \
    switch (st->cand) {                                                                  \
        case SC_C0_SWAP:     sc_full_cycle_impl_##SC_N(st, SC_C0_SWAP, out);     break;  \
        case SC_C1_READONLY: sc_full_cycle_impl_##SC_N(st, SC_C1_READONLY, out); break;  \
        case SC_C2_WEYL:     sc_full_cycle_impl_##SC_N(st, SC_C2_WEYL, out);     break;  \
        case SC_C3_RING4:    sc_full_cycle_impl_##SC_N(st, SC_C3_RING4, out);    break;  \
        case SC_C4_DEAD:     sc_full_cycle_impl_##SC_N(st, SC_C4_DEAD, out);     break;  \
        case SC_C5_WEYL128:  sc_full_cycle_impl_##SC_N(st, SC_C5_WEYL128, out);  break;  \
        case SC_C6_WEYL256:  sc_full_cycle_impl_##SC_N(st, SC_C6_WEYL256, out);  break;  \
    }                                                                                    \
}                                                                                        \
                                                                                         \
static inline void sc_tail_cycle_##SC_N(                                                 \
    const sc_state_##SC_N##_t * restrict st, size_t rem, uint32_t * restrict out) {      \
    const uint32_t MASK = (uint32_t)((SC_N) - 1u);                                       \
    const uint32_t * restrict M = st->M;                                                 \
    uint32_t cons = st->cons;                                                            \
    uint32_t s = cons << 1;                                                              \
    uint32_t d_cur = 0u;                                                                 \
    uint32_t d_next = (sc_rot32(cons, 15) ^ 0x55u) & MASK;                               \
    uint32_t o = M[(SC_N) - 1] ^ (M[SC_N] << 1);                                         \
    uint32_t o_termW = 0u;                                                               \
    uint32_t i = (uint32_t)((SC_N) - 1u);                                                \
    for (size_t k = 0; k < rem; ++k, --i) {                                              \
        uint32_t a = (d_cur ^ o) ^ s;                                                    \
        s = cons + a;                                                                    \
        uint32_t b = s ^ (o + d_cur);                                                    \
        uint32_t u = (a >> 13) ^ a;                                                      \
        uint32_t c = sc_rot32(u, b);                                                     \
        c ^= c >> 17u;                                                                   \
        *out++ = c;                                                                      \
        if (k + 1u < rem) {                                                              \
            o = M[i - 1u] ^ ((o ^ o_termW) << 1);                                        \
            o_termW = M[i + (uint32_t)((SC_W) - 1)] << (SC_W);                           \
            d_cur = d_next;                                                              \
            d_next = c & MASK;                                                           \
        }                                                                                \
    }                                                                                    \
}                                                                                        \
                                                                                         \
static void sc_orbit_buf_##SC_N(                                                         \
    sc_cand_t cand, uint32_t key, uint32_t addr_hi, size_t count, uint32_t *out) {       \
    if (count == 0u) return;                                                             \
    const size_t max_single = (size_t)((SC_N) - 1);                                      \
    sc_state_##SC_N##_t st;                                                              \
    if (count <= max_single) {                                                           \
        sc_init_single_##SC_N(&st, key, addr_hi);                                        \
        sc_tail_cycle_##SC_N(&st, count, out);                                           \
        return;                                                                          \
    }                                                                                    \
    sc_init_##SC_N(&st, cand, key, addr_hi);                                             \
    uint32_t *cursor = out;                                                              \
    while (count > max_single) {                                                         \
        sc_full_cycle_##SC_N(&st, cursor);                                               \
        cursor += max_single;                                                            \
        count -= max_single;                                                             \
    }                                                                                    \
    if (count > 0u) {                                                                    \
        sc_tail_cycle_##SC_N(&st, count, cursor);                                        \
    }                                                                                    \
}                                                                                        \
                                                                                         \
/* ---------------- 8-Way Lockstep AVX2 (u32x8) ---------------- */                      \
                                                                                         \
typedef struct {                                                                         \
    sc_cand_t cand;                                                                      \
    sc_u32x8 cons;                                                                       \
    sc_u32x8 step_l;                                                                     \
    sc_u32x8 wl;                                                                         \
    sc_u32x8 r[4];                                                                       \
    uint32_t r_idx;                                                                      \
    sc_u32x8 wc[8];                                                                      \
    sc_u32x8 sc[8];                                                                      \
    alignas(32) uint32_t L[(SC_N) * 8];                                                  \
    alignas(32) sc_u32x8 M[(SC_N) + 8];                                                  \
} sc_state_x8_##SC_N##_t;                                                                \
                                                                                         \
static inline void sc_init_single_x8_##SC_N(                                             \
    sc_state_x8_##SC_N##_t *st, const uint32_t keys[8], const uint32_t addr_his[8]) {    \
    sc_u32x8 vkey, vaddr;                                                                \
    memcpy(&vkey, keys, 32);                                                             \
    memcpy(&vaddr, addr_his, 32);                                                        \
    sc_u32x8 step_m, k_mix;                                                              \
    sc_derive_m_x8_A3(vkey, vaddr, &step_m, &k_mix);                                     \
    st->cons = k_mix;                                                                    \
    sc_u32x8 acc_m = step_m * SC_IDX_OFF;                                                \
    for (uint32_t idx = 0; idx < (uint32_t)(SC_N); ++idx) {                              \
        st->M[idx] = sc_rot32_x8(acc_m, k_mix ^ sc_splat_x8(idx));                       \
        acc_m += step_m;                                                                 \
    }                                                                                    \
    st->M[SC_N] = st->M[1];                                                              \
    sc_u32x8 z = sc_splat_x8(0u);                                                        \
    for (int g = 1; g < (SC_W); ++g) {                                                   \
        st->M[SC_N + g] = z;                                                             \
    }                                                                                    \
}                                                                                        \
                                                                                         \
static inline void sc_init_x8_##SC_N(                                                    \
    sc_state_x8_##SC_N##_t *st, sc_cand_t cand,                                          \
    const uint32_t keys[8], const uint32_t addr_his[8]) {                                \
    sc_u32x8 vkey, vaddr;                                                                \
    memcpy(&vkey, keys, 32);                                                             \
    memcpy(&vaddr, addr_his, 32);                                                        \
    sc_u32x8 step_m, k_mix;                                                              \
    sc_derive_m_x8_A3(vkey, vaddr, &step_m, &k_mix);                                     \
    sc_u32x8 step_l = (cand == SC_C4_DEAD) ? sc_splat_x8(0u)                             \
                                           : sc_derive_l_x8_A3(vkey, vaddr);             \
    st->cand = cand;                                                                     \
    st->cons = k_mix;                                                                    \
    st->step_l = step_l;                                                                 \
    st->wl = step_l * SC_IDX_OFF;                                                        \
    st->r_idx = 0u;                                                                      \
    sc_u32x8 acc_m = step_m * SC_IDX_OFF;                                                \
    for (uint32_t idx = 0; idx < (uint32_t)(SC_N); ++idx) {                              \
        st->M[idx] = sc_rot32_x8(acc_m, k_mix ^ sc_splat_x8(idx));                       \
        acc_m += step_m;                                                                 \
    }                                                                                    \
    st->M[SC_N] = st->M[1];                                                              \
    sc_u32x8 z = sc_splat_x8(0u);                                                        \
    for (int g = 1; g < (SC_W); ++g) {                                                   \
        st->M[SC_N + g] = z;                                                             \
    }                                                                                    \
    if (cand == SC_C0_SWAP || cand == SC_C1_READONLY) {                                  \
        sc_u32x8 acc_l = step_l * SC_IDX_OFF;                                            \
        for (uint32_t idx = 0; idx < (uint32_t)(SC_N); ++idx) {                          \
            sc_u32x8 lv = sc_rot32_x8(acc_l, k_mix ^ sc_splat_x8(idx));                  \
            memcpy(&st->L[idx * 8u], &lv, 32);                                           \
            acc_l += step_l;                                                             \
        }                                                                                \
    } else if (cand == SC_C3_RING4) {                                                    \
        sc_u32x8 acc_l = step_l * SC_IDX_OFF;                                            \
        for (uint32_t idx = 0; idx < 4u; ++idx) {                                        \
            st->r[idx] = sc_rot32_x8(acc_l, k_mix ^ sc_splat_x8(idx));                   \
            acc_l += step_l;                                                             \
        }                                                                                \
    } else if (cand == SC_C5_WEYL128 || cand == SC_C6_WEYL256) {                         \
        int limbs = (cand == SC_C5_WEYL128) ? 4 : 8;                                     \
        st->sc[0] = step_l;                                                              \
        st->wc[0] = step_l * SC_IDX_OFF;                                                 \
        for (int j = 1; j < limbs; ++j) {                                                \
            uint32_t ju = (uint32_t)j;                                                   \
            st->sc[j] = sc_fmix32_x8(step_l ^ (k_mix + sc_splat_x8(ju * 0x9e3779b9u)));  \
            st->wc[j] = sc_fmix32_x8(k_mix  ^ (step_l + sc_splat_x8(ju * 0x85ebca6bu))); \
        }                                                                                \
        for (int j = limbs; j < 8; ++j) {                                                \
            st->sc[j] = z;                                                               \
            st->wc[j] = z;                                                               \
        }                                                                                \
    }                                                                                    \
}                                                                                        \
                                                                                         \
static inline void sc_full_cycle_x8_impl_##SC_N(                                         \
    sc_state_x8_##SC_N##_t * restrict st, sc_cand_t cand, uint32_t * restrict out) {     \
    const uint32_t MASK = (uint32_t)((SC_N) - 1u);                                       \
    const sc_u32x8 vmask = sc_splat_x8(MASK);                                            \
    const sc_u32x8 lane_off = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u};                          \
    (void)lane_off;                                                                      \
    sc_u32x8 * restrict M = st->M;                                                       \
    uint32_t * restrict L = st->L;                                                       \
    sc_u32x8 cons = st->cons;                                                            \
    sc_u32x8 s = cons << 1;                                                              \
    sc_u32x8 d_cur = sc_splat_x8(0u);                                                    \
    sc_u32x8 d_next = (sc_rot32_x8(cons, sc_splat_x8(15u)) ^ 0x55u) & vmask;             \
    sc_u32x8 o = M[(SC_N) - 1] ^ (M[SC_N] << 1);                                         \
    sc_u32x8 o_termW = sc_splat_x8(0u);                                                  \
    sc_u32x8 c_prev = cons;                                                              \
    sc_u32x8 wl = st->wl;                                                                \
    if (cand == SC_C5_WEYL128) {                                                         \
        wl = sc_weyl128_fold_x8(st->wc);                                                 \
    } else if (cand == SC_C6_WEYL256) {                                                  \
        wl = sc_weyl256_fold_x8(st->wc);                                                 \
    }                                                                                    \
    const sc_u32x8 step_l = st->step_l;                                                  \
    sc_u32x8 r0 = st->r[0], r1 = st->r[1], r2 = st->r[2], r3 = st->r[3];                 \
    uint32_t r_idx = st->r_idx;                                                          \
    sc_u32x8 c_last = sc_splat_x8(0u);                                                   \
                                                                                         \
    for (uint32_t i = (uint32_t)((SC_N) - 1u); i >= 1u; --i) {                           \
        sc_u32x8 a = (d_cur ^ o) ^ s;                                                    \
        s = cons + a;                                                                    \
        sc_u32x8 b = s ^ (o + d_cur);                                                    \
        sc_u32x8 u = (a >> 13) ^ a;                                                      \
        sc_u32x8 c = sc_rot32_x8(u, b);                                                  \
        c ^= c >> 17u;                                                                   \
        memcpy(out, &c, 32);                                                             \
        out += 8;                                                                        \
        c_last = c;                                                                      \
                                                                                         \
        if (i >= 2u) {                                                                   \
            o = M[i - 1u] ^ ((o ^ o_termW) << 1);                                        \
            o_termW = M[i + (uint32_t)((SC_W) - 1)] << (SC_W);                           \
        }                                                                                \
                                                                                         \
        if (cand == SC_C0_SWAP) {                                                        \
            uint32_t dn[8], li_arr[8];                                                   \
            memcpy(dn, &d_next, 32);                                                     \
            uint32_t base_i = i * 8u;                                                    \
            for (uint32_t lane = 0; lane < 8u; ++lane) {                                 \
                uint32_t pi = base_i + lane;                                             \
                uint32_t pd = dn[lane] * 8u + lane;                                      \
                uint32_t tmp = L[pi];                                                    \
                uint32_t val = L[pd];                                                    \
                L[pi] = val;                                                             \
                L[pd] = tmp;                                                             \
                li_arr[lane] = val;                                                      \
            }                                                                            \
            sc_u32x8 li;                                                                 \
            memcpy(&li, li_arr, 32);                                                     \
            M[i + (uint32_t)(SC_W)] += li;                                               \
        } else if (cand == SC_C1_READONLY) {                                             \
            sc_u32x8 li;                                                                 \
            sc_u32x8 vidx = (d_next << 3) + lane_off;                                    \
            __m256i idx_i;                                                               \
            memcpy(&idx_i, &vidx, 32);                                                   \
            __m256i g = _mm256_i32gather_epi32((const int *)L, idx_i, 4);                \
            memcpy(&li, &g, 32);                                                         \
            M[i + (uint32_t)(SC_W)] += li;                                               \
        } else if (cand == SC_C2_WEYL || cand == SC_C5_WEYL128 || cand == SC_C6_WEYL256) { \
            wl += step_l;                                                                \
            sc_u32x8 li = sc_rot32_x8(wl ^ c_prev, cons ^ sc_splat_x8(i));               \
            M[i + (uint32_t)(SC_W)] += li;                                               \
            c_prev = c;                                                                  \
        } else if (cand == SC_C3_RING4) {                                                \
            sc_u32x8 li;                                                                 \
            uint32_t t = r_idx & 3u;                                                     \
            sc_u32x8 r7 = sc_splat_x8(7u);                                               \
            if (t == 0u)      { r0 = sc_rot32_x8(r0 + r1, r7) ^ c_prev; li = r0; }       \
            else if (t == 1u) { r1 = sc_rot32_x8(r1 + r2, r7) ^ c_prev; li = r1; }       \
            else if (t == 2u) { r2 = sc_rot32_x8(r2 + r3, r7) ^ c_prev; li = r2; }       \
            else              { r3 = sc_rot32_x8(r3 + r0, r7) ^ c_prev; li = r3; }       \
            r_idx++;                                                                     \
            M[i + (uint32_t)(SC_W)] += li;                                               \
            c_prev = c;                                                                  \
        }                                                                                \
                                                                                         \
        d_cur = d_next;                                                                  \
        d_next = c & vmask;                                                              \
    }                                                                                    \
                                                                                         \
    sc_u32x8 l0_term = sc_splat_x8(0u);                                                  \
    if (cand == SC_C0_SWAP || cand == SC_C1_READONLY) {                                  \
        memcpy(&l0_term, &L[0], 32);                                                     \
    } else if (cand == SC_C2_WEYL) {                                                     \
        wl += step_l;                                                                    \
        l0_term = wl;                                                                    \
    } else if (cand == SC_C5_WEYL128) {                                                  \
        wl += step_l;                                                                    \
        l0_term = wl;                                                                    \
        sc_weyl_step_x8(st->wc, st->sc, 4);                                              \
    } else if (cand == SC_C6_WEYL256) {                                                  \
        wl += step_l;                                                                    \
        l0_term = wl;                                                                    \
        sc_weyl_step_x8(st->wc, st->sc, 8);                                              \
    } else if (cand == SC_C3_RING4) {                                                    \
        l0_term = r0;                                                                    \
    }                                                                                    \
                                                                                         \
    M[0] += M[SC_N] - M[1];                                                              \
    sc_u32x8 z = sc_splat_x8(0u);                                                        \
    for (int g = 1; g < (SC_W); ++g) {                                                   \
        M[g] += M[SC_N + g];                                                             \
        M[SC_N + g] = z;                                                                 \
    }                                                                                    \
    M[SC_W] += l0_term;                                                                  \
    M[SC_N] = M[1];                                                                      \
                                                                                         \
    st->cons = cons ^ (c_last + s + l0_term);                                            \
    st->wl = wl;                                                                         \
    st->r[0] = r0; st->r[1] = r1; st->r[2] = r2; st->r[3] = r3;                          \
    st->r_idx = r_idx;                                                                   \
}                                                                                        \
                                                                                         \
static void sc_full_cycle_x8_##SC_N(                                                     \
    sc_state_x8_##SC_N##_t * restrict st, uint32_t * restrict out) {                     \
    switch (st->cand) {                                                                  \
        case SC_C0_SWAP:     sc_full_cycle_x8_impl_##SC_N(st, SC_C0_SWAP, out);     break; \
        case SC_C1_READONLY: sc_full_cycle_x8_impl_##SC_N(st, SC_C1_READONLY, out); break; \
        case SC_C2_WEYL:     sc_full_cycle_x8_impl_##SC_N(st, SC_C2_WEYL, out);     break; \
        case SC_C3_RING4:    sc_full_cycle_x8_impl_##SC_N(st, SC_C3_RING4, out);    break; \
        case SC_C4_DEAD:     sc_full_cycle_x8_impl_##SC_N(st, SC_C4_DEAD, out);     break; \
        case SC_C5_WEYL128:  sc_full_cycle_x8_impl_##SC_N(st, SC_C5_WEYL128, out);  break; \
        case SC_C6_WEYL256:  sc_full_cycle_x8_impl_##SC_N(st, SC_C6_WEYL256, out);  break; \
    }                                                                                    \
}                                                                                        \
                                                                                         \
static inline void sc_tail_cycle_x8_##SC_N(                                              \
    const sc_state_x8_##SC_N##_t * restrict st, size_t rem, uint32_t * restrict out) {   \
    const uint32_t MASK = (uint32_t)((SC_N) - 1u);                                       \
    const sc_u32x8 vmask = sc_splat_x8(MASK);                                            \
    const sc_u32x8 * restrict M = st->M;                                                 \
    sc_u32x8 cons = st->cons;                                                            \
    sc_u32x8 s = cons << 1;                                                              \
    sc_u32x8 d_cur = sc_splat_x8(0u);                                                    \
    sc_u32x8 d_next = (sc_rot32_x8(cons, sc_splat_x8(15u)) ^ 0x55u) & vmask;             \
    sc_u32x8 o = M[(SC_N) - 1] ^ (M[SC_N] << 1);                                         \
    sc_u32x8 o_termW = sc_splat_x8(0u);                                                  \
    uint32_t i = (uint32_t)((SC_N) - 1u);                                                \
    for (size_t k = 0; k < rem; ++k, --i) {                                              \
        sc_u32x8 a = (d_cur ^ o) ^ s;                                                    \
        s = cons + a;                                                                    \
        sc_u32x8 b = s ^ (o + d_cur);                                                    \
        sc_u32x8 u = (a >> 13) ^ a;                                                      \
        sc_u32x8 c = sc_rot32_x8(u, b);                                                  \
        c ^= c >> 17u;                                                                   \
        memcpy(out, &c, 32);                                                             \
        out += 8;                                                                        \
        if (k + 1u < rem) {                                                              \
            o = M[i - 1u] ^ ((o ^ o_termW) << 1);                                        \
            o_termW = M[i + (uint32_t)((SC_W) - 1)] << (SC_W);                           \
            d_cur = d_next;                                                              \
            d_next = c & vmask;                                                          \
        }                                                                                \
    }                                                                                    \
}                                                                                        \
                                                                                         \
static void sc_orbit_x8_buf_##SC_N(                                                      \
    sc_cand_t cand, const uint32_t keys[8], const uint32_t addr_his[8],                  \
    size_t count, uint32_t *out_interleaved) {                                           \
    if (count == 0u) return;                                                             \
    const size_t max_single = (size_t)((SC_N) - 1);                                      \
    sc_state_x8_##SC_N##_t st;                                                           \
    if (count <= max_single) {                                                           \
        sc_init_single_x8_##SC_N(&st, keys, addr_his);                                   \
        sc_tail_cycle_x8_##SC_N(&st, count, out_interleaved);                            \
        return;                                                                          \
    }                                                                                    \
    sc_init_x8_##SC_N(&st, cand, keys, addr_his);                                        \
    uint32_t *cursor = out_interleaved;                                                  \
    while (count > max_single) {                                                         \
        sc_full_cycle_x8_##SC_N(&st, cursor);                                            \
        cursor += max_single * 8u;                                                       \
        count -= max_single;                                                             \
    }                                                                                    \
    if (count > 0u) {                                                                    \
        sc_tail_cycle_x8_##SC_N(&st, count, cursor);                                     \
    }                                                                                    \
}

DEFINE_STAGE_C_N(256, 7)
DEFINE_STAGE_C_N(64,  7)
DEFINE_STAGE_C_N(32,  7)
DEFINE_STAGE_C_N(16,  7)
DEFINE_STAGE_C_N(8,   7)
DEFINE_STAGE_C_N(4,   3)

#endif // STAGE_C_KERNELS_H
