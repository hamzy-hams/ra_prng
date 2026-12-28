/* SPDX-License-Identifier: Apache-2.0
 *
 * RA4x32 (v1.0.0-rc) — Bit-Exact CUDA / HIP Device & Host Header
 * 24 B state (6 x uint32_t) -> uint4 (16 B/step), 100% 0-MUL & 0-u64 core.
 * Reproduces family/ra_simt/KAT.hex bit-for-bit across Host CPU, CUDA/HIP, and WebGPU WGSL.
 */

#ifndef RA4X32_CUH
#define RA4X32_CUH

#include <stdint.h>

#if defined(__CUDACC__) || defined(__HIPCC__)
#define RA4X32_HD __host__ __device__ __forceinline__
#else
#define RA4X32_HD static inline
#endif

typedef struct {
    uint32_t w0, w1, a, b, c, d;
} ra4x32_dev_t;

RA4X32_HD uint32_t ra4x32_dev_shl_add32(uint32_t x, uint32_t y, unsigned int k) {
    return x + (y << k);
}

RA4X32_HD uint32_t ra4x32_dev_fshl32(uint32_t hi, uint32_t lo, unsigned int s) {
#if defined(__CUDA_ARCH__)
    return __funnelshift_l(lo, hi, s);
#else
    return (hi << s) | (lo >> (32u - s));
#endif
}

RA4X32_HD uint32_t ra4x32_dev_rotl32(uint32_t x, unsigned int s) {
    return ra4x32_dev_fshl32(x, x, s);
}

RA4X32_HD uint32_t ra4x32_dev_chi(uint32_t a, uint32_t b, uint32_t c) {
    return a ^ ((~b) & c);
}

RA4X32_HD ra4x32_dev_t ra4x32_dev_seed_2d(uint32_t key, uint32_t addr) {
    uint32_t u = key + 0x9E3779B9u;
    uint32_t v = addr + 0x85EBCA6Bu;
    {
        uint32_t s = ra4x32_dev_shl_add32(v, v, 7u);
        u = u + ra4x32_dev_chi(s, v ^ 0xC2B2AE35u, ra4x32_dev_shl_add32(v, s, 3u));
        u = ra4x32_dev_shl_add32(u, u, 5u);
        u ^= (u >> 15u);
    }
    {
        uint32_t s = ra4x32_dev_shl_add32(u, u, 11u);
        v = v + ra4x32_dev_chi(s, u ^ 0x27D4EB2Fu, ra4x32_dev_shl_add32(u, s, 3u));
        v = ra4x32_dev_shl_add32(v, v, 9u);
        v ^= (v >> 16u);
    }
    {
        uint32_t s = ra4x32_dev_shl_add32(v, v, 9u);
        u = u + ra4x32_dev_chi(s, v ^ 0x5C85D78Cu, ra4x32_dev_shl_add32(v, s, 3u));
        u = ra4x32_dev_shl_add32(u, u, 7u);
        u ^= (u >> 14u);
    }
    {
        uint32_t s = ra4x32_dev_shl_add32(u, u, 13u);
        v = v + ra4x32_dev_chi(s, u ^ 0xA23F2144u, ra4x32_dev_shl_add32(u, s, 3u));
        v = ra4x32_dev_shl_add32(v, v, 6u);
        v ^= (v >> 15u);
    }
    {
        uint32_t s = ra4x32_dev_shl_add32(v, v, 11u);
        u = u + ra4x32_dev_chi(s, v ^ 0x6A09E667u, ra4x32_dev_shl_add32(v, s, 3u));
        u = ra4x32_dev_shl_add32(u, u, 5u);
        u ^= (u >> 16u);
    }
    ra4x32_dev_t st;
    st.w0 = u;
    st.w1 = v;
    st.a = ra4x32_dev_shl_add32(u ^ (v >> 15u), v, 7u) + 0x85EBCA6Bu;
    st.b = ra4x32_dev_shl_add32(v ^ (u >> 17u), u, 9u) + 0xC2B2AE35u;
    st.c = ra4x32_dev_chi(ra4x32_dev_shl_add32(st.a, st.b, 13u) ^ (u >> 9u), u, (v >> 7u) ^ 0x6A09E667u);
    st.d = ra4x32_dev_chi(ra4x32_dev_shl_add32(st.b, st.a, 11u) ^ (v >> 9u), v, (u >> 7u) ^ 0xBB67AE85u);
    return st;
}

RA4X32_HD void ra4x32_dev_step4(ra4x32_dev_t *st, uint32_t out[4]) {
    uint32_t w0 = st->w0, w1 = st->w1;
    uint32_t a = st->a, b = st->b, c = st->c, d = st->d;
    uint32_t x0 = a + ra4x32_dev_rotl32(c, 13u);
    uint32_t x2 = c ^ ra4x32_dev_rotl32(x0, 7u);
    uint32_t x1 = b + ra4x32_dev_rotl32(d, 17u);
    uint32_t x3 = d ^ ra4x32_dev_rotl32(x1, 11u);
    uint32_t u0 = x0 + x1;
    uint32_t u2 = x2 + x3;
    uint32_t u1 = x1 ^ ra4x32_dev_rotl32(u0, 9u);
    uint32_t u3 = x3 ^ ra4x32_dev_rotl32(u2, 15u);
    uint32_t v0 = u0 + u3 + w0;
    uint32_t v2 = u2 + u1 + w1;
    uint32_t v3 = ra4x32_dev_chi(u3, ra4x32_dev_rotl32(v0, 13u), ra4x32_dev_fshl32(v2, v0, 5u));
    uint32_t v1 = ra4x32_dev_chi(u1, ra4x32_dev_rotl32(v2, 17u), ra4x32_dev_fshl32(v0, v2, 7u));
    out[0] = v0 ^ (v0 >> 15u);
    out[1] = v1 ^ (v1 >> 15u);
    out[2] = v2 ^ (v2 >> 15u);
    out[3] = v3 ^ (v3 >> 15u);

    uint32_t w0n = w0 + 0x9E3779B9u;
#if defined(__CUDA_ARCH__)
    uint32_t w1n;
    asm("add.cc.u32 %0, %2, %3;\n\t"
        "addc.u32   %1, %4, %5;"
        : "=r"(w0n), "=r"(w1n)
        : "r"(w0), "r"(0x9E3779B9u), "r"(w1), "r"(0x7F4A7C15u));
    st->w0 = w0n;
    st->w1 = w1n;
#else
    uint32_t cry = (w0n < w0) ? 1u : 0u;
    st->w0 = w0n;
    st->w1 = w1 + 0x7F4A7C15u + cry;
#endif
    st->a = b + w0;
    st->b = c + ra4x32_dev_fshl32(w1, b, 13u);
    st->c = d + ra4x32_dev_chi(w0, b, c);
    st->d = ra4x32_dev_rotl32(a, 7u) + ra4x32_dev_chi(d, c, b);
}

#endif /* RA4X32_CUH */
