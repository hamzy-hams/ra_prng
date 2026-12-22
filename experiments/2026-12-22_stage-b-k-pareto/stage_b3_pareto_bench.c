// stage_b3_pareto_bench.c
// Stage B3 — Single-Binary Audited K-Word Pareto & 5-Regime SOP Benchmark
// Task #153 (branch exp/v3-fundamental).
//
// Roster (18 generators, Scalar + AVX2 x8):
//   - RA Stage B1 XAG Winners: RA_C5_N{256,32,4,1}, RA_C6_N{256,32}
//   - Frozen Production Baseline: RA_V2_C0_N256 (linked read-only from src/ra_core/c/ra_core_engine.c)
//   - External Counter-Based {Full, R_min} + ChaCha20:
//       PHILOX_R{10,6}, CHACHA_R{20,8,4}, SQ32_CTR_R{4,3}, SQ64_CTR_R{5,4}
//   - Stateful 1D Ceilings: PCG32, XOSHIRO256SS
//
/*
 * Build (release):
 *   gcc -std=c11 -O3 -mavx2 -fno-tree-vectorize -Wall -Wextra -Werror
 *       -Wno-unused-function -Wno-unused-const-variable
 *       stage_b3_pareto_bench.c ../../src/ra_core/c/ra_core_engine.c
 *       -o stage_b3_pareto_bench
 */
//
// Usage:
//   ./stage_b3_pareto_bench verify
//   taskset -c 0 ./stage_b3_pareto_bench bench

#define _GNU_SOURCE

#include <asm/unistd.h>
#include <immintrin.h>
#include <linux/perf_event.h>
#include <stdalign.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>
#include <x86intrin.h>

#include "../../src/ra_core/c/ra_core.h"
#include "../../src/ra_core/c/ra_core_engine.h"
#include "stage_b1_xag_kernels.h"
#include "stage_b2_competitors.h"

// =========================================================================
// Timing & PMU Cycle Measurement (CLOCK_MONOTONIC + HW_CPU_CYCLES + RDTSCP)
// =========================================================================

typedef struct {
    int pmu_fd;
    bool has_pmu;
} pmu_ctx_t;

static void pmu_init(pmu_ctx_t *ctx) {
    struct perf_event_attr pe;
    memset(&pe, 0, sizeof(pe));
    pe.type = PERF_TYPE_HARDWARE;
    pe.size = sizeof(pe);
    pe.config = PERF_COUNT_HW_CPU_CYCLES;
    pe.disabled = 1;
    pe.exclude_kernel = 1;
    pe.exclude_hv = 1;
    int fd = (int)syscall(__NR_perf_event_open, &pe, 0, -1, -1, 0);
    ctx->pmu_fd = fd;
    ctx->has_pmu = (fd >= 0);
}

static void pmu_close(pmu_ctx_t *ctx) {
    if (ctx->has_pmu && ctx->pmu_fd >= 0) {
        close(ctx->pmu_fd);
    }
    ctx->pmu_fd = -1;
    ctx->has_pmu = false;
}

static inline double now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static inline uint64_t read_rdtscp(void) {
    unsigned int aux;
    return __rdtscp(&aux);
}

static int cmp_double(const void *a, const void *b) {
    double da = *(const double *)a;
    double db = *(const double *)b;
    return (da < db) ? -1 : (da > db);
}

// =========================================================================
// Stateful 1D Ceilings: PCG32 & xoshiro256** (Scalar + AVX2 x8)
// =========================================================================

typedef uint32_t b3_u32x8 __attribute__((vector_size(32)));
typedef uint64_t b3_u64x4 __attribute__((vector_size(32)));

static inline __attribute__((always_inline)) b3_u64x4 b3_mul64_avx2(b3_u64x4 a, b3_u64x4 b) {
    __m256i va = (__m256i)a;
    __m256i vb = (__m256i)b;
    __m256i lo = _mm256_mul_epu32(va, vb);
    __m256i a_hi = _mm256_srli_epi64(va, 32);
    __m256i b_hi = _mm256_srli_epi64(vb, 32);
    __m256i m1 = _mm256_mul_epu32(va, b_hi);
    __m256i m2 = _mm256_mul_epu32(a_hi, vb);
    __m256i hi = _mm256_slli_epi64(_mm256_add_epi64(m1, m2), 32);
    return (b3_u64x4)_mm256_add_epi64(lo, hi);
}

static inline __attribute__((always_inline)) uint64_t b3_splitmix64_step(uint64_t *x) {
    uint64_t z = (*x += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

static inline __attribute__((always_inline)) uint64_t b3_rotl64(uint64_t x, int k) {
    return (x << k) | (x >> (64 - k));
}

typedef struct {
    uint64_t s[4];
} b3_xoshiro256ss_t;

static inline __attribute__((always_inline)) void b3_xoshiro256ss_init(
    b3_xoshiro256ss_t *st, uint32_t key, uint32_t addr_hi) {
    uint64_t sm = ((uint64_t)addr_hi << 32) | (uint64_t)key;
    st->s[0] = b3_splitmix64_step(&sm);
    st->s[1] = b3_splitmix64_step(&sm);
    st->s[2] = b3_splitmix64_step(&sm);
    st->s[3] = b3_splitmix64_step(&sm);
}

static inline __attribute__((always_inline)) uint64_t b3_xoshiro256ss_next_u64(b3_xoshiro256ss_t *st) {
    const uint64_t result = b3_rotl64(st->s[1] * 5ULL, 7) * 9ULL;
    const uint64_t t = st->s[1] << 17;
    st->s[2] ^= st->s[0];
    st->s[3] ^= st->s[1];
    st->s[1] ^= st->s[2];
    st->s[0] ^= st->s[3];
    st->s[2] ^= t;
    st->s[3] = b3_rotl64(st->s[3], 45);
    return result;
}

static __attribute__((noinline, optimize("no-tree-vectorize"))) void xoshiro256ss_scalar_into(
    uint32_t key, uint32_t addr_hi, size_t count, uint32_t * restrict out) {
    if (count == 0u) return;
    b3_xoshiro256ss_t st;
    b3_xoshiro256ss_init(&st, key, addr_hi);
    for (size_t i = 0; i < count; ++i) {
        out[i] = (uint32_t)b3_xoshiro256ss_next_u64(&st);
    }
}

static __attribute__((noinline)) void xoshiro256ss_x8_into(
    const uint32_t keys[8], const uint32_t addrs[8], size_t count, uint32_t * restrict out_interleaved) {
    if (count == 0u) return;
    const b3_u64x4 c1 = { 0x9E3779B97F4A7C15ULL, 0x9E3779B97F4A7C15ULL, 0x9E3779B97F4A7C15ULL, 0x9E3779B97F4A7C15ULL };
    const b3_u64x4 m1 = { 0xBF58476D1CE4E5B9ULL, 0xBF58476D1CE4E5B9ULL, 0xBF58476D1CE4E5B9ULL, 0xBF58476D1CE4E5B9ULL };
    const b3_u64x4 m2 = { 0x94D049BB133111EBULL, 0x94D049BB133111EBULL, 0x94D049BB133111EBULL, 0x94D049BB133111EBULL };

    b3_u64x4 sm0 = { ((uint64_t)addrs[0] << 32) | keys[0], ((uint64_t)addrs[1] << 32) | keys[1],
                     ((uint64_t)addrs[2] << 32) | keys[2], ((uint64_t)addrs[3] << 32) | keys[3] };
    b3_u64x4 sm1 = { ((uint64_t)addrs[4] << 32) | keys[4], ((uint64_t)addrs[5] << 32) | keys[5],
                     ((uint64_t)addrs[6] << 32) | keys[6], ((uint64_t)addrs[7] << 32) | keys[7] };

    b3_u64x4 sA[4], sB[4];
    for (int j = 0; j < 4; ++j) {
        sm0 += c1;
        b3_u64x4 z0 = b3_mul64_avx2(sm0 ^ (sm0 >> 30), m1);
        z0 = b3_mul64_avx2(z0 ^ (z0 >> 27), m2);
        sA[j] = z0 ^ (z0 >> 31);

        sm1 += c1;
        b3_u64x4 z1 = b3_mul64_avx2(sm1 ^ (sm1 >> 30), m1);
        z1 = b3_mul64_avx2(z1 ^ (z1 >> 27), m2);
        sB[j] = z1 ^ (z1 >> 31);
    }

    for (size_t i = 0; i < count; ++i) {
        b3_u64x4 rA = (sA[1] << 2) + sA[1];
        rA = (rA << 7) | (rA >> 57);
        rA = (rA << 3) + rA;

        b3_u64x4 rB = (sB[1] << 2) + sB[1];
        rB = (rB << 7) | (rB >> 57);
        rB = (rB << 3) + rB;

        b3_u64x4 tA = sA[1] << 17, tB = sB[1] << 17;
        sA[2] ^= sA[0]; sA[3] ^= sA[1]; sA[1] ^= sA[2]; sA[0] ^= sA[3]; sA[2] ^= tA; sA[3] = (sA[3] << 45) | (sA[3] >> 19);
        sB[2] ^= sB[0]; sB[3] ^= sB[1]; sB[1] ^= sB[2]; sB[0] ^= sB[3]; sB[2] ^= tB; sB[3] = (sB[3] << 45) | (sB[3] >> 19);

        __m256i packed = _mm256_permute4x64_epi64(
            _mm256_castps_si256(_mm256_shuffle_ps(_mm256_castsi256_ps((__m256i)rA),
                                                  _mm256_castsi256_ps((__m256i)rB), 0x88)), 0xD8);
        memcpy(out_interleaved + i * 8u, &packed, 32);
    }
}

typedef struct {
    uint64_t state;
    uint64_t inc;
} b3_pcg32_t;

static inline __attribute__((always_inline)) uint32_t b3_pcg32_random_r(b3_pcg32_t *rng) {
    uint64_t oldstate = rng->state;
    rng->state = oldstate * 6364136223846793005ULL + rng->inc;
    uint32_t xorshifted = (uint32_t)(((oldstate >> 18u) ^ oldstate) >> 27u);
    uint32_t rot = (uint32_t)(oldstate >> 59u);
    return (xorshifted >> rot) | (xorshifted << ((-rot) & 31u));
}

static inline __attribute__((always_inline)) void b3_pcg32_srandom_r(
    b3_pcg32_t *rng, uint64_t initstate, uint64_t initseq) {
    rng->state = 0U;
    rng->inc = (initseq << 1u) | 1u;
    (void)b3_pcg32_random_r(rng);
    rng->state += initstate;
    (void)b3_pcg32_random_r(rng);
}

static __attribute__((noinline, optimize("no-tree-vectorize"))) void pcg32_scalar_into(
    uint32_t key, uint32_t addr_hi, size_t count, uint32_t * restrict out) {
    if (count == 0u) return;
    b3_pcg32_t r;
    b3_pcg32_srandom_r(&r, ((uint64_t)addr_hi << 32) | (uint64_t)key, 54ULL);
    for (size_t i = 0; i < count; ++i) {
        out[i] = b3_pcg32_random_r(&r);
    }
}

static __attribute__((noinline)) void pcg32_x8_into(
    const uint32_t keys[8], const uint32_t addrs[8], size_t count, uint32_t * restrict out_interleaved) {
    if (count == 0u) return;
    const b3_u64x4 mult = { 6364136223846793005ULL, 6364136223846793005ULL,
                            6364136223846793005ULL, 6364136223846793005ULL };
    const b3_u64x4 inc  = { 109ULL, 109ULL, 109ULL, 109ULL };

    b3_u64x4 s0 = { ((uint64_t)addrs[0] << 32) | keys[0], ((uint64_t)addrs[1] << 32) | keys[1],
                    ((uint64_t)addrs[2] << 32) | keys[2], ((uint64_t)addrs[3] << 32) | keys[3] };
    b3_u64x4 s1 = { ((uint64_t)addrs[4] << 32) | keys[4], ((uint64_t)addrs[5] << 32) | keys[5],
                    ((uint64_t)addrs[6] << 32) | keys[6], ((uint64_t)addrs[7] << 32) | keys[7] };

    s0 = b3_mul64_avx2(inc + s0, mult) + inc;
    s1 = b3_mul64_avx2(inc + s1, mult) + inc;

    for (size_t i = 0; i < count; ++i) {
        b3_u64x4 old0 = s0, old1 = s1;
        s0 = b3_mul64_avx2(s0, mult) + inc;
        s1 = b3_mul64_avx2(s1, mult) + inc;

        b3_u64x4 xsh0 = ((old0 >> 18) ^ old0) >> 27;
        b3_u64x4 xsh1 = ((old1 >> 18) ^ old1) >> 27;
        b3_u64x4 rot0 = old0 >> 59;
        b3_u64x4 rot1 = old1 >> 59;

        __m256i xsh = _mm256_permute4x64_epi64(
            _mm256_castps_si256(_mm256_shuffle_ps(_mm256_castsi256_ps((__m256i)xsh0),
                                                  _mm256_castsi256_ps((__m256i)xsh1), 0x88)), 0xD8);
        __m256i rot = _mm256_permute4x64_epi64(
            _mm256_castps_si256(_mm256_shuffle_ps(_mm256_castsi256_ps((__m256i)rot0),
                                                  _mm256_castsi256_ps((__m256i)rot1), 0x88)), 0xD8);
        b3_u32x8 vx = (b3_u32x8)xsh;
        b3_u32x8 vr = (b3_u32x8)rot;
        b3_u32x8 out = (vx >> vr) | (vx << ((0u - vr) & 31u));
        memcpy(out_interleaved + i * 8u, &out, 32);
    }
}

// =========================================================================
// Uniform Non-Inlined Wrappers for All 18 Generators (Scalar & AVX2 x8)
// =========================================================================

typedef void (*b3_sc_fn_t)(uint32_t key, uint32_t addr, size_t count, uint32_t * restrict out);
typedef void (*b3_x8_fn_t)(const uint32_t keys[8], const uint32_t addrs[8], size_t count, uint32_t * restrict out);

#define DEF_RA_WRAP(NAME, BASE, NID) \
static __attribute__((noinline, optimize("no-tree-vectorize"))) void wrap_sc_##NAME( \
    uint32_t k, uint32_t a, size_t n, uint32_t * restrict out) { \
    sb1_orbit_buf((BASE), (NID), k, a, n, out); \
} \
static __attribute__((noinline)) void wrap_x8_##NAME( \
    const uint32_t ks[8], const uint32_t as[8], size_t n, uint32_t * restrict out) { \
    sb1_orbit_x8_buf((BASE), (NID), ks, as, n, out); \
}

DEF_RA_WRAP(ra_c5_n256, SB1_C5, SB1_N_256)
DEF_RA_WRAP(ra_c5_n32,  SB1_C5, SB1_N_32)
DEF_RA_WRAP(ra_c5_n4,   SB1_C5, SB1_N_4)
DEF_RA_WRAP(ra_c5_n1,   SB1_C5, SB1_N_1)
DEF_RA_WRAP(ra_c6_n256, SB1_C6, SB1_N_256)
DEF_RA_WRAP(ra_c6_n32,  SB1_C6, SB1_N_32)

static __attribute__((noinline, optimize("no-tree-vectorize"))) void wrap_sc_ra_v2_c0_orbit(
    uint32_t k, uint32_t a, size_t n, uint32_t * restrict out) {
    (void)ra_orbit_v2_buf(k, a, n, out);
}

static __attribute__((noinline, optimize("no-tree-vectorize"))) void wrap_sc_ra_v2_c0_sb(
    uint32_t k, uint32_t a, size_t n, uint32_t * restrict out) {
    (void)ra_singleblock_v2_buf(k, a, n, out);
}

static __attribute__((noinline)) void wrap_x8_ra_v2_c0_sb(
    const uint32_t ks[8], const uint32_t as[8], size_t n, uint32_t * restrict out) {
    (void)ra_core_singleblock_x8_into(ks, as, n, out);
}

#define DEF_SB2_WRAP(NAME, GEN) \
static __attribute__((noinline, optimize("no-tree-vectorize"))) void wrap_sc_##NAME( \
    uint32_t k, uint32_t a, size_t n, uint32_t * restrict out) { \
    sb2_into((GEN), k, a, n, out); \
} \
static __attribute__((noinline)) void wrap_x8_##NAME( \
    const uint32_t ks[8], const uint32_t as[8], size_t n, uint32_t * restrict out) { \
    sb2_x8_into((GEN), ks, as, n, out); \
}

DEF_SB2_WRAP(philox_r10,  SB2_PHILOX_R10)
DEF_SB2_WRAP(philox_r6,   SB2_PHILOX_R6)
DEF_SB2_WRAP(chacha_r20,  SB2_CHACHA_R20)
DEF_SB2_WRAP(chacha_r8,   SB2_CHACHA_R8)
DEF_SB2_WRAP(chacha_r4,   SB2_CHACHA_R4)
DEF_SB2_WRAP(sq32_ctr_r4, SB2_SQ32_CTR_R4)
DEF_SB2_WRAP(sq32_ctr_r3, SB2_SQ32_CTR_R3)
DEF_SB2_WRAP(sq64_ctr_r5, SB2_SQ64_CTR_R5)
DEF_SB2_WRAP(sq64_ctr_r4, SB2_SQ64_CTR_R4)

typedef struct {
    const char *name;
    const char *family;
    const char *tier;
    int n_state;
    int rounds;
    size_t max_k_single;       // >0 for RA parametric singleblock ceiling; 0 for general PRNGs
    size_t max_k_x8_orbit;     // 0 = unbounded; 255 = RA_V2_C0_N256 x8 ceiling
    const char *sb_api_note;
    b3_sc_fn_t sc_orbit;
    b3_sc_fn_t sc_sb;
    b3_x8_fn_t x8_orbit;
    b3_x8_fn_t x8_sb;
} b3_gen_t;

#define N_GENS 18

static const b3_gen_t GENS[N_GENS] = {
    { "RA_C5_N256",    "RA_v3_B1",     "candidate",  256,  9, 255,   0, "zero_stack_single_cycle", wrap_sc_ra_c5_n256,   wrap_sc_ra_c5_n256,   wrap_x8_ra_c5_n256,   wrap_x8_ra_c5_n256 },
    { "RA_C5_N32",     "RA_v3_B1",     "candidate",   32,  9,  31,   0, "zero_stack_single_cycle", wrap_sc_ra_c5_n32,    wrap_sc_ra_c5_n32,    wrap_x8_ra_c5_n32,    wrap_x8_ra_c5_n32  },
    { "RA_C5_N4",      "RA_v3_B1",     "candidate",    4,  9,   3,   0, "zero_stack_single_cycle", wrap_sc_ra_c5_n4,     wrap_sc_ra_c5_n4,     wrap_x8_ra_c5_n4,     wrap_x8_ra_c5_n4   },
    { "RA_C5_N1",      "RA_v3_B1",     "candidate",    1,  9,   1,   0, "zero_stack_single_cycle", wrap_sc_ra_c5_n1,     wrap_sc_ra_c5_n1,     wrap_x8_ra_c5_n1,     wrap_x8_ra_c5_n1   },
    { "RA_C6_N256",    "RA_v3_B1",     "candidate",  256,  9, 255,   0, "zero_stack_single_cycle", wrap_sc_ra_c6_n256,   wrap_sc_ra_c6_n256,   wrap_x8_ra_c6_n256,   wrap_x8_ra_c6_n256 },
    { "RA_C6_N32",     "RA_v3_B1",     "candidate",   32,  9,  31,   0, "zero_stack_single_cycle", wrap_sc_ra_c6_n32,    wrap_sc_ra_c6_n32,    wrap_x8_ra_c6_n32,    wrap_x8_ra_c6_n32  },
    { "RA_V2_C0_N256", "RA_v2_frozen", "baseline",   256,  0, 255, 255, "ra_singleblock_v2",       wrap_sc_ra_v2_c0_orbit, wrap_sc_ra_v2_c0_sb, wrap_x8_ra_v2_c0_sb, wrap_x8_ra_v2_c0_sb },
    { "PHILOX_R10",    "Philox4x32",   "full",         0, 10,   0,   0, "no_separate_singleblock", wrap_sc_philox_r10,   wrap_sc_philox_r10,   wrap_x8_philox_r10,   wrap_x8_philox_r10 },
    { "PHILOX_R6",     "Philox4x32",   "rmin",         0,  6,   0,   0, "no_separate_singleblock", wrap_sc_philox_r6,    wrap_sc_philox_r6,    wrap_x8_philox_r6,    wrap_x8_philox_r6  },
    { "CHACHA_R20",    "ChaCha",       "full_rfc",     0, 20,   0,   0, "no_separate_singleblock", wrap_sc_chacha_r20,   wrap_sc_chacha_r20,   wrap_x8_chacha_r20,   wrap_x8_chacha_r20 },
    { "CHACHA_R8",     "ChaCha",       "full_fast",    0,  8,   0,   0, "no_separate_singleblock", wrap_sc_chacha_r8,    wrap_sc_chacha_r8,    wrap_x8_chacha_r8,    wrap_x8_chacha_r8  },
    { "CHACHA_R4",     "ChaCha",       "rmin",         0,  4,   0,   0, "no_separate_singleblock", wrap_sc_chacha_r4,    wrap_sc_chacha_r4,    wrap_x8_chacha_r4,    wrap_x8_chacha_r4  },
    { "SQ32_CTR_R4",   "Squares32",    "full",         0,  4,   0,   0, "no_separate_singleblock", wrap_sc_sq32_ctr_r4,  wrap_sc_sq32_ctr_r4,  wrap_x8_sq32_ctr_r4,  wrap_x8_sq32_ctr_r4},
    { "SQ32_CTR_R3",   "Squares32",    "rmin",         0,  3,   0,   0, "no_separate_singleblock", wrap_sc_sq32_ctr_r3,  wrap_sc_sq32_ctr_r3,  wrap_x8_sq32_ctr_r3,  wrap_x8_sq32_ctr_r3},
    { "SQ64_CTR_R5",   "Squares64",    "full",         0,  5,   0,   0, "no_separate_singleblock", wrap_sc_sq64_ctr_r5,  wrap_sc_sq64_ctr_r5,  wrap_x8_sq64_ctr_r5,  wrap_x8_sq64_ctr_r5},
    { "SQ64_CTR_R4",   "Squares64",    "rmin",         0,  4,   0,   0, "no_separate_singleblock", wrap_sc_sq64_ctr_r4,  wrap_sc_sq64_ctr_r4,  wrap_x8_sq64_ctr_r4,  wrap_x8_sq64_ctr_r4},
    { "PCG32",         "Stateful1D",   "ceiling_1d",   0,  0,   0,   0, "no_separate_singleblock", pcg32_scalar_into,    pcg32_scalar_into,    pcg32_x8_into,        pcg32_x8_into      },
    { "XOSHIRO256SS",  "Stateful1D",   "ceiling_1d",   0,  0,   0,   0, "no_separate_singleblock", xoshiro256ss_scalar_into, xoshiro256ss_scalar_into, xoshiro256ss_x8_into, xoshiro256ss_x8_into },
};

// =========================================================================
// Verification Mode (Official KATs + Scalar vs AVX2 x8 Parity + Canaries)
// =========================================================================

static inline uint32_t ref_widynski_sq32(uint64_t ctr, uint64_t key) {
    uint64_t x, y, z;
    y = x = ctr * key;
    z = y + key;
    x = x * x + y; x = (x >> 32) | (x << 32);
    x = x * x + z; x = (x >> 32) | (x << 32);
    x = x * x + y; x = (x >> 32) | (x << 32);
    return (uint32_t)((x * x + z) >> 32);
}

static inline uint64_t ref_widynski_sq64(uint64_t ctr, uint64_t key) {
    uint64_t t, x, y, z;
    y = x = ctr * key;
    z = y + key;
    x = x * x + y; x = (x >> 32) | (x << 32);
    x = x * x + z; x = (x >> 32) | (x << 32);
    x = x * x + y; x = (x >> 32) | (x << 32);
    t = x = x * x + z; x = (x >> 32) | (x << 32);
    return t ^ ((x * x + y) >> 32);
}

static int cmd_verify(void) {
    size_t total_checks = 0u;
    size_t total_words = 0u;

    // 1. Official KATs: PCG32
    {
        b3_pcg32_t pcg;
        b3_pcg32_srandom_r(&pcg, 42ULL, 54ULL);
        static const uint32_t expect[6] = {
            0xa15c02b7u, 0x7b47f409u, 0xba1d3330u, 0x83d2f293u, 0xbfa4784bu, 0xcbed606eu
        };
        for (int i = 0; i < 6; ++i) {
            if (b3_pcg32_random_r(&pcg) != expect[i]) {
                fprintf(stderr, "KAT FAIL: PCG32 step %d\n", i);
                return 1;
            }
            total_checks++;
            total_words++;
        }
    }

    // 2. Official KATs: SplitMix64 + xoshiro256**
    {
        uint64_t sm = 0ULL;
        static const uint64_t sm_exp[4] = {
            0xe220a8397b1dcdafULL, 0x6e789e6aa1b965f4ULL,
            0x06c45d188009454fULL, 0xf88bb8a8724c81ecULL
        };
        for (int i = 0; i < 4; ++i) {
            if (b3_splitmix64_step(&sm) != sm_exp[i]) {
                fprintf(stderr, "KAT FAIL: SplitMix64 step %d\n", i);
                return 1;
            }
            total_checks++;
        }
        b3_xoshiro256ss_t xst = {{
            0x0123456789ABCDEFULL, 0xFEDCBA9876543210ULL,
            0xF0E1D2C3B4A59687ULL, 0x1234567890ABCDEFULL
        }};
        static const uint64_t x_exp[4] = {
            0x6666666666666c65ULL, 0x26f9cc9f72450d4dULL,
            0x83f9a07f50000477ULL, 0xbf1c5914f01d3354ULL
        };
        for (int i = 0; i < 4; ++i) {
            if (b3_xoshiro256ss_next_u64(&xst) != x_exp[i]) {
                fprintf(stderr, "KAT FAIL: xoshiro256** step %d\n", i);
                return 1;
            }
            total_checks++;
            total_words += 2u;
        }
    }

    // 3. Official KATs: Philox4x32-10, ChaCha20 RFC 8439, Squares32-4 & Squares64-5
    {
        uint32_t ctr[4] = { 0u, 0u, 0u, 0u };
        uint32_t key[2] = { 0u, 0u };
        uint32_t got[4];
        const uint32_t pexp[4] = { 0x6627e8d5u, 0xe169c58du, 0xbc57ac4cu, 0x9b00dbd8u };
        sb2_philox4x32_r_block(got, ctr, key, 10);
        if (memcmp(got, pexp, sizeof(pexp)) != 0) {
            fprintf(stderr, "KAT FAIL: Philox4x32-10\n");
            return 1;
        }
        total_checks++;
        total_words += 4u;

        const uint32_t cin[16] = {
            0x61707865u, 0x3320646eu, 0x79622d32u, 0x6b206574u,
            0x03020100u, 0x07060504u, 0x0b0a0908u, 0x0f0e0d0cu,
            0x13121110u, 0x17161514u, 0x1b1a1918u, 0x1f1e1d1cu,
            0x00000001u, 0x09000000u, 0x4a000000u, 0x00000000u
        };
        const uint32_t cexp[16] = {
            0xe4e7f110u, 0x15593bd1u, 0x1fdd0f50u, 0xc47120a3u,
            0xc7f4d1c7u, 0x0368c033u, 0x9aaa2204u, 0x4e6cd4c3u,
            0x466482d2u, 0x09aa9f07u, 0x05d7c214u, 0xa2028bd9u,
            0xd19c12b5u, 0xb94e16deu, 0xe883d0cbu, 0x4e3c50a2u
        };
        uint32_t cout[16];
        sb2_chacha_block_r(cout, cin, 20);
        if (memcmp(cout, cexp, sizeof(cexp)) != 0) {
            fprintf(stderr, "KAT FAIL: ChaCha20 RFC 8439 sec 2.3.2\n");
            return 1;
        }
        total_checks++;
        total_words += 16u;

        uint64_t sm = 0xfeedfacecafebeefULL;
        for (int t = 0; t < 256; ++t) {
            uint64_t sk = sb2_widynski_valid_key((uint32_t)t);
            uint64_t sc = b3_splitmix64_step(&sm);
            if (sb2_squares32_r_raw(sc, sk, 4) != ref_widynski_sq32(sc, sk)) {
                fprintf(stderr, "KAT FAIL: Squares32-4 t=%d\n", t);
                return 1;
            }
            if (sb2_squares64_r_raw(sc, sk, 5) != ref_widynski_sq64(sc, sk)) {
                fprintf(stderr, "KAT FAIL: Squares64-5 t=%d\n", t);
                return 1;
            }
            total_checks += 2u;
            total_words += 3u;
        }
    }

    // 4. RA_V2_C0_N256 parity: singleblock vs orbit, and orbit vs stateful ra_core_engine_t
    {
        const size_t sb_ks[] = { 1, 2, 3, 4, 8, 16, 31, 32, 64, 255 };
        uint32_t b1[256], b2[256];
        for (size_t ki = 0; ki < sizeof(sb_ks) / sizeof(sb_ks[0]); ++ki) {
            size_t K = sb_ks[ki];
            ra_singleblock_v2_buf(0x12345678u, 0x9e3779b9u, K, b1);
            ra_orbit_v2_buf(0x12345678u, 0x9e3779b9u, K, b2);
            if (memcmp(b1, b2, K * sizeof(uint32_t)) != 0) {
                fprintf(stderr, "FAIL: RA_V2 singleblock != orbit at K=%zu\n", K);
                return 1;
            }
            total_checks++;
            total_words += K;
        }

        const size_t eng_ks[] = { 256, 512, 1024 };
        uint32_t e1[1024], e2[1024];
        ra_core_engine_t *eng = ra_core_engine_alloc();
        if (!eng) { fprintf(stderr, "OOM engine\n"); return 1; }
        for (size_t ki = 0; ki < sizeof(eng_ks) / sizeof(eng_ks[0]); ++ki) {
            size_t K = eng_ks[ki];
            ra_orbit_v2_buf(0xdeadbeefu, 42u, K, e1);
            ra_core_engine_init(eng, 0xdeadbeefu, 42u);
            ra_core_engine_next(eng, K, e2);
            if (memcmp(e1, e2, K * sizeof(uint32_t)) != 0) {
                fprintf(stderr, "FAIL: RA_V2 orbit != ra_core_engine at K=%zu\n", K);
                ra_core_engine_free(eng);
                return 1;
            }
            total_checks++;
            total_words += K;
        }
        ra_core_engine_free(eng);
    }

    // 5. All 18 Generators: Scalar vs AVX2 x8 parity + guard canaries
    {
        const uint32_t CANARY = 0xa5a55a5au;
        const size_t PAD = 16u;
        const size_t MAX_K = 1024u;
        const size_t KS[] = { 1, 2, 3, 4, 7, 8, 15, 16, 17, 31, 32, 64, 255, 256, 1024 };
        const size_t NK = sizeof(KS) / sizeof(KS[0]);

        uint32_t *buf_sc = (uint32_t *)aligned_alloc(64, (MAX_K + 2u * PAD) * sizeof(uint32_t));
        uint32_t *buf_x8 = (uint32_t *)aligned_alloc(64, (MAX_K + 2u * PAD) * 8u * sizeof(uint32_t));
        if (!buf_sc || !buf_x8) { fprintf(stderr, "OOM\n"); return 1; }

        const uint32_t keys[8] = {
            0u, 1u, 42u, 0x12345678u, 0x9e3779b9u, 0xdeadbeefu, 0x7fffffffu, 0xffffffffu
        };
        const uint32_t addrs[8] = {
            0u, 0xffffffffu, 7u, 0x55555555u, 0xcafebabeu, 0x00000100u, 0xaaaaaaaau, 1u
        };

        for (int g = 0; g < N_GENS; ++g) {
            for (size_t ki = 0; ki < NK; ++ki) {
                size_t K = KS[ki];
                if (GENS[g].max_k_x8_orbit > 0u && K > GENS[g].max_k_x8_orbit) {
                    // Still verify scalar canaries for RA_V2_C0_N256 at K > 255
                    for (size_t p = 0; p < PAD; ++p) {
                        buf_sc[p] = CANARY;
                        buf_sc[PAD + K + p] = CANARY;
                    }
                    GENS[g].sc_orbit(keys[0], addrs[0], K, buf_sc + PAD);
                    for (size_t p = 0; p < PAD; ++p) {
                        if (buf_sc[p] != CANARY || buf_sc[PAD + K + p] != CANARY) {
                            fprintf(stderr, "CANARY FAIL: %s scalar K=%zu\n", GENS[g].name, K);
                            return 1;
                        }
                    }
                    total_checks++;
                    total_words += K;
                    continue;
                }

                for (size_t p = 0; p < PAD * 8u; ++p) {
                    buf_x8[p] = CANARY;
                    buf_x8[(PAD + K) * 8u + p] = CANARY;
                }
                GENS[g].x8_orbit(keys, addrs, K, buf_x8 + PAD * 8u);
                for (size_t p = 0; p < PAD * 8u; ++p) {
                    if (buf_x8[p] != CANARY || buf_x8[(PAD + K) * 8u + p] != CANARY) {
                        fprintf(stderr, "CANARY FAIL: %s x8 K=%zu\n", GENS[g].name, K);
                        return 1;
                    }
                }

                for (int lane = 0; lane < 8; ++lane) {
                    for (size_t p = 0; p < PAD; ++p) {
                        buf_sc[p] = CANARY;
                        buf_sc[PAD + K + p] = CANARY;
                    }
                    GENS[g].sc_orbit(keys[lane], addrs[lane], K, buf_sc + PAD);
                    for (size_t p = 0; p < PAD; ++p) {
                        if (buf_sc[p] != CANARY || buf_sc[PAD + K + p] != CANARY) {
                            fprintf(stderr, "CANARY FAIL: %s scalar K=%zu lane=%d\n", GENS[g].name, K, lane);
                            return 1;
                        }
                    }
                    for (size_t w = 0; w < K; ++w) {
                        uint32_t sc_w = buf_sc[PAD + w];
                        uint32_t x8_w = buf_x8[(PAD + w) * 8u + (size_t)lane];
                        if (sc_w != x8_w) {
                            fprintf(stderr,
                                    "PARITY FAIL: %s K=%zu lane=%d word=%zu sc=0x%08x x8=0x%08x\n",
                                    GENS[g].name, K, lane, w, sc_w, x8_w);
                            return 1;
                        }
                    }
                    total_checks++;
                    total_words += K;
                }
            }
        }

        free(buf_sc);
        free(buf_x8);
    }

    printf("VERIFY PASS: %zu checks (%zu words verified, all 18 generators KAT + scalar/x8 bit-exact, 0 canary violations)\n",
           total_checks, total_words);
    return 0;
}

// =========================================================================
// Benchmark Engine (Thermal-Interleaved Multi-Epoch Median)
// =========================================================================

typedef struct {
    bool valid;
    size_t k_words;
    size_t iters;
    double mib_s;
    double ns_word;
    double ns_unit;   // ns/call (scalar) or ns/stream (x8)
    double cpb;
    double cpb_tsc;
    double eff_ghz;
} b3_res_t;

typedef struct {
    double mib_s;
    double ns_word;
    double ns_unit;
    double cpb;
    double cpb_tsc;
    double eff_ghz;
} b3_sample_t;

static size_t pick_iters(size_t K, bool is_x8) {
    if (K == 1048576u) {
        return is_x8 ? 1u : 4u;
    }
    size_t target_words;
    if (K <= 4u)       target_words = 2097152u;
    else if (K <= 64u) target_words = 4194304u;
    else               target_words = 8388608u;

    size_t div = is_x8 ? (K * 8u) : K;
    size_t it = target_words / div;
    return (it < 16u) ? 16u : it;
}

static b3_sample_t run_one_scalar(
    pmu_ctx_t *pmu, b3_sc_fn_t fn, size_t K, size_t iters, uint32_t seed_salt,
    uint32_t *buf, volatile uint32_t *sink) {
    uint32_t acc = 0u;
    uint64_t cyc_pmu = 0ULL;

    if (pmu->has_pmu) {
        ioctl(pmu->pmu_fd, PERF_EVENT_IOC_RESET, 0);
        ioctl(pmu->pmu_fd, PERF_EVENT_IOC_ENABLE, 0);
    }
    double t0 = now_sec();
    uint64_t tsc0 = read_rdtscp();

    if (K == 1048576u) {
        for (size_t it = 0; it < iters; ++it) {
            fn(0xC0FFEEu + seed_salt + (uint32_t)it, 0x12345678u + seed_salt, K, buf);
            __asm__ volatile("" : : "r"(buf) : "memory");
            acc ^= buf[0] ^ buf[K >> 1] ^ buf[K - 1u];
        }
    } else {
        for (size_t it = 0; it < iters; ++it) {
            fn((uint32_t)it + seed_salt, 0x12345678u + seed_salt, K, buf);
            acc ^= buf[0] ^ buf[K - 1u];
        }
    }

    uint64_t tsc1 = read_rdtscp();
    double dt = now_sec() - t0;
    if (pmu->has_pmu) {
        ioctl(pmu->pmu_fd, PERF_EVENT_IOC_DISABLE, 0);
        if (read(pmu->pmu_fd, &cyc_pmu, sizeof(cyc_pmu)) != (ssize_t)sizeof(cyc_pmu)) {
            cyc_pmu = tsc1 - tsc0;
        }
    } else {
        cyc_pmu = tsc1 - tsc0;
    }

    __asm__ volatile("" : "+r"(acc) : "r"(buf) : "memory");
    *sink ^= acc;

    double total_words = (double)iters * (double)K;
    double total_bytes = total_words * 4.0;
    double d_tsc = (double)(tsc1 - tsc0);
    double d_pmu = (double)cyc_pmu;

    b3_sample_t s;
    s.mib_s   = (total_bytes / 1048576.0) / dt;
    s.ns_word = (dt * 1e9) / total_words;
    s.ns_unit = (dt * 1e9) / (double)iters;
    s.cpb     = d_pmu / total_bytes;
    s.cpb_tsc = d_tsc / total_bytes;
    s.eff_ghz = d_pmu / (dt * 1e9);
    return s;
}

static b3_sample_t run_one_x8(
    pmu_ctx_t *pmu, b3_x8_fn_t fn, size_t K, size_t iters, uint32_t seed_salt,
    uint32_t *buf, volatile uint32_t *sink) {
    uint32_t acc = 0u;
    uint32_t keys[8], addrs[8];
    for (uint32_t l = 0; l < 8u; ++l) addrs[l] = 0x12345678u + seed_salt + l;

    uint64_t cyc_pmu = 0ULL;
    if (pmu->has_pmu) {
        ioctl(pmu->pmu_fd, PERF_EVENT_IOC_RESET, 0);
        ioctl(pmu->pmu_fd, PERF_EVENT_IOC_ENABLE, 0);
    }
    double t0 = now_sec();
    uint64_t tsc0 = read_rdtscp();

    if (K == 1048576u) {
        for (size_t it = 0; it < iters; ++it) {
            for (uint32_t l = 0; l < 8u; ++l) keys[l] = 0xC0FFEEu + seed_salt + (uint32_t)(it * 8u) + l;
            fn(keys, addrs, K, buf);
            __asm__ volatile("" : : "r"(buf) : "memory");
            acc ^= buf[0] ^ buf[(K >> 1) * 8u] ^ buf[(K - 1u) * 8u];
        }
    } else {
        for (size_t it = 0; it < iters; ++it) {
            uint32_t base_k = (uint32_t)(it * 8u) + seed_salt;
            for (uint32_t l = 0; l < 8u; ++l) keys[l] = base_k + l;
            fn(keys, addrs, K, buf);
            acc ^= buf[0] ^ buf[(K - 1u) * 8u];
        }
    }

    uint64_t tsc1 = read_rdtscp();
    double dt = now_sec() - t0;
    if (pmu->has_pmu) {
        ioctl(pmu->pmu_fd, PERF_EVENT_IOC_DISABLE, 0);
        if (read(pmu->pmu_fd, &cyc_pmu, sizeof(cyc_pmu)) != (ssize_t)sizeof(cyc_pmu)) {
            cyc_pmu = tsc1 - tsc0;
        }
    } else {
        cyc_pmu = tsc1 - tsc0;
    }

    __asm__ volatile("" : "+r"(acc) : "r"(buf) : "memory");
    *sink ^= acc;

    double total_words = (double)iters * (double)K * 8.0;
    double total_bytes = total_words * 4.0;
    double d_tsc = (double)(tsc1 - tsc0);
    double d_pmu = (double)cyc_pmu;

    b3_sample_t s;
    s.mib_s   = (total_bytes / 1048576.0) / dt;
    s.ns_word = (dt * 1e9) / total_words;
    s.ns_unit = (dt * 1e9) / ((double)iters * 8.0);
    s.cpb     = d_pmu / total_bytes;
    s.cpb_tsc = d_tsc / total_bytes;
    s.eff_ghz = d_pmu / (dt * 1e9);
    return s;
}

static b3_res_t median_samples(const b3_sample_t *arr, int n, size_t K, size_t iters) {
    double v_mib[16], v_nsw[16], v_nsu[16], v_cpb[16], v_tsc[16], v_ghz[16];
    for (int i = 0; i < n; ++i) {
        v_mib[i] = arr[i].mib_s;
        v_nsw[i] = arr[i].ns_word;
        v_nsu[i] = arr[i].ns_unit;
        v_cpb[i] = arr[i].cpb;
        v_tsc[i] = arr[i].cpb_tsc;
        v_ghz[i] = arr[i].eff_ghz;
    }
    qsort(v_mib, (size_t)n, sizeof(double), cmp_double);
    qsort(v_nsw, (size_t)n, sizeof(double), cmp_double);
    qsort(v_nsu, (size_t)n, sizeof(double), cmp_double);
    qsort(v_cpb, (size_t)n, sizeof(double), cmp_double);
    qsort(v_tsc, (size_t)n, sizeof(double), cmp_double);
    qsort(v_ghz, (size_t)n, sizeof(double), cmp_double);

    b3_res_t r;
    r.valid   = true;
    r.k_words = K;
    r.iters   = iters;
    r.mib_s   = v_mib[n / 2];
    r.ns_word = v_nsw[n / 2];
    r.ns_unit = v_nsu[n / 2];
    r.cpb     = v_cpb[n / 2];
    r.cpb_tsc = v_tsc[n / 2];
    r.eff_ghz = v_ghz[n / 2];
    return r;
}

static void bench_interleaved_fixed_k(
    pmu_ctx_t *pmu, size_t K, bool is_x8, bool use_sb,
    uint32_t *buf, volatile uint32_t *sink, b3_res_t out_res[N_GENS]) {
    enum { ROUNDS = 7 };
    b3_sample_t samples[N_GENS][ROUNDS];
    bool valid[N_GENS];
    size_t iters = pick_iters(K, is_x8);

    for (int g = 0; g < N_GENS; ++g) {
        out_res[g].valid = false;
        if (use_sb && GENS[g].max_k_single > 0u && K > GENS[g].max_k_single) {
            valid[g] = false;
        } else if (!use_sb && is_x8 && GENS[g].max_k_x8_orbit > 0u && K > GENS[g].max_k_x8_orbit) {
            valid[g] = false;
        } else {
            valid[g] = true;
        }
    }

    // Round 0 is warmup (discarded); Rounds 1..7 measured with rotated generator order
    for (int r = 0; r <= ROUNDS; ++r) {
        for (int idx = 0; idx < N_GENS; ++idx) {
            int g = (r + idx) % N_GENS;
            if (!valid[g]) continue;
            uint32_t salt = (uint32_t)(r * 131u + g * 17u);
            b3_sample_t s;
            if (!is_x8) {
                b3_sc_fn_t fn = use_sb ? GENS[g].sc_sb : GENS[g].sc_orbit;
                s = run_one_scalar(pmu, fn, K, iters, salt, buf, sink);
            } else {
                b3_x8_fn_t fn = use_sb ? GENS[g].x8_sb : GENS[g].x8_orbit;
                s = run_one_x8(pmu, fn, K, iters, salt, buf, sink);
            }
            if (r > 0) {
                samples[g][r - 1] = s;
            }
        }
    }

    for (int g = 0; g < N_GENS; ++g) {
        if (valid[g]) {
            out_res[g] = median_samples(samples[g], ROUNDS, K, iters);
        }
    }
}

static void bench_interleaved_per_gen_k(
    pmu_ctx_t *pmu, const size_t k_per_gen[N_GENS], bool is_x8, bool use_sb,
    uint32_t *buf, volatile uint32_t *sink, b3_res_t out_res[N_GENS]) {
    enum { ROUNDS = 7 };
    b3_sample_t samples[N_GENS][ROUNDS];
    size_t iters_per_gen[N_GENS];

    for (int g = 0; g < N_GENS; ++g) {
        out_res[g].valid = false;
        iters_per_gen[g] = pick_iters(k_per_gen[g], is_x8);
    }

    for (int r = 0; r <= ROUNDS; ++r) {
        for (int idx = 0; idx < N_GENS; ++idx) {
            int g = (r + idx) % N_GENS;
            size_t K = k_per_gen[g];
            uint32_t salt = (uint32_t)(r * 131u + g * 17u);
            b3_sample_t s;
            if (!is_x8) {
                b3_sc_fn_t fn = use_sb ? GENS[g].sc_sb : GENS[g].sc_orbit;
                s = run_one_scalar(pmu, fn, K, iters_per_gen[g], salt, buf, sink);
            } else {
                b3_x8_fn_t fn = use_sb ? GENS[g].x8_sb : GENS[g].x8_orbit;
                s = run_one_x8(pmu, fn, K, iters_per_gen[g], salt, buf, sink);
            }
            if (r > 0) {
                samples[g][r - 1] = s;
            }
        }
    }

    for (int g = 0; g < N_GENS; ++g) {
        out_res[g] = median_samples(samples[g], ROUNDS, k_per_gen[g], iters_per_gen[g]);
    }
}

static void write_5regime_rows(
    FILE *f, const char *regime, const char *simd_mode,
    const b3_res_t res[N_GENS], bool is_sb_regime) {
    for (int g = 0; g < N_GENS; ++g) {
        const char *note = is_sb_regime ? GENS[g].sb_api_note : "orbit_api";
        if (!res[g].valid) {
            fprintf(f, "%s,%s,%s,%d,NA,%s,NA,NA,NA,NA,NA\n",
                    regime, simd_mode, GENS[g].name, GENS[g].n_state,
                    "no_multicycle_x8_in_v2");
        } else {
            fprintf(f, "%s,%s,%s,%d,%zu,%s,%.2f,%.3f,%.3f,%.3f,%.3f\n",
                    regime, simd_mode, GENS[g].name, GENS[g].n_state,
                    res[g].k_words, note,
                    res[g].mib_s, res[g].ns_word, res[g].cpb, res[g].cpb_tsc, res[g].eff_ghz);
        }
    }
}

static int cmd_bench(void) {
    static const size_t PARETO_K[13] = {
        1u, 2u, 4u, 8u, 16u, 31u, 32u, 64u, 255u, 256u, 1024u, 4096u, 1048576u
    };
    static const char *const PARETO_LABELS[13] = {
        "1", "2", "4", "8", "16", "31", "32", "64", "255", "256", "1024", "4096", "stream"
    };

    uint32_t *buf_sc = (uint32_t *)aligned_alloc(64, (1048576u + 16u) * sizeof(uint32_t));
    uint32_t *buf_x8 = (uint32_t *)aligned_alloc(64, (1048576u + 16u) * 8u * sizeof(uint32_t));
    if (!buf_sc || !buf_x8) {
        fprintf(stderr, "OOM allocating stream buffers\n");
        free(buf_sc);
        free(buf_x8);
        return 1;
    }
    memset(buf_sc, 0, (1048576u + 16u) * sizeof(uint32_t));
    memset(buf_x8, 0, (1048576u + 16u) * 8u * sizeof(uint32_t));

    pmu_ctx_t pmu;
    pmu_init(&pmu);
    printf("Stage B3 Pareto & 5-Regime Benchmark | PMU HW_CPU_CYCLES: %s\n",
           pmu.has_pmu ? "ACTIVE" : "FALLBACK_TSC");

    FILE *f_pareto = fopen("bench_b3_k_pareto.csv", "w");
    FILE *f_5reg   = fopen("bench_b3_5regimes.csv", "w");
    if (!f_pareto || !f_5reg) {
        perror("fopen CSV");
        pmu_close(&pmu);
        free(buf_sc);
        free(buf_x8);
        return 1;
    }

    fprintf(f_pareto,
            "generator,family,tier,N_state,rounds,simd_mode,K_label,K_words,iters,"
            "MiB_s,ns_word,ns_call_or_stream,cpb,cpb_tsc,eff_ghz\n");
    fprintf(f_5reg,
            "regime,simd_mode,generator,N_state,K_words,api_note,"
            "MiB_s,ns_word,cpb,cpb_tsc,eff_ghz\n");

    volatile uint32_t sink = 0u;
    b3_res_t pareto_sc[13][N_GENS];
    b3_res_t pareto_x8[13][N_GENS];

    // 1. Dense K-word Pareto Curve (Scalar + AVX2 x8)
    for (int ki = 0; ki < 13; ++ki) {
        size_t K = PARETO_K[ki];
        bench_interleaved_fixed_k(&pmu, K, false, false, buf_sc, &sink, pareto_sc[ki]);
        bench_interleaved_fixed_k(&pmu, K, true,  false, buf_x8, &sink, pareto_x8[ki]);

        for (int g = 0; g < N_GENS; ++g) {
            const b3_res_t *rs = &pareto_sc[ki][g];
            fprintf(f_pareto, "%s,%s,%s,%d,%d,scalar,%s,%zu,%zu,%.2f,%.3f,%.3f,%.3f,%.3f,%.3f\n",
                    GENS[g].name, GENS[g].family, GENS[g].tier, GENS[g].n_state, GENS[g].rounds,
                    PARETO_LABELS[ki], K, rs->iters,
                    rs->mib_s, rs->ns_word, rs->ns_unit, rs->cpb, rs->cpb_tsc, rs->eff_ghz);
        }
        for (int g = 0; g < N_GENS; ++g) {
            const b3_res_t *rx = &pareto_x8[ki][g];
            if (!rx->valid) {
                fprintf(f_pareto, "%s,%s,%s,%d,%d,avx2_x8,%s,%zu,0,NA,NA,NA,NA,NA,NA\n",
                        GENS[g].name, GENS[g].family, GENS[g].tier, GENS[g].n_state, GENS[g].rounds,
                        PARETO_LABELS[ki], K);
            } else {
                fprintf(f_pareto, "%s,%s,%s,%d,%d,avx2_x8,%s,%zu,%zu,%.2f,%.3f,%.3f,%.3f,%.3f,%.3f\n",
                        GENS[g].name, GENS[g].family, GENS[g].tier, GENS[g].n_state, GENS[g].rounds,
                        PARETO_LABELS[ki], K, rx->iters,
                        rx->mib_s, rx->ns_word, rx->ns_unit, rx->cpb, rx->cpb_tsc, rx->eff_ghz);
            }
        }
        fflush(f_pareto);
    }

    // 2. Fairness-Audited 5-Regime SOP Benchmarks (+ fixed orbit_k255)
    size_t k_cyc_vec[N_GENS];
    for (int g = 0; g < N_GENS; ++g) {
        k_cyc_vec[g] = (GENS[g].max_k_single > 0u) ? GENS[g].max_k_single : 255u;
    }

    b3_res_t reg_orb_kcyc_sc[N_GENS], reg_orb_kcyc_x8[N_GENS];
    b3_res_t reg_sb_k1_sc[N_GENS],    reg_sb_k1_x8[N_GENS];
    b3_res_t reg_sb_kcyc_sc[N_GENS],  reg_sb_kcyc_x8[N_GENS];

    bench_interleaved_per_gen_k(&pmu, k_cyc_vec, false, false, buf_sc, &sink, reg_orb_kcyc_sc);
    bench_interleaved_per_gen_k(&pmu, k_cyc_vec, true,  false, buf_x8, &sink, reg_orb_kcyc_x8);

    bench_interleaved_fixed_k(&pmu, 1u, false, true, buf_sc, &sink, reg_sb_k1_sc);
    bench_interleaved_fixed_k(&pmu, 1u, true,  true, buf_x8, &sink, reg_sb_k1_x8);

    bench_interleaved_per_gen_k(&pmu, k_cyc_vec, false, true, buf_sc, &sink, reg_sb_kcyc_sc);
    bench_interleaved_per_gen_k(&pmu, k_cyc_vec, true,  true, buf_x8, &sink, reg_sb_kcyc_x8);

    // ki=0 is K=1, ki=8 is K=255, ki=12 is stream (1048576)
    write_5regime_rows(f_5reg, "orbit_k1",          "scalar",  pareto_sc[0],    false);
    write_5regime_rows(f_5reg, "orbit_k1",          "avx2_x8", pareto_x8[0],    false);
    write_5regime_rows(f_5reg, "orbit_k_cyc",       "scalar",  reg_orb_kcyc_sc, false);
    write_5regime_rows(f_5reg, "orbit_k_cyc",       "avx2_x8", reg_orb_kcyc_x8, false);
    write_5regime_rows(f_5reg, "orbit_k255",        "scalar",  pareto_sc[8],    false);
    write_5regime_rows(f_5reg, "orbit_k255",        "avx2_x8", pareto_x8[8],    false);
    write_5regime_rows(f_5reg, "orbit_stream",      "scalar",  pareto_sc[12],   false);
    write_5regime_rows(f_5reg, "orbit_stream",      "avx2_x8", pareto_x8[12],   false);
    write_5regime_rows(f_5reg, "singleblock_k1",    "scalar",  reg_sb_k1_sc,    true);
    write_5regime_rows(f_5reg, "singleblock_k1",    "avx2_x8", reg_sb_k1_x8,    true);
    write_5regime_rows(f_5reg, "singleblock_k_cyc", "scalar",  reg_sb_kcyc_sc,  true);
    write_5regime_rows(f_5reg, "singleblock_k_cyc", "avx2_x8", reg_sb_kcyc_x8,  true);

    fclose(f_pareto);
    fclose(f_5reg);
    pmu_close(&pmu);

    // Concise stdout summary table
    printf("\n=== SCALAR SUMMARY (MiB/s | true PMU cpb) ===\n");
    printf("%-14s %10s %10s %10s %10s %10s %10s\n",
           "Generator", "K=1", "K=8", "K=32", "K=255", "K=4096", "stream");
    for (int g = 0; g < N_GENS; ++g) {
        printf("%-14s %6.1f/%4.2f %6.1f/%4.2f %6.1f/%4.2f %6.1f/%4.2f %6.1f/%4.2f %6.1f/%4.2f\n",
               GENS[g].name,
               pareto_sc[0][g].mib_s,  pareto_sc[0][g].cpb,
               pareto_sc[3][g].mib_s,  pareto_sc[3][g].cpb,
               pareto_sc[6][g].mib_s,  pareto_sc[6][g].cpb,
               pareto_sc[8][g].mib_s,  pareto_sc[8][g].cpb,
               pareto_sc[11][g].mib_s, pareto_sc[11][g].cpb,
               pareto_sc[12][g].mib_s, pareto_sc[12][g].cpb);
    }

    printf("\n=== AVX2 x8 SUMMARY (MiB/s | true PMU cpb) ===\n");
    printf("%-14s %11s %11s %11s %11s %11s %11s\n",
           "Generator", "K=1", "K=8", "K=32", "K=255", "K=4096", "stream");
    for (int g = 0; g < N_GENS; ++g) {
        if (GENS[g].max_k_x8_orbit == 255u) {
            printf("%-14s %7.1f/%4.2f %7.1f/%4.2f %7.1f/%4.2f %7.1f/%4.2f %11s %11s\n",
                   GENS[g].name,
                   pareto_x8[0][g].mib_s, pareto_x8[0][g].cpb,
                   pareto_x8[3][g].mib_s, pareto_x8[3][g].cpb,
                   pareto_x8[6][g].mib_s, pareto_x8[6][g].cpb,
                   pareto_x8[8][g].mib_s, pareto_x8[8][g].cpb,
                   "NA", "NA");
        } else {
            printf("%-14s %7.1f/%4.2f %7.1f/%4.2f %7.1f/%4.2f %7.1f/%4.2f %7.1f/%4.2f %7.1f/%4.2f\n",
                   GENS[g].name,
                   pareto_x8[0][g].mib_s,  pareto_x8[0][g].cpb,
                   pareto_x8[3][g].mib_s,  pareto_x8[3][g].cpb,
                   pareto_x8[6][g].mib_s,  pareto_x8[6][g].cpb,
                   pareto_x8[8][g].mib_s,  pareto_x8[8][g].cpb,
                   pareto_x8[11][g].mib_s, pareto_x8[11][g].cpb,
                   pareto_x8[12][g].mib_s, pareto_x8[12][g].cpb);
        }
    }

    printf("\nWrote bench_b3_k_pareto.csv and bench_b3_5regimes.csv (sink=0x%08x)\n", sink);
    free(buf_sc);
    free(buf_x8);
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <verify|bench>\n", argv[0]);
        return 1;
    }
    if (strcmp(argv[1], "verify") == 0) return cmd_verify();
    if (strcmp(argv[1], "bench") == 0)  return cmd_bench();
    fprintf(stderr, "Unknown command: %s\n", argv[0]);
    return 1;
}
