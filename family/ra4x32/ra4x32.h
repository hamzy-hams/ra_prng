/* SPDX-License-Identifier: Apache-2.0
 *
 * RA4x32 (v1.0.1) — Portable 4x32-bit 2D Random-Access PRNG
 * Standalone Zero-Dependency C99 Reference Header.
 *
 * Target: Universal Cross-Platform GPU (CUDA/ROCm), WebGPU (WGSL), & CPU SIMD (100% 0-MUL, 0-u64).
 * State:  24 B (6 x uint32_t: 64-bit split-carry Weyl [w0, w1] + 128-bit core [a, b, c, d]).
 * Output: 16 B (4 x uint32_t / uint4) per step; bit-exact across CPU, CUDA, and WebGPU WGSL.
 */

#ifndef RA4X32_H
#define RA4X32_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RA4X32_VERSION_STR "1.0.1"
#define RA4X32_WEYL_S0     0x9E3779B9u
#define RA4X32_WEYL_S1     0x7F4A7C15u

typedef struct {
    uint32_t st[6];
    uint32_t buf[4];
    uint32_t idx;
} ra4x32_t;

/* ---- Pure 32-bit 0-MUL 0-u64 Primitives ---- */

static inline uint32_t ra4x32_shl_add32(uint32_t x, uint32_t y, unsigned int k) {
    return x + (y << k);
}

static inline uint32_t ra4x32_fshl32(uint32_t hi, uint32_t lo, unsigned int s) {
    return (hi << s) | (lo >> (32u - s));
}

static inline uint32_t ra4x32_rotl32(uint32_t x, unsigned int s) {
    return ra4x32_fshl32(x, x, s);
}

static inline uint32_t ra4x32_chi(uint32_t a, uint32_t b, uint32_t c) {
    return a ^ ((~b) & c);
}

static inline uint32_t ra4x32_add_carry32(uint32_t w0, uint32_t s0, uint32_t w0n) {
    return (((w0 & s0) | ((w0 | s0) & (~w0n))) >> 31u);
}

/* ---- Bijective 2D Coordinate Initializer (5-round shift-add & bitwise-select, Z3 UNSAT) ---- */

static inline void ra4x32_inject_2d_uv(uint32_t key, uint32_t addr, uint32_t uv[2]) {
    uint32_t u = key + 0x9E3779B9u;
    uint32_t v = addr + 0x85EBCA6Bu;
    {
        uint32_t s = ra4x32_shl_add32(v, v, 7u);
        uint32_t vm = ra4x32_chi(s, v ^ 0xC2B2AE35u, ra4x32_shl_add32(v, s, 3u));
        u = u + vm;
        u = ra4x32_shl_add32(u, u, 5u);
        u ^= (u >> 15u);
    }
    {
        uint32_t s = ra4x32_shl_add32(u, u, 11u);
        uint32_t um = ra4x32_chi(s, u ^ 0x27D4EB2Fu, ra4x32_shl_add32(u, s, 3u));
        v = v + um;
        v = ra4x32_shl_add32(v, v, 9u);
        v ^= (v >> 16u);
    }
    {
        uint32_t s = ra4x32_shl_add32(v, v, 9u);
        uint32_t vm = ra4x32_chi(s, v ^ 0x5C85D78Cu, ra4x32_shl_add32(v, s, 3u));
        u = u + vm;
        u = ra4x32_shl_add32(u, u, 7u);
        u ^= (u >> 14u);
    }
    {
        uint32_t s = ra4x32_shl_add32(u, u, 13u);
        uint32_t um = ra4x32_chi(s, u ^ 0xA23F2144u, ra4x32_shl_add32(u, s, 3u));
        v = v + um;
        v = ra4x32_shl_add32(v, v, 6u);
        v ^= (v >> 15u);
    }
    {
        uint32_t s = ra4x32_shl_add32(v, v, 11u);
        uint32_t vm = ra4x32_chi(s, v ^ 0x6A09E667u, ra4x32_shl_add32(v, s, 3u));
        u = u + vm;
        u = ra4x32_shl_add32(u, u, 5u);
        u ^= (u >> 16u);
    }
    uv[0] = u;
    uv[1] = v;
}

/* ---- Register-Resident 24-Byte State Seed & 16-Byte Step ---- */

static inline void ra4x32_seed_2d(uint32_t st[6], uint32_t key, uint32_t addr) {
    uint32_t uv[2];
    uint32_t u, v, a, b, c, d;
    ra4x32_inject_2d_uv(key, addr, uv);
    u = uv[0];
    v = uv[1];
    a = ra4x32_shl_add32(u ^ (v >> 15u), v, 7u) + 0x85EBCA6Bu;
    b = ra4x32_shl_add32(v ^ (u >> 17u), u, 9u) + 0xC2B2AE35u;
    c = ra4x32_chi(ra4x32_shl_add32(a, b, 13u) ^ (u >> 9u), u, (v >> 7u) ^ 0x6A09E667u);
    d = ra4x32_chi(ra4x32_shl_add32(b, a, 11u) ^ (v >> 9u), v, (u >> 7u) ^ 0xBB67AE85u);
    st[0] = u;
    st[1] = v;
    st[2] = a;
    st[3] = b;
    st[4] = c;
    st[5] = d;
}

static inline void ra4x32_step4(uint32_t st[6], uint32_t out[4]) {
    uint32_t w0 = st[0], w1 = st[1];
    uint32_t a = st[2], b = st[3], c = st[4], d = st[5];
    uint32_t x0 = a + ra4x32_rotl32(c, 13u);
    uint32_t x2 = c ^ ra4x32_rotl32(x0, 7u);
    uint32_t x1 = b + ra4x32_rotl32(d, 17u);
    uint32_t x3 = d ^ ra4x32_rotl32(x1, 11u);

    /* Update a..d before the mixer so their live ranges end early. */
    st[5] = ra4x32_rotl32(a, 7u) + ra4x32_chi(d, c, b);
    st[4] = d + ra4x32_chi(w0, b, c);
    st[3] = c + ra4x32_fshl32(w1, b, 13u);
    st[2] = b + w0;

    uint32_t u2 = x2 + x3;
    uint32_t u0 = x0 + x1;
    uint32_t u1 = x1 ^ ra4x32_rotl32(u0, 9u);
    uint32_t u3 = x3 ^ ra4x32_rotl32(u2, 15u);
    uint32_t v2 = u2 + u1 + w1;
    uint32_t v0 = u0 + u3 + w0;
    uint32_t w0n = w0 + RA4X32_WEYL_S0;
    uint32_t cry = ra4x32_add_carry32(w0, RA4X32_WEYL_S0, w0n);
    st[0] = w0n;
    st[1] = w1 + RA4X32_WEYL_S1 + cry;

    uint32_t v3 = ra4x32_chi(u3, ra4x32_rotl32(v0, 13u), ra4x32_fshl32(v2, v0, 5u));
    uint32_t v1 = ra4x32_chi(u1, ra4x32_rotl32(v2, 17u), ra4x32_fshl32(v0, v2, 7u));
    out[0] = v0 ^ (v0 >> 15u);
    out[1] = v1 ^ (v1 >> 15u);
    out[2] = v2 ^ (v2 >> 15u);
    out[3] = v3 ^ (v3 >> 15u);
}

static inline void ra4x32_eval_k4(uint32_t key, uint32_t addr, uint32_t out[4]) {
    uint32_t st[6];
    ra4x32_seed_2d(st, key, addr);
    ra4x32_step4(st, out);
}

static inline uint32_t ra4x32_eval_k1(uint32_t key, uint32_t addr) {
    uint32_t out[4];
    ra4x32_eval_k4(key, addr, out);
    return out[0];
}

/* ---- Buffered Stream Wrapper (C99 Host Convenience) ---- */

static inline void ra4x32_init_2d(ra4x32_t *p, uint32_t key, uint32_t addr) {
    ra4x32_seed_2d(p->st, key, addr);
    p->idx = 4u;
}

static inline uint32_t ra4x32_next_u32(ra4x32_t *p) {
    if (p->idx >= 4u) {
        ra4x32_step4(p->st, p->buf);
        p->idx = 0u;
    }
    return p->buf[p->idx++];
}

#ifndef RA4X32_PURE_32BIT
static inline void ra4x32_init_seed64(ra4x32_t *p, uint64_t seed) {
    uint32_t key = ((uint32_t)seed) ^ 0x12345678u;
    uint32_t addr = ((uint32_t)(seed >> 32)) ^ 0x00000001u;
    ra4x32_init_2d(p, key, addr);
}

static inline uint64_t ra4x32_next_u64(ra4x32_t *p) {
    uint64_t lo = (uint64_t)ra4x32_next_u32(p);
    uint64_t hi = (uint64_t)ra4x32_next_u32(p);
    return lo | (hi << 32);
}

static inline double ra4x32_next_double(ra4x32_t *p) {
    return (double)(ra4x32_next_u64(p) >> 11) * (1.0 / 9007199254740992.0);
}
#endif

static inline int ra4x32_self_test(void) {
    static const uint32_t expected_raw0[8] = {
        0xf2665e60u, 0xcc4d32c0u, 0x9a699e29u, 0x3bf9d2ceu,
        0xf9f81f19u, 0x03866d88u, 0x2a337722u, 0x6f50618cu
    };
    static const uint32_t expected_seed0[8] = {
        0x65903c0bu, 0xeeba7166u, 0x38e1ef3bu, 0x6f07b60au,
        0x61371999u, 0x18623ff9u, 0x6aa72855u, 0xf15cb879u
    };
    uint32_t st[6];
    uint32_t o0[4], o1[4];
    ra4x32_t gen;
    int i;

    ra4x32_seed_2d(st, 0u, 0u);
    ra4x32_step4(st, o0);
    ra4x32_step4(st, o1);
    for (i = 0; i < 4; ++i) {
        if (o0[i] != expected_raw0[i]) return i + 1;
        if (o1[i] != expected_raw0[i + 4]) return i + 5;
    }

    ra4x32_init_2d(&gen, 0x12345678u, 0x00000001u);
    for (i = 0; i < 8; ++i) {
        if (ra4x32_next_u32(&gen) != expected_seed0[i]) return i + 9;
    }
    if (ra4x32_eval_k1(0u, 0u) != expected_raw0[0]) return 17;
    return 0;
}

#ifdef __cplusplus
}
#endif

#endif /* RA4X32_H */
