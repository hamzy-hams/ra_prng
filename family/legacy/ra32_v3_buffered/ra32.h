/* SPDX-License-Identifier: Apache-2.0
 *
 * RA32 (C6_L2_R9) — Standalone Zero-Dependency C99 Reference Header (v0.9.0-rc)
 * 32-bit addressable 2D (key, addr_hi) permutation-stream PRNG.
 *
 * Provides:
 *   - ra32_t     : Canonical N=256 engine (255 words/cycle, 256-bit Cycle-Weyl)
 *   - ra32_n4_t  : Compact N=4 engine (3 words/cycle, register-sized M[1..3])
 *   - ra32_n1_t  : Ultra-compact N=1 scalar engine (1 word/cycle)
 *   - ra32_eval_k1 / ra32_singleblock : Zero-stack Stage-1 OTF helpers
 */

#ifndef RA32_H
#define RA32_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RA32_VERSION_STR "0.9.0-rc"

#define RA32_GUARD_L  0x38916df4u
#define RA32_GUARD_M  0x6c26fc92u
#define RA32_GUARD_L2 0x3eb13b90u
#define RA32_GUARD_M2 0x392456deu

static inline uint32_t ra32_rot32(uint32_t n, uint32_t r) {
    uint32_t s = r & 31u;
    return (n << s) | (n >> ((-s) & 31u));
}

static inline uint32_t ra32_rot32_c(uint32_t n, uint32_t c) {
    return (n << c) | (n >> (32u - c));
}

static inline uint32_t ra32_fmix32(uint32_t h) {
    h ^= h >> 16;
    h *= 0x85ebca6bu;
    h ^= h >> 13;
    h *= 0xc2b2ae35u;
    h ^= h >> 16;
    return h;
}

static inline void ra32_derive_m_A3(
    uint32_t key, uint32_t addr_hi, uint32_t *step_m_out, uint32_t *k_mix_out) {
    uint32_t p_addr = 0x9e3779b1u * addr_hi;
    uint32_t u_m    = 0x06a0dd9bu * key + p_addr;
    uint32_t v_m    = p_addr ^ ra32_rot32_c(key, 17u);
    uint32_t km_k   = ra32_fmix32(RA32_GUARD_M  ^ u_m);
    uint32_t km_p   = ra32_fmix32(RA32_GUARD_M2 ^ v_m);
    *k_mix_out  = km_k ^ ra32_rot32_c(km_p, 13u);
    *step_m_out = (0x06a0dd9bu * (km_k + km_p)) | 1u;
}

static inline uint32_t ra32_derive_l_A3(uint32_t key, uint32_t addr_hi) {
    uint32_t p_addr = 0x85ebca77u * addr_hi;
    uint32_t u_l    = 0x9e3779b7u * key + p_addr;
    uint32_t v_l    = p_addr ^ ra32_rot32_c(key, 15u);
    uint32_t kl_k   = ra32_fmix32(RA32_GUARD_L  ^ u_l);
    uint32_t kl_p   = ra32_fmix32(RA32_GUARD_L2 ^ v_l);
    return (0x9e3779b7u * (kl_k + kl_p)) | 1u;
}

static inline uint32_t ra32_scrambler_r9(uint32_t a, uint32_t b) {
    uint32_t u = a ^ (a >> 13);
    uint32_t c = ra32_rot32_c(u, 11u) ^ b;
    return c ^ (c >> 17);
}

static inline void ra32_weyl_init_c6(
    uint32_t wc[8], uint32_t sc[8], uint32_t step_l, uint32_t k_mix) {
    sc[0] = step_l;
    wc[0] = step_l;
    for (uint32_t j = 1u; j < 8u; ++j) {
        sc[j] = ra32_fmix32(step_l ^ (k_mix  + j * 0x9e3779b9u));
        wc[j] = ra32_fmix32(k_mix  ^ (step_l + j * 0x85ebca6bu));
    }
}

static inline uint32_t ra32_weyl_fold_c6(const uint32_t wc[8]) {
    uint32_t f = wc[0]
               ^ ra32_rot32_c(wc[1],  5u)
               ^ ra32_rot32_c(wc[2], 11u)
               ^ ra32_rot32_c(wc[3], 17u);
    f ^= ra32_rot32_c(wc[4], 23u)
       ^ ra32_rot32_c(wc[5],  3u)
       ^ ra32_rot32_c(wc[6], 15u)
       ^ ra32_rot32_c(wc[7], 29u);
    return f;
}

static inline void ra32_weyl_step_c6(uint32_t wc[8], const uint32_t sc[8]) {
    uint64_t carry = 0ULL;
    for (int j = 0; j < 8; ++j) {
        uint64_t sum = (uint64_t)wc[j] + (uint64_t)sc[j] + carry;
        wc[j] = (uint32_t)sum;
        carry = sum >> 32;
    }
}

/* Zero-stack Stage-1 K=1 single draw for canonical N=256. */
static inline uint32_t ra32_eval_k1(uint32_t key, uint32_t addr_hi) {
    uint32_t step_m, k_mix;
    ra32_derive_m_A3(key, addr_hi, &step_m, &k_mix);
    uint32_t acc = step_m << 8;
    uint32_t m0  = ra32_rot32(acc, k_mix ^ 255u);
    uint32_t a0  = m0 ^ (k_mix << 1);
    uint32_t s1  = k_mix + a0;
    return ra32_scrambler_r9(a0, s1 ^ m0);
}

/* Zero-stack Stage-1 block generation (1 <= count <= 255) for canonical N=256. */
static inline void ra32_singleblock(
    uint32_t key, uint32_t addr_hi, size_t count, uint32_t *out) {
    if (count == 0u) return;
    if (count > 255u) count = 255u;
    uint32_t step_m, k_mix;
    ra32_derive_m_A3(key, addr_hi, &step_m, &k_mix);
    uint32_t acc = step_m << 8;
    uint32_t s   = k_mix << 1;
    uint32_t i   = 255u;
    for (size_t k = 0; k < count; ++k) {
        uint32_t m = ra32_rot32(acc, k_mix ^ i);
        acc -= step_m;
        --i;
        uint32_t a = m ^ s;
        s = k_mix + a;
        out[k] = ra32_scrambler_r9(a, s ^ m);
    }
}

/* ============================================================================
 * Canonical N=256 Stateful OTF Engine (ra32_t)
 * ============================================================================ */

typedef struct {
    uint32_t key;
    uint32_t addr_hi;
    uint32_t step_m;
    uint32_t k_mix;
    uint32_t step_l;
    uint32_t cons;
    uint32_t s;
    uint32_t acc_m;
    uint32_t i_cur;
    uint32_t stage; /* 0 = Stage-1 OTF (words 0..254), 1 = Stage-2 steady cycles */
    uint32_t buf_pos;
    uint32_t wc[8];
    uint32_t sc[8];
    uint32_t M[256];
    uint32_t buf[255];
} ra32_t;

static inline void ra32_init(ra32_t *st, uint32_t key, uint32_t addr_hi) {
    uint32_t step_m, k_mix;
    ra32_derive_m_A3(key, addr_hi, &step_m, &k_mix);
    st->key     = key;
    st->addr_hi = addr_hi;
    st->step_m  = step_m;
    st->k_mix   = k_mix;
    st->cons    = k_mix;
    st->s       = k_mix << 1;
    st->acc_m   = step_m << 8;
    st->i_cur   = 255u;
    st->stage   = 0u;
    st->buf_pos = 255u;
}

static inline void ra32_init_seed64(ra32_t *st, uint64_t seed) {
    uint32_t key  = ((uint32_t)seed) ^ 0x12345678u;
    uint32_t addr = ((uint32_t)(seed >> 32)) ^ 0x00000001u;
    ra32_init(st, key, addr);
}

static inline void ra32_refill_steady(ra32_t *st) {
    uint32_t cons   = st->cons;
    uint32_t s      = cons << 1;
    uint32_t step_l = st->step_l;
    uint32_t wl     = ra32_weyl_fold_c6(st->wc);
    uint32_t c_prev = cons;
    size_t idx      = 0u;
    for (uint32_t i = 255u; i >= 1u; --i) {
        uint32_t m = st->M[i];
        uint32_t a = m ^ s;
        s = cons + a;
        uint32_t c = ra32_scrambler_r9(a, s ^ m);
        wl += step_l;
        st->M[i] = m + ra32_rot32_c(wl ^ c_prev, 13u);
        c_prev = c;
        st->buf[idx++] = c;
    }
    uint32_t l0_term = wl + step_l;
    ra32_weyl_step_c6(st->wc, st->sc);
    st->cons    = cons ^ (c_prev + s + l0_term);
    st->buf_pos = 0u;
}

static inline void ra32_promote_stage2(ra32_t *st) {
    uint32_t step_l = ra32_derive_l_A3(st->key, st->addr_hi);
    st->step_l = step_l;
    ra32_weyl_init_c6(st->wc, st->sc, step_l, st->k_mix);

    uint32_t acc    = st->step_m << 8;
    uint32_t k_mix  = st->k_mix;
    uint32_t s      = k_mix << 1;
    uint32_t wl     = ra32_weyl_fold_c6(st->wc);
    uint32_t c_prev = k_mix;
    for (uint32_t i = 255u; i >= 1u; --i) {
        uint32_t m = ra32_rot32(acc, k_mix ^ i);
        acc -= st->step_m;
        uint32_t a = m ^ s;
        s = k_mix + a;
        uint32_t c = ra32_scrambler_r9(a, s ^ m);
        wl += step_l;
        st->M[i] = m + ra32_rot32_c(wl ^ c_prev, 13u);
        c_prev = c;
    }
    uint32_t l0_term = wl + step_l;
    ra32_weyl_step_c6(st->wc, st->sc);
    st->cons  = k_mix ^ (c_prev + s + l0_term);
    st->stage = 1u;
    ra32_refill_steady(st);
}

static inline uint32_t ra32_next_u32(ra32_t *st) {
    if (st->stage != 0u) {
        if (st->buf_pos >= 255u) {
            ra32_refill_steady(st);
        }
        return st->buf[st->buf_pos++];
    }
    if (st->i_cur > 0u) {
        uint32_t i = st->i_cur--;
        uint32_t m = ra32_rot32(st->acc_m, st->k_mix ^ i);
        st->acc_m -= st->step_m;
        uint32_t a = m ^ st->s;
        st->s = st->k_mix + a;
        return ra32_scrambler_r9(a, st->s ^ m);
    }
    ra32_promote_stage2(st);
    return st->buf[st->buf_pos++];
}

static inline uint64_t ra32_next_u64(ra32_t *st) {
    uint64_t lo = (uint64_t)ra32_next_u32(st);
    uint64_t hi = (uint64_t)ra32_next_u32(st);
    return (hi << 32) | lo;
}

static inline double ra32_next_double(ra32_t *st) {
    return (double)(ra32_next_u64(st) >> 11) * (1.0 / 9007199254740992.0);
}

/* ============================================================================
 * Compact N=4 Stateful OTF Engine (ra32_n4_t)
 * ============================================================================ */

typedef struct {
    uint32_t key;
    uint32_t addr_hi;
    uint32_t step_m;
    uint32_t k_mix;
    uint32_t step_l;
    uint32_t cons;
    uint32_t s;
    uint32_t acc_m;
    uint32_t i_cur;
    uint32_t stage;
    uint32_t buf_pos;
    uint32_t wc[8];
    uint32_t sc[8];
    uint32_t M[4];
    uint32_t buf[3];
} ra32_n4_t;

static inline void ra32_n4_init(ra32_n4_t *st, uint32_t key, uint32_t addr_hi) {
    uint32_t step_m, k_mix;
    ra32_derive_m_A3(key, addr_hi, &step_m, &k_mix);
    st->key     = key;
    st->addr_hi = addr_hi;
    st->step_m  = step_m;
    st->k_mix   = k_mix;
    st->cons    = k_mix;
    st->s       = k_mix << 1;
    st->acc_m   = step_m << 2;
    st->i_cur   = 3u;
    st->stage   = 0u;
    st->buf_pos = 3u;
}

static inline void ra32_n4_step_cycle(ra32_n4_t *st, uint32_t *out3) {
    uint32_t cons   = st->cons;
    uint32_t s      = cons << 1;
    uint32_t step_l = st->step_l;
    uint32_t wl     = ra32_weyl_fold_c6(st->wc);
    uint32_t c_prev = cons;
    for (uint32_t i = 3u; i >= 1u; --i) {
        uint32_t m = st->M[i];
        uint32_t a = m ^ s;
        s = cons + a;
        uint32_t c = ra32_scrambler_r9(a, s ^ m);
        wl += step_l;
        st->M[i] = m + ra32_rot32_c(wl ^ c_prev, 13u);
        c_prev = c;
        if (out3) out3[3u - i] = c;
    }
    uint32_t l0_term = wl + step_l;
    ra32_weyl_step_c6(st->wc, st->sc);
    st->cons = cons ^ (c_prev + s + l0_term);
}

static inline uint32_t ra32_n4_next_u32(ra32_n4_t *st) {
    if (st->stage != 0u) {
        if (st->buf_pos >= 3u) {
            ra32_n4_step_cycle(st, st->buf);
            st->buf_pos = 0u;
        }
        return st->buf[st->buf_pos++];
    }
    if (st->i_cur > 0u) {
        uint32_t i = st->i_cur--;
        uint32_t m = ra32_rot32(st->acc_m, st->k_mix ^ i);
        st->acc_m -= st->step_m;
        uint32_t a = m ^ st->s;
        st->s = st->k_mix + a;
        return ra32_scrambler_r9(a, st->s ^ m);
    }
    st->step_l = ra32_derive_l_A3(st->key, st->addr_hi);
    ra32_weyl_init_c6(st->wc, st->sc, st->step_l, st->k_mix);
    uint32_t acc3 = st->step_m << 2;
    st->M[3] = ra32_rot32(acc3, st->k_mix ^ 3u);
    st->M[2] = ra32_rot32(acc3 - st->step_m, st->k_mix ^ 2u);
    st->M[1] = ra32_rot32(st->step_m << 1, st->k_mix ^ 1u);
    st->cons = st->k_mix;
    ra32_n4_step_cycle(st, NULL);
    st->stage = 1u;
    ra32_n4_step_cycle(st, st->buf);
    st->buf_pos = 1u;
    return st->buf[0];
}

/* ============================================================================
 * Ultra-Compact N=1 Scalar Engine (ra32_n1_t)
 * ============================================================================ */

typedef struct {
    uint32_t key;
    uint32_t addr_hi;
    uint32_t step_m;
    uint32_t k_mix;
    uint32_t step_l;
    uint32_t cons;
    uint32_t m0;
    uint32_t s;
    uint32_t cached;
    uint32_t stage; /* 0 = unstepped, 1 = 1 word emitted, 2 = steady */
    uint32_t wc[8];
    uint32_t sc[8];
} ra32_n1_t;

static inline void ra32_n1_init(ra32_n1_t *st, uint32_t key, uint32_t addr_hi) {
    uint32_t step_m, k_mix;
    ra32_derive_m_A3(key, addr_hi, &step_m, &k_mix);
    st->key     = key;
    st->addr_hi = addr_hi;
    st->step_m  = step_m;
    st->k_mix   = k_mix;
    st->cons    = k_mix;
    st->m0      = ra32_rot32(step_m, k_mix);
    st->stage   = 0u;
}

static inline uint32_t ra32_n1_next_u32(ra32_n1_t *st) {
    if (st->stage == 0u) {
        uint32_t a = st->m0 ^ (st->k_mix << 1);
        uint32_t s = st->k_mix + a;
        uint32_t c = ra32_scrambler_r9(a, s ^ st->m0);
        st->s      = s;
        st->cached = c;
        st->stage  = 1u;
        return c;
    }
    if (st->stage == 1u) {
        st->step_l = ra32_derive_l_A3(st->key, st->addr_hi);
        ra32_weyl_init_c6(st->wc, st->sc, st->step_l, st->k_mix);
        uint32_t wl0 = ra32_weyl_fold_c6(st->wc);
        uint32_t li0 = ra32_rot32_c((wl0 + st->step_l) ^ st->k_mix, 13u);
        uint32_t l00 = wl0 + (st->step_l << 1);
        ra32_weyl_step_c6(st->wc, st->sc);
        st->m0   += li0 + l00;
        st->cons  = st->k_mix ^ (st->cached + st->s + l00);
        st->stage = 2u;
    }
    uint32_t s  = st->cons << 1;
    uint32_t a  = st->m0 ^ s;
    s           = st->cons + a;
    uint32_t wl = ra32_weyl_fold_c6(st->wc);
    uint32_t c  = ra32_scrambler_r9(a, s ^ st->m0);
    uint32_t li = ra32_rot32_c((wl + st->step_l) ^ st->cons, 13u);
    uint32_t l0 = wl + (st->step_l << 1);
    ra32_weyl_step_c6(st->wc, st->sc);
    st->m0   += li + l0;
    st->cons ^= (c + s + l0);
    return c;
}

/* Golden KAT self-test (seed64 = 0, first 8 u32 outputs). Returns 0 on pass. */
static inline int ra32_self_test(void) {
    static const uint32_t expected[8] = {
        0x84ded402u, 0xbdde75d3u, 0x34720ad6u, 0xf60114b4u,
        0x58ca4432u, 0x35524961u, 0xabb22d65u, 0x272265d1u
    };
    ra32_t st;
    ra32_init_seed64(&st, 0ULL);
    for (int i = 0; i < 8; ++i) {
        if (ra32_next_u32(&st) != expected[i]) return i + 1;
    }
    return 0;
}

#ifdef __cplusplus
}
#endif

#endif /* RA32_H */
