// bench_post_b2_engine.c
// Post-B2 Comprehensive Stateful Engine & Multi-Workload Benchmark Suite
// Branch: exp/v3-fundamental (production src/ra_core/ untouched & linked read-only as RA_V2_E2).
//
// Compares 15 Stateful Engine Implementations on Identical Workloads (PMU HW_CPU_CYCLES + CLOCK_MONOTONIC):
//   [RA v3 XAG-Optimized 3-Stage OTF Engines (C6_L2_R9)]
//     1. RA_V3_N256_Q4   (1,152 B — compact qbuf[4] Stage-2, canonical N=256)
//     2. RA_V3_N256_B256 (2,176 B — buffered block_buf[256] Stage-2, A/B candidate)
//     3. RA_V3_N32_Q4    (  256 B — compact qbuf[4] Stage-2, parametric N=32)
//     4. RA_V3_N32_B32   (  384 B — buffered block_buf[32] Stage-2, A/B candidate)
//     5. RA_V3_N4        (  128 B — scalar M[1..3] + qbuf[3], parametric N=4)
//     6. RA_V3_N1        (  128 B — scalar m0, ultra-compact parametric N=1)
//   [RA v2 Frozen Production Baseline (W2_D2)]
//     7. RA_V2_E2_N256   (3,520 B — src/ra_core/c/ra_core_engine.c `eng_v2_E2`)
//   [External KAT-Verified Counter-Based & Stream Cipher Stateful Engines]
//     8. PHILOX4X32_10   (   44 B — Random123 full 10-round, 4-word block buffer)
//     9. PHILOX4X32_6    (   44 B — Stage B2 R_min = 6-round, 4-word block buffer)
//    10. CHACHA20        (  136 B — RFC 8439 full 20-round CSPRNG, 16-word block buffer)
//    11. CHACHA8         (  136 B — 8-round fast stream cipher, 16-word block buffer)
//    12. SQUARES32_4     (   24 B — Widynski full 4-round counter PRNG)
//    13. SQUARES32_3     (   24 B — Stage B2 R_min = 3-round counter PRNG)
//   [External KAT-Verified Stateful 1D Ceilings (Non-Random-Access / Sequential 1D)]
//    14. PCG32           (   16 B — O'Neill PCG-XSH-RR 64->32)
//    15. XOSHIRO256SS    (   40 B — Blackman-Vigna xoshiro256** buffered 2x u32)
//
// Workloads Measured & Written to CSV:
//   Suite 1 (`post_b2_otf_k.csv`)        : Stateful OTF `init(key,addr) + draw K words via next_u32()`
//                                          for K in {1, 2, 4, 8, 16, 31, 32, 64, 255, 256, 1024, 4096},
//                                          PLUS raw stateless B1/B3 kernel reference to quantify Abstraction Tax.
//   Suite 2 (`post_b2_stream_api.csv`)   : Continuous streaming throughput across API modes:
//                                          `next_u32` loop, `next_u64` loop, `next_double` loop,
//                                          `next(block=4096)` bulk fill, and AVX2 `x8` (`K=4096`).
//   Suite 3 (`post_b2_multi_inst.csv`)   : Multi-instance active generator working-set pressure
//                                          (`M_inst` in {1, 4, 8, 16, 32, 64, 128, 256, 512, 1024} live engines
//                                          stepped round-robin, testing L1d 32-48 KiB & L2 cache footprint).
//   Suite 4 (`post_b2_workloads.csv`)    : End-to-end simulation & engine operations on identical workloads:
//                                          - Photon Transport Monte Carlo (`P_reject` in {0.50, 0.80, 0.90})
//                                          - Rare-Event Trigger MC (`P_reject = 0.98`: 98% K=1, 2% K=16)
//                                          - `discard(z)` latency (`z` in {16, 255, 4096}) & `fork()` / `save+load` (RA).

#define _GNU_SOURCE

#include <asm/unistd.h>
#include <immintrin.h>
#include <linux/perf_event.h>
#include <math.h>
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
#include "../2026-12-22_stage-b-k-pareto/stage_b1_xag_kernels.h"
#include "../2026-12-22_stage-b-k-pareto/stage_b2_competitors.h"
#include "ra_engine_v3_instances.h"

// =========================================================================
// PMU Hardware CPU Cycles + Monotonic Wall Clock
// =========================================================================

typedef struct {
    int pmu_fd;
    bool has_pmu;
} pmu_ctx_t;

static pmu_ctx_t g_pmu = { -1, false };

static void pmu_init(void) {
    struct perf_event_attr pe;
    memset(&pe, 0, sizeof(pe));
    pe.type = PERF_TYPE_HARDWARE;
    pe.size = sizeof(pe);
    pe.config = PERF_COUNT_HW_CPU_CYCLES;
    pe.disabled = 1;
    pe.exclude_kernel = 1;
    pe.exclude_hv = 1;
    int fd = (int)syscall(__NR_perf_event_open, &pe, 0, -1, -1, 0);
    g_pmu.pmu_fd = fd;
    g_pmu.has_pmu = (fd >= 0);
}

static void pmu_close(void) {
    if (g_pmu.has_pmu && g_pmu.pmu_fd >= 0) close(g_pmu.pmu_fd);
    g_pmu.pmu_fd = -1;
    g_pmu.has_pmu = false;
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

typedef struct {
    double t0;
    uint64_t tsc0;
} timer_snap_t;

static inline timer_snap_t timer_begin(void) {
    timer_snap_t s;
    if (g_pmu.has_pmu) {
        ioctl(g_pmu.pmu_fd, PERF_EVENT_IOC_RESET, 0);
        ioctl(g_pmu.pmu_fd, PERF_EVENT_IOC_ENABLE, 0);
    }
    s.t0 = now_sec();
    s.tsc0 = read_rdtscp();
    return s;
}

static inline void timer_end(timer_snap_t s, double *sec_out, double *cycles_out) {
    uint64_t tsc1 = read_rdtscp();
    double t1 = now_sec();
    uint64_t cyc = tsc1 - s.tsc0;
    if (g_pmu.has_pmu) {
        ioctl(g_pmu.pmu_fd, PERF_EVENT_IOC_DISABLE, 0);
        uint64_t pmu_val = 0;
        if (read(g_pmu.pmu_fd, &pmu_val, sizeof(pmu_val)) == sizeof(pmu_val) && pmu_val > 0) {
            cyc = pmu_val;
        }
    }
    *sec_out = t1 - s.t0;
    *cycles_out = (double)cyc;
}

static int cmp_double(const void *a, const void *b) {
    double da = *(const double *)a;
    double db = *(const double *)b;
    return (da < db) ? -1 : (da > db);
}

static double median_of(double *arr, int n) {
    double tmp[16];
    memcpy(tmp, arr, (size_t)n * sizeof(double));
    qsort(tmp, (size_t)n, sizeof(double), cmp_double);
    return tmp[n / 2];
}

static volatile uint64_t g_sink = 0;

// =========================================================================
// External Stateful Engine Wrappers (Matching Stage B2/B3 KAT Seeding)
// =========================================================================

// 1. Philox4x32-R Stateful Engine (4-word block buffer, O(1) counter discard)
typedef struct {
    uint32_t ctr[4];
    uint32_t key[2];
    uint32_t buf[4];
    uint8_t  pos;
    uint8_t  rounds;
} eng_philox_t;

static inline void eng_philox_init(eng_philox_t *e, uint32_t key, uint32_t addr_hi, uint8_t rounds) {
    e->ctr[0] = 0u; e->ctr[1] = 0u; e->ctr[2] = 0u; e->ctr[3] = 0u;
    e->key[0] = key; e->key[1] = addr_hi;
    e->pos    = 4u;
    e->rounds = rounds;
}

static inline uint32_t eng_philox_next_u32(eng_philox_t *e) {
    if (__builtin_expect(e->pos < 4u, 1)) {
        return e->buf[e->pos++];
    }
    sb2_philox4x32_r_block(e->buf, e->ctr, e->key, (int)e->rounds);
    if (++e->ctr[0] == 0u) ++e->ctr[1];
    e->pos = 1u;
    return e->buf[0];
}

static inline uint64_t eng_philox_next_u64(eng_philox_t *e) {
    uint32_t lo = eng_philox_next_u32(e);
    uint32_t hi = eng_philox_next_u32(e);
    return ((uint64_t)hi << 32) | (uint64_t)lo;
}

static inline double eng_philox_next_double(eng_philox_t *e) {
    return (double)(eng_philox_next_u64(e) >> 11) * (1.0 / 9007199254740992.0);
}

static void eng_philox_next(eng_philox_t *e, size_t n, uint32_t *out) {
    size_t w = 0u;
    while (w < n && e->pos < 4u) out[w++] = e->buf[e->pos++];
    while (n - w >= 4u) {
        sb2_philox4x32_r_block(out + w, e->ctr, e->key, (int)e->rounds);
        if (++e->ctr[0] == 0u) ++e->ctr[1];
        w += 4u;
    }
    if (w < n) {
        sb2_philox4x32_r_block(e->buf, e->ctr, e->key, (int)e->rounds);
        if (++e->ctr[0] == 0u) ++e->ctr[1];
        size_t rem = n - w;
        memcpy(out + w, e->buf, rem * sizeof(uint32_t));
        e->pos = (uint8_t)rem;
    }
}

static inline void eng_philox_discard(eng_philox_t *e, uint64_t z) {
    uint64_t avail = (uint64_t)(4u - e->pos);
    if (z <= avail) {
        e->pos = (uint8_t)(e->pos + z);
        return;
    }
    z -= avail;
    uint64_t blocks = z >> 2;
    uint32_t rem    = (uint32_t)(z & 3ULL);
    uint64_t c64 = (((uint64_t)e->ctr[1] << 32) | (uint64_t)e->ctr[0]) + blocks;
    e->ctr[0] = (uint32_t)c64;
    e->ctr[1] = (uint32_t)(c64 >> 32);
    if (rem == 0u) {
        e->pos = 4u;
    } else {
        sb2_philox4x32_r_block(e->buf, e->ctr, e->key, (int)e->rounds);
        if (++e->ctr[0] == 0u) ++e->ctr[1];
        e->pos = (uint8_t)rem;
    }
}

// 2. ChaCha-R Stateful Engine (16-word block buffer, RFC 8439 state)
typedef struct {
    uint32_t st[16];
    uint32_t buf[16];
    uint8_t  pos;
    uint8_t  rounds;
} eng_chacha_t;

static inline void eng_chacha_init(eng_chacha_t *e, uint32_t key, uint32_t addr_hi, uint8_t rounds) {
    e->st[0] = 0x61707865u; e->st[1] = 0x3320646eu;
    e->st[2] = 0x79622d32u; e->st[3] = 0x6b206574u;
    e->st[4] = key; e->st[5] = 0u; e->st[6] = 0u; e->st[7] = 0u;
    e->st[8] = 0u;  e->st[9] = 0u; e->st[10] = 0u; e->st[11] = 0u;
    e->st[12] = 0u; e->st[13] = 0u; e->st[14] = addr_hi; e->st[15] = 0u;
    e->pos    = 16u;
    e->rounds = rounds;
}

static inline uint32_t eng_chacha_next_u32(eng_chacha_t *e) {
    if (__builtin_expect(e->pos < 16u, 1)) {
        return e->buf[e->pos++];
    }
    sb2_chacha_block_r(e->buf, e->st, (int)e->rounds);
    if (++e->st[12] == 0u) ++e->st[13];
    e->pos = 1u;
    return e->buf[0];
}

static inline uint64_t eng_chacha_next_u64(eng_chacha_t *e) {
    if (__builtin_expect(e->pos + 2u <= 16u, 1)) {
        uint32_t lo = e->buf[e->pos];
        uint32_t hi = e->buf[e->pos + 1u];
        e->pos = (uint8_t)(e->pos + 2u);
        return ((uint64_t)hi << 32) | (uint64_t)lo;
    }
    uint32_t lo = eng_chacha_next_u32(e);
    uint32_t hi = eng_chacha_next_u32(e);
    return ((uint64_t)hi << 32) | (uint64_t)lo;
}

static inline double eng_chacha_next_double(eng_chacha_t *e) {
    return (double)(eng_chacha_next_u64(e) >> 11) * (1.0 / 9007199254740992.0);
}

static void eng_chacha_next(eng_chacha_t *e, size_t n, uint32_t *out) {
    size_t w = 0u;
    while (w < n && e->pos < 16u) out[w++] = e->buf[e->pos++];
    while (n - w >= 16u) {
        sb2_chacha_block_r(out + w, e->st, (int)e->rounds);
        if (++e->st[12] == 0u) ++e->st[13];
        w += 16u;
    }
    if (w < n) {
        sb2_chacha_block_r(e->buf, e->st, (int)e->rounds);
        if (++e->st[12] == 0u) ++e->st[13];
        size_t rem = n - w;
        memcpy(out + w, e->buf, rem * sizeof(uint32_t));
        e->pos = (uint8_t)rem;
    }
}

static inline void eng_chacha_discard(eng_chacha_t *e, uint64_t z) {
    uint64_t avail = (uint64_t)(16u - e->pos);
    if (z <= avail) {
        e->pos = (uint8_t)(e->pos + z);
        return;
    }
    z -= avail;
    uint64_t blocks = z >> 4;
    uint32_t rem    = (uint32_t)(z & 15ULL);
    uint64_t c64 = (((uint64_t)e->st[13] << 32) | (uint64_t)e->st[12]) + blocks;
    e->st[12] = (uint32_t)c64;
    e->st[13] = (uint32_t)(c64 >> 32);
    if (rem == 0u) {
        e->pos = 16u;
    } else {
        sb2_chacha_block_r(e->buf, e->st, (int)e->rounds);
        if (++e->st[12] == 0u) ++e->st[13];
        e->pos = (uint8_t)rem;
    }
}

// 3. Squares32-R Stateful Engine (Widynski valid key + 64-bit counter; lazy key derivation on 2nd word
//    or fmix valid key — note: in stateful streaming where K is unknown at init(), Widynski's multi-word
//    stream requires `skey = sb2_widynski_valid_key(key)` or `sb2_squares_derive_fmix`. We use Stage B2's
//    fast `sb2_squares_derive_fmix(key, addr_hi)` for general O(1) stateful init so Squares isn't penalized
//    by a 15-step Fisher-Yates loop at K=1!).
typedef struct {
    uint64_t ctr;
    uint64_t skey;
    uint8_t  rounds;
} eng_sq32_t;

static inline void eng_sq32_init(eng_sq32_t *e, uint32_t key, uint32_t addr_hi, uint8_t rounds) {
    e->ctr    = 1ULL;
    e->skey   = sb2_squares_derive_fmix(key, addr_hi);
    e->rounds = rounds;
}

static inline uint32_t eng_sq32_next_u32(eng_sq32_t *e) {
    return sb2_squares32_r_raw(e->ctr++, e->skey, (int)e->rounds);
}

static inline uint64_t eng_sq32_next_u64(eng_sq32_t *e) {
    uint32_t lo = eng_sq32_next_u32(e);
    uint32_t hi = eng_sq32_next_u32(e);
    return ((uint64_t)hi << 32) | (uint64_t)lo;
}

static inline double eng_sq32_next_double(eng_sq32_t *e) {
    return (double)(eng_sq32_next_u64(e) >> 11) * (1.0 / 9007199254740992.0);
}

static void eng_sq32_next(eng_sq32_t *e, size_t n, uint32_t *out) {
    uint64_t c = e->ctr;
    uint64_t k = e->skey;
    int r = (int)e->rounds;
    for (size_t i = 0; i < n; ++i) {
        out[i] = sb2_squares32_r_raw(c + i, k, r);
    }
    e->ctr = c + n;
}

static inline void eng_sq32_discard(eng_sq32_t *e, uint64_t z) {
    e->ctr += z;
}

// 4. PCG32 Stateful Engine
typedef struct {
    uint64_t state;
    uint64_t inc;
} eng_pcg32_t;

static inline uint32_t eng_pcg32_next_u32(eng_pcg32_t *e) {
    uint64_t old = e->state;
    e->state = old * 6364136223846793005ULL + e->inc;
    uint32_t xsh = (uint32_t)(((old >> 18u) ^ old) >> 27u);
    uint32_t rot = (uint32_t)(old >> 59u);
    return (xsh >> rot) | (xsh << ((-rot) & 31u));
}

static inline void eng_pcg32_init(eng_pcg32_t *e, uint32_t key, uint32_t addr_hi) {
    uint64_t initstate = ((uint64_t)addr_hi << 32) | (uint64_t)key;
    e->state = 0ULL;
    e->inc   = (54ULL << 1u) | 1ULL;
    (void)eng_pcg32_next_u32(e);
    e->state += initstate;
    (void)eng_pcg32_next_u32(e);
}

static inline uint64_t eng_pcg32_next_u64(eng_pcg32_t *e) {
    uint32_t lo = eng_pcg32_next_u32(e);
    uint32_t hi = eng_pcg32_next_u32(e);
    return ((uint64_t)hi << 32) | (uint64_t)lo;
}

static inline double eng_pcg32_next_double(eng_pcg32_t *e) {
    return (double)(eng_pcg32_next_u64(e) >> 11) * (1.0 / 9007199254740992.0);
}

static void eng_pcg32_next(eng_pcg32_t *e, size_t n, uint32_t *out) {
    for (size_t i = 0; i < n; ++i) out[i] = eng_pcg32_next_u32(e);
}

static void eng_pcg32_discard(eng_pcg32_t *e, uint64_t delta) {
    uint64_t cur_mult = 6364136223846793005ULL;
    uint64_t cur_plus = e->inc;
    uint64_t acc_mult = 1ULL;
    uint64_t acc_plus = 0ULL;
    while (delta > 0ULL) {
        if (delta & 1ULL) {
            acc_mult *= cur_mult;
            acc_plus = acc_plus * cur_mult + cur_plus;
        }
        cur_plus = (cur_mult + 1ULL) * cur_plus;
        cur_mult *= cur_mult;
        delta >>= 1;
    }
    e->state = acc_mult * e->state + acc_plus;
}

// 5. xoshiro256** Stateful Engine
typedef struct {
    uint64_t s[4];
    uint32_t cached_hi;
    uint8_t  has_hi;
} eng_xoshiro_t;

static inline uint64_t eng_xoshiro_rotl(uint64_t x, int k) {
    return (x << k) | (x >> (64 - k));
}

static inline void eng_xoshiro_init(eng_xoshiro_t *e, uint32_t key, uint32_t addr_hi) {
    uint64_t sm = ((uint64_t)addr_hi << 32) | (uint64_t)key;
    e->s[0] = sb2_splitmix64(&sm);
    e->s[1] = sb2_splitmix64(&sm);
    e->s[2] = sb2_splitmix64(&sm);
    e->s[3] = sb2_splitmix64(&sm);
    e->has_hi = 0u;
}

static inline uint64_t eng_xoshiro_step64(eng_xoshiro_t *e) {
    const uint64_t res = eng_xoshiro_rotl(e->s[1] * 5ULL, 7) * 9ULL;
    const uint64_t t   = e->s[1] << 17;
    e->s[2] ^= e->s[0];
    e->s[3] ^= e->s[1];
    e->s[1] ^= e->s[2];
    e->s[0] ^= e->s[3];
    e->s[2] ^= t;
    e->s[3] = eng_xoshiro_rotl(e->s[3], 45);
    return res;
}

static inline uint32_t eng_xoshiro_next_u32(eng_xoshiro_t *e) {
    if (e->has_hi) {
        e->has_hi = 0u;
        return e->cached_hi;
    }
    uint64_t v = eng_xoshiro_step64(e);
    e->cached_hi = (uint32_t)(v >> 32);
    e->has_hi = 1u;
    return (uint32_t)v;
}

static inline uint64_t eng_xoshiro_next_u64(eng_xoshiro_t *e) {
    e->has_hi = 0u;
    return eng_xoshiro_step64(e);
}

static inline double eng_xoshiro_next_double(eng_xoshiro_t *e) {
    return (double)(eng_xoshiro_next_u64(e) >> 11) * (1.0 / 9007199254740992.0);
}

static void eng_xoshiro_next(eng_xoshiro_t *e, size_t n, uint32_t *out) {
    size_t w = 0u;
    if (w < n && e->has_hi) {
        out[w++] = e->cached_hi;
        e->has_hi = 0u;
    }
    while (n - w >= 2u) {
        uint64_t v = eng_xoshiro_step64(e);
        out[w]     = (uint32_t)v;
        out[w + 1] = (uint32_t)(v >> 32);
        w += 2u;
    }
    if (w < n) {
        uint64_t v = eng_xoshiro_step64(e);
        out[w] = (uint32_t)v;
        e->cached_hi = (uint32_t)(v >> 32);
        e->has_hi = 1u;
    }
}

static void eng_xoshiro_discard(eng_xoshiro_t *e, uint64_t z) {
    for (uint64_t i = 0; i < z; ++i) (void)eng_xoshiro_next_u32(e);
}

// =========================================================================
// Unified Polymorphic Macro Benchmarks (Zero Virtual-Call Overhead!)
// =========================================================================

#define REPS_MEDIAN 7

// --- Suite 1: Stateful OTF init + draw K words via next_u32() ---
#define DEFINE_OTF_BENCH(TAG, STATE_T, INIT_STMT, NEXT_U32_EXPR)                                   \
static __attribute__((noinline)) void bench_otf_##TAG(                                             \
    size_t K, size_t n_streams, double *sec_out, double *cyc_out) {                                \
    alignas(64) STATE_T eng;                                                                       \
    uint32_t acc = 0u;                                                                             \
    timer_snap_t snap = timer_begin();                                                             \
    for (size_t s = 0; s < n_streams; ++s) {                                                       \
        uint32_t key = 0x9E3779B9u + (uint32_t)s * 0x85EBCA6Bu;                                    \
        uint32_t addr_hi = 0x20261222u ^ (uint32_t)(s >> 12);                                      \
        INIT_STMT;                                                                                 \
        for (size_t j = 0; j < K; ++j) {                                                           \
            acc ^= (NEXT_U32_EXPR);                                                                \
        }                                                                                          \
    }                                                                                              \
    timer_end(snap, sec_out, cyc_out);                                                             \
    g_sink ^= acc;                                                                                 \
}

// --- Suite 2: Continuous Stream Throughput (u32, u64, double, bulk next(4096)) ---
#define DEFINE_STREAM_BENCH(TAG, STATE_T, INIT_STMT, NEXT_U32, NEXT_U64, NEXT_F64, NEXT_BULK)      \
static __attribute__((noinline)) void bench_stream_##TAG(                                          \
    int api_mode, size_t total_words, uint32_t *buf4k, double *sec_out, double *cyc_out) {         \
    alignas(64) STATE_T eng;                                                                       \
    uint32_t key = 0x12345678u, addr_hi = 0x9ABCDEF0u;                                             \
    INIT_STMT;                                                                                     \
    uint64_t acc = 0ULL;                                                                           \
    double facc = 0.0;                                                                             \
    timer_snap_t snap = timer_begin();                                                             \
    if (api_mode == 0) { /* next_u32 */                                                            \
        for (size_t i = 0; i < total_words; ++i) acc += (uint64_t)(NEXT_U32);                      \
    } else if (api_mode == 1) { /* next_u64 (total_words / 2 calls) */                             \
        size_t n64 = total_words >> 1;                                                             \
        for (size_t i = 0; i < n64; ++i) acc ^= (NEXT_U64);                                        \
    } else if (api_mode == 2) { /* next_double (total_words / 2 calls) */                          \
        size_t nf = total_words >> 1;                                                              \
        for (size_t i = 0; i < nf; ++i) facc += (NEXT_F64);                                        \
    } else { /* bulk next(4096) */                                                                 \
        size_t rem = total_words;                                                                  \
        while (rem >= 4096u) {                                                                     \
            NEXT_BULK(4096u, buf4k);                                                               \
            acc ^= buf4k[0] ^ buf4k[4095];                                                         \
            rem -= 4096u;                                                                          \
        }                                                                                          \
    }                                                                                              \
    timer_end(snap, sec_out, cyc_out);                                                             \
    g_sink ^= acc ^ (uint64_t)(facc * 1000.0);                                                     \
}

// --- Suite 3: Multi-Instance Active Array Round-Robin L1/L2 Cache Pressure ---
// Two sub-modes:
//   stage_mode == 0 (Stage-1 OTF active): each instance initialized at different key, draws 1 word/pass
//                                         for 16 passes (stays inside Stage 1 for N>=32, zero M[] touch!)
//   stage_mode == 1 (Stage-2 Steady active): each instance pre-advanced to pos=300 (Stage 2 active M[]),
//                                         then stepped round-robin 1 word/instance across total_steps!
#define DEFINE_MULTI_INST_BENCH(TAG, STATE_T, INIT_STMT, NEXT_U32_PTR)                             \
static __attribute__((noinline)) void bench_multi_##TAG(                                           \
    int stage_mode, size_t m_inst, size_t total_draws, double *sec_out, double *cyc_out) {         \
    STATE_T *arr = NULL;                                                                           \
    if (posix_memalign((void **)&arr, 64u, m_inst * sizeof(STATE_T)) != 0 || !arr) abort();        \
    for (size_t idx = 0; idx < m_inst; ++idx) {                                                    \
        STATE_T *ep = &arr[idx];                                                                   \
        uint32_t key = 0xCAFEBABEu + (uint32_t)idx * 0x9E3779B9u;                                  \
        uint32_t addr_hi = (uint32_t)idx;                                                          \
        INIT_STMT;                                                                                 \
        if (stage_mode == 1) {                                                                     \
            for (int w = 0; w < 300; ++w) (void)NEXT_U32_PTR(ep);                                  \
        } else {                                                                                   \
            (void)NEXT_U32_PTR(ep); /* warm to mode 1 */                                           \
        }                                                                                          \
    }                                                                                              \
    size_t passes = total_draws / m_inst;                                                          \
    uint32_t acc = 0u;                                                                             \
    timer_snap_t snap = timer_begin();                                                             \
    if (stage_mode == 0) {                                                                         \
        /* Re-init every 16 passes so Stage-1 OTF engines remain in Stage 1 (< 31 words) */        \
        size_t p = 0;                                                                              \
        while (p < passes) {                                                                       \
            size_t chunk = (passes - p < 16u) ? (passes - p) : 16u;                                \
            for (size_t idx = 0; idx < m_inst; ++idx) {                                            \
                STATE_T *ep = &arr[idx];                                                           \
                uint32_t key = (uint32_t)(p * 0x85EBCA6Bu) + (uint32_t)idx * 0x9E3779B9u;          \
                uint32_t addr_hi = (uint32_t)idx;                                                  \
                INIT_STMT;                                                                         \
            }                                                                                      \
            for (size_t c = 0; c < chunk; ++c) {                                                   \
                for (size_t idx = 0; idx < m_inst; ++idx) {                                        \
                    acc ^= NEXT_U32_PTR(&arr[idx]);                                                \
                }                                                                                  \
            }                                                                                      \
            p += chunk;                                                                            \
        }                                                                                          \
    } else {                                                                                       \
        for (size_t p = 0; p < passes; ++p) {                                                      \
            for (size_t idx = 0; idx < m_inst; ++idx) {                                            \
                acc ^= NEXT_U32_PTR(&arr[idx]);                                                    \
            }                                                                                      \
        }                                                                                          \
    }                                                                                              \
    timer_end(snap, sec_out, cyc_out);                                                             \
    g_sink ^= acc;                                                                                 \
    free(arr);                                                                                     \
}

// --- Suite 4A & 4B: Photon Transport Monte Carlo & Rare-Event Trigger MC ---
static inline double u32_to_unit_open(uint32_t u) {
    return ((double)u + 0.5) * (1.0 / 4294967296.0);
}

#define MC_SLAB_THICKNESS 4.0
#define MC_ALBEDO         0.95
#define MC_RR_THRESHOLD   0.01
#define MC_RR_SURVIVAL    0.10

#define DEFINE_PHOTON_MC(TAG, STATE_T, INIT_STMT, NEXT_U32, DISCARD_CALL)                          \
static __attribute__((noinline)) void bench_photon_##TAG(                                          \
    uint32_t n_particles, double p_reject, double *sec_out, double *cyc_out,                       \
    double *refl_out, double *trans_out, uint64_t *words_out) {                                    \
    double refl_sum = 0.0, trans_sum = 0.0;                                                        \
    uint64_t tot_words = 0ULL;                                                                     \
    alignas(64) STATE_T eng;                                                                       \
    timer_snap_t snap = timer_begin();                                                             \
    for (uint32_t p = 0; p < n_particles; ++p) {                                                   \
        uint32_t key = 0x20261104u + p * 0x9E3779B9u;                                              \
        uint32_t addr_hi = 0x00000042u;                                                            \
        INIT_STMT;                                                                                 \
        double u0 = u32_to_unit_open(NEXT_U32);                                                    \
        uint32_t w_used = 1u;                                                                      \
        if (u0 < p_reject) {                                                                       \
            tot_words += 1ULL;                                                                     \
            continue;                                                                              \
        }                                                                                          \
        double z = 0.0, mu = 1.0, weight = 1.0;                                                    \
        for (int step = 0; step < 512; ++step) {                                                   \
            double u_step = u32_to_unit_open(NEXT_U32);                                            \
            w_used += 1u;                                                                          \
            z += (-log(u_step)) * mu;                                                              \
            if (z < 0.0) { refl_sum += weight; break; }                                            \
            if (z > MC_SLAB_THICKNESS) { trans_sum += weight; break; }                             \
            weight *= MC_ALBEDO;                                                                   \
            if (weight < MC_RR_THRESHOLD) {                                                        \
                double u_rr = u32_to_unit_open(NEXT_U32);                                          \
                w_used += 1u;                                                                      \
                if (u_rr > MC_RR_SURVIVAL) break;                                                  \
                weight /= MC_RR_SURVIVAL;                                                          \
            }                                                                                      \
            double u_cos = u32_to_unit_open(NEXT_U32);                                             \
            w_used += 1u;                                                                          \
            mu = 2.0 * u_cos - 1.0;                                                                \
        }                                                                                          \
        tot_words += w_used;                                                                       \
    }                                                                                              \
    timer_end(snap, sec_out, cyc_out);                                                             \
    *refl_out  = refl_sum / (double)n_particles;                                                   \
    *trans_out = trans_sum / (double)n_particles;                                                  \
    *words_out = tot_words;                                                                        \
}                                                                                                  \
static __attribute__((noinline)) void bench_rare_##TAG(                                            \
    uint32_t n_events, double *sec_out, double *cyc_out) {                                         \
    const uint32_t thresh_2pct = (uint32_t)(0.02 * 4294967296.0);                                  \
    uint32_t acc = 0u;                                                                             \
    alignas(64) STATE_T eng;                                                                       \
    timer_snap_t snap = timer_begin();                                                             \
    for (uint32_t ev = 0; ev < n_events; ++ev) {                                                   \
        uint32_t key = 0x13579BDFu + ev * 0x9E3779B9u;                                             \
        uint32_t addr_hi = 0x00000077u;                                                            \
        INIT_STMT;                                                                                 \
        uint32_t w0 = (NEXT_U32);                                                                  \
        acc ^= w0;                                                                                 \
        if (__builtin_expect(w0 < thresh_2pct, 0)) {                                               \
            for (int k = 0; k < 15; ++k) acc ^= (NEXT_U32);                                        \
        }                                                                                          \
    }                                                                                              \
    timer_end(snap, sec_out, cyc_out);                                                             \
    g_sink ^= acc;                                                                                 \
}                                                                                                  \
static __attribute__((noinline)) void bench_discard_##TAG(                                         \
    uint64_t skip_z, size_t n_calls, double *sec_out, double *cyc_out) {                           \
    alignas(64) STATE_T eng;                                                                       \
    uint32_t acc = 0u;                                                                             \
    timer_snap_t snap = timer_begin();                                                             \
    for (size_t i = 0; i < n_calls; ++i) {                                                         \
        uint32_t key = 0xABCDEF01u + (uint32_t)i * 0x9E3779B9u;                                    \
        uint32_t addr_hi = (uint32_t)i;                                                            \
        INIT_STMT;                                                                                 \
        DISCARD_CALL(skip_z);                                                                      \
        acc ^= (NEXT_U32);                                                                         \
    }                                                                                              \
    timer_end(snap, sec_out, cyc_out);                                                             \
    g_sink ^= acc;                                                                                 \
}

// Helper macros to instantiate all 4 suites per engine cleanly
#define INSTANTIATE_RA_V3(TAG, PFX)                                                                \
    DEFINE_OTF_BENCH(TAG, PFX##_engine_t, PFX##_engine_init(&eng, key, addr_hi), PFX##_engine_next_u32(&eng)) \
    DEFINE_STREAM_BENCH(TAG, PFX##_engine_t, PFX##_engine_init(&eng, key, addr_hi),                \
        PFX##_engine_next_u32(&eng), PFX##_engine_next_u64(&eng), PFX##_engine_next_double(&eng),  \
        PFX##_engine_next_wrap_##TAG)                                                              \
    DEFINE_MULTI_INST_BENCH(TAG, PFX##_engine_t, PFX##_engine_init(ep, key, addr_hi), PFX##_engine_next_u32) \
    DEFINE_PHOTON_MC(TAG, PFX##_engine_t, PFX##_engine_init(&eng, key, addr_hi),                   \
        PFX##_engine_next_u32(&eng), PFX##_discard_wrap_##TAG)

#define DEF_RA_WRAPPERS(TAG, PFX)                                                                  \
    static inline void PFX##_engine_next_wrap_##TAG_(PFX##_engine_t *e, size_t n, uint32_t *b) {   \
        PFX##_engine_next(e, n, b);                                                                \
    }

// Use clean inline statement macros for bulk & discard inside DEFINE_STREAM_BENCH / DEFINE_PHOTON_MC:
#undef DEFINE_STREAM_BENCH
#define DEFINE_STREAM_BENCH(TAG, STATE_T, INIT_STMT, NEXT_U32, NEXT_U64, NEXT_F64, BULK_STMT)      \
static __attribute__((noinline)) void bench_stream_##TAG(                                          \
    int api_mode, size_t total_words, uint32_t *buf4k, double *sec_out, double *cyc_out) {         \
    alignas(64) STATE_T eng;                                                                       \
    uint32_t key = 0x12345678u, addr_hi = 0x9ABCDEF0u;                                             \
    INIT_STMT;                                                                                     \
    uint64_t acc = 0ULL;                                                                           \
    double facc = 0.0;                                                                             \
    timer_snap_t snap = timer_begin();                                                             \
    if (api_mode == 0) {                                                                           \
        for (size_t i = 0; i < total_words; ++i) acc += (uint64_t)(NEXT_U32);                      \
    } else if (api_mode == 1) {                                                                    \
        size_t n64 = total_words >> 1;                                                             \
        for (size_t i = 0; i < n64; ++i) acc ^= (NEXT_U64);                                        \
    } else if (api_mode == 2) {                                                                    \
        size_t nf = total_words >> 1;                                                              \
        for (size_t i = 0; i < nf; ++i) facc += (NEXT_F64);                                        \
    } else {                                                                                       \
        size_t rem = total_words;                                                                  \
        while (rem >= 4096u) {                                                                     \
            BULK_STMT;                                                                             \
            acc ^= buf4k[0] ^ buf4k[4095];                                                         \
            rem -= 4096u;                                                                          \
        }                                                                                          \
    }                                                                                              \
    timer_end(snap, sec_out, cyc_out);                                                             \
    g_sink ^= acc ^ (uint64_t)(facc * 1000.0);                                                     \
}

#undef DEFINE_PHOTON_MC
#define DEFINE_PHOTON_MC(TAG, STATE_T, INIT_STMT, NEXT_U32, DISCARD_STMT)                          \
static __attribute__((noinline)) void bench_photon_##TAG(                                          \
    uint32_t n_particles, double p_reject, double *sec_out, double *cyc_out,                       \
    double *refl_out, double *trans_out, uint64_t *words_out) {                                    \
    double refl_sum = 0.0, trans_sum = 0.0;                                                        \
    uint64_t tot_words = 0ULL;                                                                     \
    alignas(64) STATE_T eng;                                                                       \
    timer_snap_t snap = timer_begin();                                                             \
    for (uint32_t p = 0; p < n_particles; ++p) {                                                   \
        uint32_t key = 0x20261104u + p * 0x9E3779B9u;                                              \
        uint32_t addr_hi = 0x00000042u;                                                            \
        INIT_STMT;                                                                                 \
        double u0 = u32_to_unit_open(NEXT_U32);                                                    \
        uint32_t w_used = 1u;                                                                      \
        if (u0 < p_reject) {                                                                       \
            tot_words += 1ULL;                                                                     \
            continue;                                                                              \
        }                                                                                          \
        double z = 0.0, mu = 1.0, weight = 1.0;                                                    \
        for (int step = 0; step < 512; ++step) {                                                   \
            double u_step = u32_to_unit_open(NEXT_U32);                                            \
            w_used += 1u;                                                                          \
            z += (-log(u_step)) * mu;                                                              \
            if (z < 0.0) { refl_sum += weight; break; }                                            \
            if (z > MC_SLAB_THICKNESS) { trans_sum += weight; break; }                             \
            weight *= MC_ALBEDO;                                                                   \
            if (weight < MC_RR_THRESHOLD) {                                                        \
                double u_rr = u32_to_unit_open(NEXT_U32);                                          \
                w_used += 1u;                                                                      \
                if (u_rr > MC_RR_SURVIVAL) break;                                                  \
                weight /= MC_RR_SURVIVAL;                                                          \
            }                                                                                      \
            double u_cos = u32_to_unit_open(NEXT_U32);                                             \
            w_used += 1u;                                                                          \
            mu = 2.0 * u_cos - 1.0;                                                                \
        }                                                                                          \
        tot_words += w_used;                                                                       \
    }                                                                                              \
    timer_end(snap, sec_out, cyc_out);                                                             \
    *refl_out  = refl_sum / (double)n_particles;                                                   \
    *trans_out = trans_sum / (double)n_particles;                                                  \
    *words_out = tot_words;                                                                        \
}                                                                                                  \
static __attribute__((noinline)) void bench_rare_##TAG(                                            \
    uint32_t n_events, double *sec_out, double *cyc_out) {                                         \
    const uint32_t thresh_2pct = (uint32_t)(0.02 * 4294967296.0);                                  \
    uint32_t acc = 0u;                                                                             \
    alignas(64) STATE_T eng;                                                                       \
    timer_snap_t snap = timer_begin();                                                             \
    for (uint32_t ev = 0; ev < n_events; ++ev) {                                                   \
        uint32_t key = 0x13579BDFu + ev * 0x9E3779B9u;                                             \
        uint32_t addr_hi = 0x00000077u;                                                            \
        INIT_STMT;                                                                                 \
        uint32_t w0 = (NEXT_U32);                                                                  \
        acc ^= w0;                                                                                 \
        if (__builtin_expect(w0 < thresh_2pct, 0)) {                                               \
            for (int k = 0; k < 15; ++k) acc ^= (NEXT_U32);                                        \
        }                                                                                          \
    }                                                                                              \
    timer_end(snap, sec_out, cyc_out);                                                             \
    g_sink ^= acc;                                                                                 \
}                                                                                                  \
static __attribute__((noinline)) void bench_discard_##TAG(                                         \
    uint64_t skip_z, size_t n_calls, double *sec_out, double *cyc_out) {                           \
    alignas(64) STATE_T eng;                                                                       \
    uint32_t acc = 0u;                                                                             \
    timer_snap_t snap = timer_begin();                                                             \
    for (size_t i = 0; i < n_calls; ++i) {                                                         \
        uint32_t key = 0xABCDEF01u + (uint32_t)i * 0x9E3779B9u;                                    \
        uint32_t addr_hi = (uint32_t)i;                                                            \
        INIT_STMT;                                                                                 \
        DISCARD_STMT;                                                                              \
        acc ^= (NEXT_U32);                                                                         \
    }                                                                                              \
    timer_end(snap, sec_out, cyc_out);                                                             \
    g_sink ^= acc;                                                                                 \
}

#define INSTANTIATE_ALL_SUITES(TAG, STATE_T, INIT_ENG, INIT_EP, NEXT_U32_ENG, NEXT_U32_FN, NEXT_U64_ENG, NEXT_F64_ENG, BULK_ENG, DISCARD_ENG) \
    DEFINE_OTF_BENCH(TAG, STATE_T, INIT_ENG, NEXT_U32_ENG)                                         \
    DEFINE_STREAM_BENCH(TAG, STATE_T, INIT_ENG, NEXT_U32_ENG, NEXT_U64_ENG, NEXT_F64_ENG, BULK_ENG)\
    DEFINE_MULTI_INST_BENCH(TAG, STATE_T, INIT_EP, NEXT_U32_FN)                                    \
    DEFINE_PHOTON_MC(TAG, STATE_T, INIT_ENG, NEXT_U32_ENG, DISCARD_ENG)

// 1-6: RA v3 Stateful Engine Candidates
INSTANTIATE_ALL_SUITES(v3_n256_q4, ra_v3_n256_q4_engine_t,
    ra_v3_n256_q4_engine_init(&eng, key, addr_hi), ra_v3_n256_q4_engine_init(ep, key, addr_hi),
    ra_v3_n256_q4_engine_next_u32(&eng), ra_v3_n256_q4_engine_next_u32,
    ra_v3_n256_q4_engine_next_u64(&eng), ra_v3_n256_q4_engine_next_double(&eng),
    ra_v3_n256_q4_engine_next(&eng, 4096u, buf4k), ra_v3_n256_q4_engine_discard(&eng, skip_z))

INSTANTIATE_ALL_SUITES(v3_n256_b256, ra_v3_n256_b256_engine_t,
    ra_v3_n256_b256_engine_init(&eng, key, addr_hi), ra_v3_n256_b256_engine_init(ep, key, addr_hi),
    ra_v3_n256_b256_engine_next_u32(&eng), ra_v3_n256_b256_engine_next_u32,
    ra_v3_n256_b256_engine_next_u64(&eng), ra_v3_n256_b256_engine_next_double(&eng),
    ra_v3_n256_b256_engine_next(&eng, 4096u, buf4k), ra_v3_n256_b256_engine_discard(&eng, skip_z))

INSTANTIATE_ALL_SUITES(v3_n32_q4, ra_v3_n32_q4_engine_t,
    ra_v3_n32_q4_engine_init(&eng, key, addr_hi), ra_v3_n32_q4_engine_init(ep, key, addr_hi),
    ra_v3_n32_q4_engine_next_u32(&eng), ra_v3_n32_q4_engine_next_u32,
    ra_v3_n32_q4_engine_next_u64(&eng), ra_v3_n32_q4_engine_next_double(&eng),
    ra_v3_n32_q4_engine_next(&eng, 4096u, buf4k), ra_v3_n32_q4_engine_discard(&eng, skip_z))

INSTANTIATE_ALL_SUITES(v3_n32_b32, ra_v3_n32_b32_engine_t,
    ra_v3_n32_b32_engine_init(&eng, key, addr_hi), ra_v3_n32_b32_engine_init(ep, key, addr_hi),
    ra_v3_n32_b32_engine_next_u32(&eng), ra_v3_n32_b32_engine_next_u32,
    ra_v3_n32_b32_engine_next_u64(&eng), ra_v3_n32_b32_engine_next_double(&eng),
    ra_v3_n32_b32_engine_next(&eng, 4096u, buf4k), ra_v3_n32_b32_engine_discard(&eng, skip_z))

INSTANTIATE_ALL_SUITES(v3_n4, ra_v3_n4_engine_t,
    ra_v3_n4_engine_init(&eng, key, addr_hi), ra_v3_n4_engine_init(ep, key, addr_hi),
    ra_v3_n4_engine_next_u32(&eng), ra_v3_n4_engine_next_u32,
    ra_v3_n4_engine_next_u64(&eng), ra_v3_n4_engine_next_double(&eng),
    ra_v3_n4_engine_next(&eng, 4096u, buf4k), ra_v3_n4_engine_discard(&eng, skip_z))

INSTANTIATE_ALL_SUITES(v3_n1, ra_v3_n1_engine_t,
    ra_v3_n1_engine_init(&eng, key, addr_hi), ra_v3_n1_engine_init(ep, key, addr_hi),
    ra_v3_n1_engine_next_u32(&eng), ra_v3_n1_engine_next_u32,
    ra_v3_n1_engine_next_u64(&eng), ra_v3_n1_engine_next_double(&eng),
    ra_v3_n1_engine_next(&eng, 4096u, buf4k), ra_v3_n1_engine_discard(&eng, skip_z))

// 7: Frozen Production RA v2 (`eng_v2_E2`, 3,520 B — opaque struct allocated via byte array of exact 3520 B!)
typedef struct __attribute__((aligned(64))) { uint8_t raw[3520]; } ra_v2_box_t;
static inline uint32_t ra_v2_box_next_u32(ra_v2_box_t *b) {
    return ra_core_engine_next_u32((ra_core_engine_t *)b);
}
INSTANTIATE_ALL_SUITES(v2_e2_n256, ra_v2_box_t,
    ra_core_engine_init((ra_core_engine_t *)&eng, key, addr_hi),
    ra_core_engine_init((ra_core_engine_t *)ep, key, addr_hi),
    ra_core_engine_next_u32((ra_core_engine_t *)&eng), ra_v2_box_next_u32,
    ra_core_engine_next_u64((ra_core_engine_t *)&eng),
    ra_core_engine_next_double((ra_core_engine_t *)&eng),
    ra_core_engine_next((ra_core_engine_t *)&eng, 4096u, buf4k),
    ra_core_engine_discard((ra_core_engine_t *)&eng, skip_z))

// 8-15: External KAT-Verified Competitors
INSTANTIATE_ALL_SUITES(philox10, eng_philox_t,
    eng_philox_init(&eng, key, addr_hi, 10u), eng_philox_init(ep, key, addr_hi, 10u),
    eng_philox_next_u32(&eng), eng_philox_next_u32,
    eng_philox_next_u64(&eng), eng_philox_next_double(&eng),
    eng_philox_next(&eng, 4096u, buf4k), eng_philox_discard(&eng, skip_z))

INSTANTIATE_ALL_SUITES(philox6, eng_philox_t,
    eng_philox_init(&eng, key, addr_hi, 6u), eng_philox_init(ep, key, addr_hi, 6u),
    eng_philox_next_u32(&eng), eng_philox_next_u32,
    eng_philox_next_u64(&eng), eng_philox_next_double(&eng),
    eng_philox_next(&eng, 4096u, buf4k), eng_philox_discard(&eng, skip_z))

INSTANTIATE_ALL_SUITES(chacha20, eng_chacha_t,
    eng_chacha_init(&eng, key, addr_hi, 20u), eng_chacha_init(ep, key, addr_hi, 20u),
    eng_chacha_next_u32(&eng), eng_chacha_next_u32,
    eng_chacha_next_u64(&eng), eng_chacha_next_double(&eng),
    eng_chacha_next(&eng, 4096u, buf4k), eng_chacha_discard(&eng, skip_z))

INSTANTIATE_ALL_SUITES(chacha8, eng_chacha_t,
    eng_chacha_init(&eng, key, addr_hi, 8u), eng_chacha_init(ep, key, addr_hi, 8u),
    eng_chacha_next_u32(&eng), eng_chacha_next_u32,
    eng_chacha_next_u64(&eng), eng_chacha_next_double(&eng),
    eng_chacha_next(&eng, 4096u, buf4k), eng_chacha_discard(&eng, skip_z))

INSTANTIATE_ALL_SUITES(sq32_r4, eng_sq32_t,
    eng_sq32_init(&eng, key, addr_hi, 4u), eng_sq32_init(ep, key, addr_hi, 4u),
    eng_sq32_next_u32(&eng), eng_sq32_next_u32,
    eng_sq32_next_u64(&eng), eng_sq32_next_double(&eng),
    eng_sq32_next(&eng, 4096u, buf4k), eng_sq32_discard(&eng, skip_z))

INSTANTIATE_ALL_SUITES(sq32_r3, eng_sq32_t,
    eng_sq32_init(&eng, key, addr_hi, 3u), eng_sq32_init(ep, key, addr_hi, 3u),
    eng_sq32_next_u32(&eng), eng_sq32_next_u32,
    eng_sq32_next_u64(&eng), eng_sq32_next_double(&eng),
    eng_sq32_next(&eng, 4096u, buf4k), eng_sq32_discard(&eng, skip_z))

INSTANTIATE_ALL_SUITES(pcg32, eng_pcg32_t,
    eng_pcg32_init(&eng, key, addr_hi), eng_pcg32_init(ep, key, addr_hi),
    eng_pcg32_next_u32(&eng), eng_pcg32_next_u32,
    eng_pcg32_next_u64(&eng), eng_pcg32_next_double(&eng),
    eng_pcg32_next(&eng, 4096u, buf4k), eng_pcg32_discard(&eng, skip_z))

INSTANTIATE_ALL_SUITES(xoshiro256ss, eng_xoshiro_t,
    eng_xoshiro_init(&eng, key, addr_hi), eng_xoshiro_init(ep, key, addr_hi),
    eng_xoshiro_next_u32(&eng), eng_xoshiro_next_u32,
    eng_xoshiro_next_u64(&eng), eng_xoshiro_next_double(&eng),
    eng_xoshiro_next(&eng, 4096u, buf4k), eng_xoshiro_discard(&eng, skip_z))

// Raw Stateless B3 Kernel Baseline Runners (to measure Stateful Abstraction Tax!)
static __attribute__((noinline)) void bench_raw_stateless(
    int which, size_t K, size_t n_streams, uint32_t *buf, double *sec_out, double *cyc_out) {
    uint32_t acc = 0u;
    timer_snap_t snap = timer_begin();
    for (size_t s = 0; s < n_streams; ++s) {
        uint32_t key = 0x9E3779B9u + (uint32_t)s * 0x85EBCA6Bu;
        uint32_t addr_hi = 0x20261222u ^ (uint32_t)(s >> 12);
        switch (which) {
            case 0: ra_v3_n256_q4_orbit_into(key, addr_hi, K, buf); break;
            case 1: ra_v3_n32_q4_orbit_into(key, addr_hi, K, buf); break;
            case 2: ra_v3_n4_orbit_into(key, addr_hi, K, buf); break;
            case 3: ra_v3_n1_orbit_into(key, addr_hi, K, buf); break;
            default: ra_core_orbit_into(key, addr_hi, K, buf); break;
        }
        acc ^= buf[0] ^ buf[K - 1u];
    }
    timer_end(snap, sec_out, cyc_out);
    g_sink ^= acc;
}

// =========================================================================
// Dispatch Table & CSV/Console Drivers
// =========================================================================

typedef struct {
    const char *name;
    const char *family;
    size_t      state_bytes;
    int         raw_ref_id; // 0:v3_256, 1:v3_32, 2:v3_4, 3:v3_1, 4:v2_256, -1:none
    void (*otf_fn)(size_t, size_t, double *, double *);
    void (*stream_fn)(int, size_t, uint32_t *, double *, double *);
    void (*multi_fn)(int, size_t, size_t, double *, double *);
    void (*photon_fn)(uint32_t, double, double *, double *, double *, double *, uint64_t *);
    void (*rare_fn)(uint32_t, double *, double *);
    void (*discard_fn)(uint64_t, size_t, double *, double *);
} engine_entry_t;

static engine_entry_t g_engines[] = {
    { "RA_V3_N256_Q4",   "RA_v3_2D",    sizeof(ra_v3_n256_q4_engine_t),   0, bench_otf_v3_n256_q4,   bench_stream_v3_n256_q4,   bench_multi_v3_n256_q4,   bench_photon_v3_n256_q4,   bench_rare_v3_n256_q4,   bench_discard_v3_n256_q4   },
    { "RA_V3_N256_B256", "RA_v3_2D",    sizeof(ra_v3_n256_b256_engine_t), 0, bench_otf_v3_n256_b256, bench_stream_v3_n256_b256, bench_multi_v3_n256_b256, bench_photon_v3_n256_b256, bench_rare_v3_n256_b256, bench_discard_v3_n256_b256 },
    { "RA_V3_N32_Q4",    "RA_v3_2D",    sizeof(ra_v3_n32_q4_engine_t),    1, bench_otf_v3_n32_q4,    bench_stream_v3_n32_q4,    bench_multi_v3_n32_q4,    bench_photon_v3_n32_q4,    bench_rare_v3_n32_q4,    bench_discard_v3_n32_q4    },
    { "RA_V3_N32_B32",   "RA_v3_2D",    sizeof(ra_v3_n32_b32_engine_t),   1, bench_otf_v3_n32_b32,   bench_stream_v3_n32_b32,   bench_multi_v3_n32_b32,   bench_photon_v3_n32_b32,   bench_rare_v3_n32_b32,   bench_discard_v3_n32_b32   },
    { "RA_V3_N4",        "RA_v3_2D",    sizeof(ra_v3_n4_engine_t),        2, bench_otf_v3_n4,        bench_stream_v3_n4,        bench_multi_v3_n4,        bench_photon_v3_n4,        bench_rare_v3_n4,        bench_discard_v3_n4        },
    { "RA_V3_N1",        "RA_v3_2D",    sizeof(ra_v3_n1_engine_t),        3, bench_otf_v3_n1,        bench_stream_v3_n1,        bench_multi_v3_n1,        bench_photon_v3_n1,        bench_rare_v3_n1,        bench_discard_v3_n1        },
    { "RA_V2_E2_N256",   "RA_v2_2D",    3520u,                            4, bench_otf_v2_e2_n256,   bench_stream_v2_e2_n256,   bench_multi_v2_e2_n256,   bench_photon_v2_e2_n256,   bench_rare_v2_e2_n256,   bench_discard_v2_e2_n256   },
    { "PHILOX4X32_10",   "CBRNG_Full",  sizeof(eng_philox_t),            -1, bench_otf_philox10,     bench_stream_philox10,     bench_multi_philox10,     bench_photon_philox10,     bench_rare_philox10,     bench_discard_philox10     },
    { "PHILOX4X32_6",    "CBRNG_Rmin",  sizeof(eng_philox_t),            -1, bench_otf_philox6,      bench_stream_philox6,      bench_multi_philox6,      bench_photon_philox6,      bench_rare_philox6,      bench_discard_philox6      },
    { "CHACHA20",        "CSPRNG_Full", sizeof(eng_chacha_t),            -1, bench_otf_chacha20,     bench_stream_chacha20,     bench_multi_chacha20,     bench_photon_chacha20,     bench_rare_chacha20,     bench_discard_chacha20     },
    { "CHACHA8",         "Stream_Fast", sizeof(eng_chacha_t),            -1, bench_otf_chacha8,      bench_stream_chacha8,      bench_multi_chacha8,      bench_photon_chacha8,      bench_rare_chacha8,      bench_discard_chacha8      },
    { "SQUARES32_4",     "CBRNG_Full",  sizeof(eng_sq32_t),              -1, bench_otf_sq32_r4,      bench_stream_sq32_r4,      bench_multi_sq32_r4,      bench_photon_sq32_r4,      bench_rare_sq32_r4,      bench_discard_sq32_r4      },
    { "SQUARES32_3",     "CBRNG_Rmin",  sizeof(eng_sq32_t),              -1, bench_otf_sq32_r3,      bench_stream_sq32_r3,      bench_multi_sq32_r3,      bench_photon_sq32_r3,      bench_rare_sq32_r3,      bench_discard_sq32_r3      },
    { "PCG32",           "State1D",     sizeof(eng_pcg32_t),             -1, bench_otf_pcg32,        bench_stream_pcg32,        bench_multi_pcg32,        bench_photon_pcg32,        bench_rare_pcg32,        bench_discard_pcg32        },
    { "XOSHIRO256SS",    "State1D",     sizeof(eng_xoshiro_t),           -1, bench_otf_xoshiro256ss, bench_stream_xoshiro256ss, bench_multi_xoshiro256ss, bench_photon_xoshiro256ss, bench_rare_xoshiro256ss, bench_discard_xoshiro256ss }
};
#define NUM_ENGINES ((int)(sizeof(g_engines) / sizeof(g_engines[0])))

// Extra microbench for fork() and save()+load() across RA engines
static void run_ra_lifecycle_ops(FILE *csv) {
    const size_t N_OPS = 500000u;
    double secs[REPS_MEDIAN], cycs[REPS_MEDIAN];

    // Macro for fork + save/load at Stage 1 (pos=8) and Stage 2 (pos=300)
#define BENCH_RA_LIFECYCLE(NAME, T, INIT, NEXT_U32, FORK, SAVE, LOAD, SZ) do { \
        T parent, child; uint8_t blob[4096]; \
        for (int r = 0; r < REPS_MEDIAN; ++r) { \
            INIT(&parent, 0x1234u, 0x5678u); \
            for (int w = 0; w < 8; ++w) (void)NEXT_U32(&parent); \
            uint32_t acc = 0u; \
            timer_snap_t sn = timer_begin(); \
            for (size_t i = 0; i < N_OPS; ++i) { \
                FORK(&parent, &child); \
                acc ^= NEXT_U32(&child); \
            } \
            timer_end(sn, &secs[r], &cycs[r]); \
            g_sink ^= acc; \
        } \
        double cp_fork = median_of(cycs, REPS_MEDIAN) / (double)N_OPS; \
        double ns_fork = (median_of(secs, REPS_MEDIAN) * 1e9) / (double)N_OPS; \
        fprintf(csv, "fork_plus_1word,%s,%zu,%.2f,%.2f,0\n", NAME, (size_t)(SZ), cp_fork, ns_fork); \
        for (int stg = 1; stg <= 2; ++stg) { \
            int pre = (stg == 1) ? 8 : 300; \
            for (int r = 0; r < REPS_MEDIAN; ++r) { \
                INIT(&parent, 0x1234u, 0x5678u); \
                for (int w = 0; w < pre; ++w) (void)NEXT_U32(&parent); \
                uint32_t acc = 0u; \
                timer_snap_t sn = timer_begin(); \
                for (size_t i = 0; i < N_OPS; ++i) { \
                    SAVE(&parent, blob); \
                    (void)LOAD(&child, blob); \
                    acc ^= NEXT_U32(&child); \
                } \
                timer_end(sn, &secs[r], &cycs[r]); \
                g_sink ^= acc; \
            } \
            double cp_sl = median_of(cycs, REPS_MEDIAN) / (double)N_OPS; \
            double ns_sl = (median_of(secs, REPS_MEDIAN) * 1e9) / (double)N_OPS; \
            fprintf(csv, "saveload_stage%d,%s,%zu,%.2f,%.2f,0\n", stg, NAME, (size_t)(SZ), cp_sl, ns_sl); \
            printf("  %-16s | fork+k1=%6.1f cyc (%5.1f ns) [stg=%d save+load+1w=%6.1f cyc (%5.1f ns)]\n", \
                   NAME, cp_fork, ns_fork, stg, cp_sl, ns_sl); \
        } \
    } while (0)

    printf("\n=== [Suite 4D] RA Engine Lifecycle Operations (fork+1w, save+load+1w) ===\n");
    BENCH_RA_LIFECYCLE("RA_V3_N256_Q4",   ra_v3_n256_q4_engine_t,   ra_v3_n256_q4_engine_init,   ra_v3_n256_q4_engine_next_u32,   ra_v3_n256_q4_engine_fork,   ra_v3_n256_q4_engine_save,   ra_v3_n256_q4_engine_load,   sizeof(ra_v3_n256_q4_engine_t));
    BENCH_RA_LIFECYCLE("RA_V3_N256_B256", ra_v3_n256_b256_engine_t, ra_v3_n256_b256_engine_init, ra_v3_n256_b256_engine_next_u32, ra_v3_n256_b256_engine_fork, ra_v3_n256_b256_engine_save, ra_v3_n256_b256_engine_load, sizeof(ra_v3_n256_b256_engine_t));
    BENCH_RA_LIFECYCLE("RA_V3_N32_Q4",    ra_v3_n32_q4_engine_t,    ra_v3_n32_q4_engine_init,    ra_v3_n32_q4_engine_next_u32,    ra_v3_n32_q4_engine_fork,    ra_v3_n32_q4_engine_save,    ra_v3_n32_q4_engine_load,    sizeof(ra_v3_n32_q4_engine_t));
    BENCH_RA_LIFECYCLE("RA_V3_N4",        ra_v3_n4_engine_t,        ra_v3_n4_engine_init,        ra_v3_n4_engine_next_u32,        ra_v3_n4_engine_fork,        ra_v3_n4_engine_save,        ra_v3_n4_engine_load,        sizeof(ra_v3_n4_engine_t));
    BENCH_RA_LIFECYCLE("RA_V3_N1",        ra_v3_n1_engine_t,        ra_v3_n1_engine_init,        ra_v3_n1_engine_next_u32,        ra_v3_n1_engine_fork,        ra_v3_n1_engine_save,        ra_v3_n1_engine_load,        sizeof(ra_v3_n1_engine_t));
    {
        ra_core_engine_t *p2 = ra_core_engine_alloc();
        ra_core_engine_t *c2 = ra_core_engine_alloc();
        uint8_t blob[4096];
        for (int r = 0; r < REPS_MEDIAN; ++r) {
            ra_core_engine_init(p2, 0x1234u, 0x5678u);
            for (int w = 0; w < 8; ++w) (void)ra_core_engine_next_u32(p2);
            uint32_t acc = 0u;
            timer_snap_t sn = timer_begin();
            for (size_t i = 0; i < N_OPS; ++i) {
                ra_core_engine_fork(p2, c2);
                acc ^= ra_core_engine_next_u32(c2);
            }
            timer_end(sn, &secs[r], &cycs[r]);
            g_sink ^= acc;
        }
        double cp_fork = median_of(cycs, REPS_MEDIAN) / (double)N_OPS;
        double ns_fork = (median_of(secs, REPS_MEDIAN) * 1e9) / (double)N_OPS;
        fprintf(csv, "fork_plus_1word,RA_V2_E2_N256,3520,%.2f,%.2f,0\n", cp_fork, ns_fork);
        for (int stg = 1; stg <= 2; ++stg) {
            int pre = (stg == 1) ? 8 : 300;
            for (int r = 0; r < REPS_MEDIAN; ++r) {
                ra_core_engine_init(p2, 0x1234u, 0x5678u);
                for (int w = 0; w < pre; ++w) (void)ra_core_engine_next_u32(p2);
                uint32_t acc = 0u;
                timer_snap_t sn = timer_begin();
                for (size_t i = 0; i < N_OPS; ++i) {
                    ra_core_engine_save(p2, blob);
                    (void)ra_core_engine_load(c2, blob);
                    acc ^= ra_core_engine_next_u32(c2);
                }
                timer_end(sn, &secs[r], &cycs[r]);
                g_sink ^= acc;
            }
            double cp_sl = median_of(cycs, REPS_MEDIAN) / (double)N_OPS;
            double ns_sl = (median_of(secs, REPS_MEDIAN) * 1e9) / (double)N_OPS;
            fprintf(csv, "saveload_stage%d,RA_V2_E2_N256,3520,%.2f,%.2f,0\n", stg, cp_sl, ns_sl);
            printf("  %-16s | fork+k1=%6.1f cyc (%5.1f ns) [stg=%d save+load+1w=%6.1f cyc (%5.1f ns)]\n",
                   "RA_V2_E2_N256", cp_fork, ns_fork, stg, cp_sl, ns_sl);
        }
        ra_core_engine_free(p2);
        ra_core_engine_free(c2);
    }
}

int main(void) {
    if (ra_core_engine_struct_size() != 3520u) {
        fprintf(stderr, "FATAL: frozen v2 sizeof(ra_core_engine_t)=%zu != 3520!\n", ra_core_engine_struct_size());
        return 1;
    }
    pmu_init();
    printf("=== Post-B2 Comprehensive Stateful Engine & Multi-Workload Benchmark ===\n");
    printf("PMU HW_CPU_CYCLES: %s | Median of %d interleaved rounds\n",
           g_pmu.has_pmu ? "ACTIVE" : "FALLBACK_RDTSCP", REPS_MEDIAN);
    printf("Engine State Sizes:\n");
    for (int e = 0; e < NUM_ENGINES; ++e) {
        printf("  %-16s (%-11s) : %4zu B (%.2f cache lines)\n",
               g_engines[e].name, g_engines[e].family, g_engines[e].state_bytes,
               (double)g_engines[e].state_bytes / 64.0);
    }

    // Warmup CPU frequency (~80 ms)
    {
        alignas(64) ra_v3_n256_q4_engine_t w;
        ra_v3_n256_q4_engine_init(&w, 1u, 2u);
        uint32_t acc = 0u;
        for (int i = 0; i < 8000000; ++i) acc ^= ra_v3_n256_q4_engine_next_u32(&w);
        g_sink ^= acc;
    }

    // ---------------------------------------------------------------------
    // Suite 1: Stateful OTF init + K draws (vs Competitors & Raw Stateless)
    // ---------------------------------------------------------------------
    static const size_t ks[] = { 1, 2, 4, 8, 16, 31, 32, 64, 255, 256, 1024, 4096 };
    const int n_ks = (int)(sizeof(ks) / sizeof(ks[0]));
    FILE *f_otf = fopen("post_b2_otf_k.csv", "w");
    fprintf(f_otf, "K,engine,family,state_bytes,cyc_per_word,mib_per_s,ns_per_stream,raw_stateless_cpw,abstraction_tax_pct\n");

    uint32_t *raw_buf = (uint32_t *)malloc(4096u * sizeof(uint32_t));
    printf("\n=== [Suite 1] Stateful OTF `init + K * next_u32()` (cyc/word | MiB/s) ===\n");
    for (int ki = 0; ki < n_ks; ++ki) {
        size_t K = ks[ki];
        size_t target_words = (K <= 4u) ? 500000u : (K <= 32u ? 1500000u : 4000000u);
        size_t n_streams = target_words / K;
        if (n_streams < 500u) n_streams = 500u;
        double tot_w = (double)n_streams * (double)K;

        double raw_cpw[5] = { 0 };
        for (int rw = 0; rw < 5; ++rw) {
            double rsec[REPS_MEDIAN], rcyc[REPS_MEDIAN];
            for (int r = 0; r < REPS_MEDIAN; ++r) {
                bench_raw_stateless(rw, K, n_streams, raw_buf, &rsec[r], &rcyc[r]);
            }
            raw_cpw[rw] = median_of(rcyc, REPS_MEDIAN) / tot_w;
        }

        double secs[ NUM_ENGINES ][ REPS_MEDIAN ];
        double cycs[ NUM_ENGINES ][ REPS_MEDIAN ];
        for (int r = 0; r < REPS_MEDIAN; ++r) {
            for (int e = 0; e < NUM_ENGINES; ++e) {
                g_engines[e].otf_fn(K, n_streams, &secs[e][r], &cycs[e][r]);
            }
        }
        printf("--- K = %4zu ---\n", K);
        for (int e = 0; e < NUM_ENGINES; ++e) {
            double med_s = median_of(secs[e], REPS_MEDIAN);
            double med_c = median_of(cycs[e], REPS_MEDIAN);
            double cpw   = med_c / tot_w;
            double mibs  = (tot_w * 4.0 / (1024.0 * 1024.0)) / med_s;
            double ns_st = (med_s * 1e9) / (double)n_streams;
            int rid = g_engines[e].raw_ref_id;
            double rcpw = (rid >= 0) ? raw_cpw[rid] : 0.0;
            double tax  = (rid >= 0 && rcpw > 0.0) ? ((cpw - rcpw) / rcpw * 100.0) : 0.0;
            fprintf(f_otf, "%zu,%s,%s,%zu,%.4f,%.2f,%.2f,%.4f,%.2f\n",
                    K, g_engines[e].name, g_engines[e].family, g_engines[e].state_bytes,
                    cpw, mibs, ns_st, rcpw, tax);
            if (K == 1u || K == 8u || K == 31u || K == 255u || K == 256u || K == 1024u) {
                if (rid >= 0) {
                    printf("  %-16s : %6.2f cyc/w (%7.1f MiB/s) [raw=%5.2f cyc/w, tax=%+5.1f%%]\n",
                           g_engines[e].name, cpw, mibs, rcpw, tax);
                } else {
                    printf("  %-16s : %6.2f cyc/w (%7.1f MiB/s)\n",
                           g_engines[e].name, cpw, mibs);
                }
            }
        }
    }
    fclose(f_otf);

    // ---------------------------------------------------------------------
    // Suite 2: Continuous Stream API Throughput (u32, u64, double, bulk 4096)
    // ---------------------------------------------------------------------
    FILE *f_str = fopen("post_b2_stream_api.csv", "w");
    fprintf(f_str, "api_mode,engine,family,state_bytes,cyc_per_word,mib_per_s\n");
    static const char *const api_names[4] = { "next_u32", "next_u64", "next_double", "next_bulk4096" };
    const size_t STREAM_WORDS = 4096u * 2048u; // 8,388,608 words (32 MiB per trial)

    printf("\n=== [Suite 2] Continuous Stream Throughput (32 MiB / round) ===\n");
    for (int m = 0; m < 4; ++m) {
        double secs[NUM_ENGINES][REPS_MEDIAN];
        double cycs[NUM_ENGINES][REPS_MEDIAN];
        for (int r = 0; r < REPS_MEDIAN; ++r) {
            for (int e = 0; e < NUM_ENGINES; ++e) {
                g_engines[e].stream_fn(m, STREAM_WORDS, raw_buf, &secs[e][r], &cycs[e][r]);
            }
        }
        printf("--- API: %s ---\n", api_names[m]);
        for (int e = 0; e < NUM_ENGINES; ++e) {
            double med_s = median_of(secs[e], REPS_MEDIAN);
            double med_c = median_of(cycs[e], REPS_MEDIAN);
            double cpw   = med_c / (double)STREAM_WORDS;
            double mibs  = ((double)STREAM_WORDS * 4.0 / (1024.0 * 1024.0)) / med_s;
            fprintf(f_str, "%s,%s,%s,%zu,%.4f,%.2f\n",
                    api_names[m], g_engines[e].name, g_engines[e].family,
                    g_engines[e].state_bytes, cpw, mibs);
            printf("  %-16s : %5.2f cyc/w (%8.1f MiB/s)\n", g_engines[e].name, cpw, mibs);
        }
    }
    fclose(f_str);

    // ---------------------------------------------------------------------
    // Suite 3: Multi-Instance Active Working-Set L1/L2 Cache Pressure
    // ---------------------------------------------------------------------
    FILE *f_mi = fopen("post_b2_multi_inst.csv", "w");
    fprintf(f_mi, "stage_mode,m_instances,working_set_bytes,engine,family,state_bytes,cyc_per_word,mib_per_s\n");
    static const size_t m_list[] = { 1, 8, 16, 32, 64, 256, 1024 };
    const int n_ml = (int)(sizeof(m_list) / sizeof(m_list[0]));
    const size_t MI_DRAWS = 2u * 1024u * 1024u; // 2M draws per round

    printf("\n=== [Suite 3] Multi-Instance Active Generator Cache Pressure (Stage-2 Steady Round-Robin) ===\n");
    for (int sm = 0; sm <= 1; ++sm) {
        const char *sm_name = (sm == 0) ? "stage1_otf16" : "stage2_steady";
        for (int mi = 0; mi < n_ml; ++mi) {
            size_t M_inst = m_list[mi];
            double secs[NUM_ENGINES][REPS_MEDIAN];
            double cycs[NUM_ENGINES][REPS_MEDIAN];
            for (int r = 0; r < REPS_MEDIAN; ++r) {
                for (int e = 0; e < NUM_ENGINES; ++e) {
                    g_engines[e].multi_fn(sm, M_inst, MI_DRAWS, &secs[e][r], &cycs[e][r]);
                }
            }
            if (sm == 1 && (M_inst == 1u || M_inst == 16u || M_inst == 32u || M_inst == 256u || M_inst == 1024u)) {
                printf("--- %s | M_inst = %4zu ---\n", sm_name, M_inst);
            }
            for (int e = 0; e < NUM_ENGINES; ++e) {
                double med_s = median_of(secs[e], REPS_MEDIAN);
                double med_c = median_of(cycs[e], REPS_MEDIAN);
                double cpw   = med_c / (double)MI_DRAWS;
                double mibs  = ((double)MI_DRAWS * 4.0 / (1024.0 * 1024.0)) / med_s;
                size_t ws_b  = M_inst * g_engines[e].state_bytes;
                fprintf(f_mi, "%s,%zu,%zu,%s,%s,%zu,%.4f,%.2f\n",
                        sm_name, M_inst, ws_b, g_engines[e].name, g_engines[e].family,
                        g_engines[e].state_bytes, cpw, mibs);
                if (sm == 1 && (M_inst == 1u || M_inst == 32u || M_inst == 256u || M_inst == 1024u)) {
                    printf("  %-16s (WS=%7.1f KiB) : %6.2f cyc/w (%7.1f MiB/s)\n",
                           g_engines[e].name, (double)ws_b / 1024.0, cpw, mibs);
                }
            }
        }
    }
    fclose(f_mi);

    // ---------------------------------------------------------------------
    // Suite 4: Real Simulation Workloads (Photon MC, Rare-Event MC, Discard, Fork/SaveLoad)
    // ---------------------------------------------------------------------
    FILE *f_wk = fopen("post_b2_workloads.csv", "w");
    fprintf(f_wk, "workload,engine,state_bytes,cyc_per_unit,ns_per_unit,extra_metric\n");

    static const double prejs[3] = { 0.50, 0.80, 0.90 };
    const uint32_t N_PHOTONS = 300000u;
    printf("\n=== [Suite 4A] Photon Transport Monte Carlo (%u particles/round) ===\n", N_PHOTONS);
    for (int pi = 0; pi < 3; ++pi) {
        double pr = prejs[pi];
        double secs[NUM_ENGINES][REPS_MEDIAN], cycs[NUM_ENGINES][REPS_MEDIAN];
        double refl[NUM_ENGINES], trans[NUM_ENGINES];
        uint64_t words[NUM_ENGINES];
        for (int r = 0; r < REPS_MEDIAN; ++r) {
            for (int e = 0; e < NUM_ENGINES; ++e) {
                g_engines[e].photon_fn(N_PHOTONS, pr, &secs[e][r], &cycs[e][r], &refl[e], &trans[e], &words[e]);
            }
        }
        char wname[32];
        snprintf(wname, sizeof(wname), "photon_mc_p%.0f", pr * 100.0);
        printf("--- %s (avg %.2f words/particle) ---\n", wname, (double)words[0] / (double)N_PHOTONS);
        for (int e = 0; e < NUM_ENGINES; ++e) {
            double med_s = median_of(secs[e], REPS_MEDIAN);
            double med_c = median_of(cycs[e], REPS_MEDIAN);
            double cpp   = med_c / (double)N_PHOTONS;
            double nsp   = (med_s * 1e9) / (double)N_PHOTONS;
            fprintf(f_wk, "%s,%s,%zu,%.2f,%.2f,%.6f\n",
                    wname, g_engines[e].name, g_engines[e].state_bytes, cpp, nsp, refl[e] + trans[e]);
            printf("  %-16s : %7.1f cyc/particle (%6.1f ns/part) | R=%.5f T=%.5f\n",
                   g_engines[e].name, cpp, nsp, refl[e], trans[e]);
        }
    }

    const uint32_t N_RARE = 2000000u;
    printf("\n=== [Suite 4B] Rare-Event Trigger MC (P_reject=0.98: 98%% K=1, 2%% K=16, %u events) ===\n", N_RARE);
    {
        double secs[NUM_ENGINES][REPS_MEDIAN], cycs[NUM_ENGINES][REPS_MEDIAN];
        for (int r = 0; r < REPS_MEDIAN; ++r) {
            for (int e = 0; e < NUM_ENGINES; ++e) {
                g_engines[e].rare_fn(N_RARE, &secs[e][r], &cycs[e][r]);
            }
        }
        for (int e = 0; e < NUM_ENGINES; ++e) {
            double med_s = median_of(secs[e], REPS_MEDIAN);
            double med_c = median_of(cycs[e], REPS_MEDIAN);
            double cpe   = med_c / (double)N_RARE;
            double nse   = (med_s * 1e9) / (double)N_RARE;
            fprintf(f_wk, "rare_event_p98,%s,%zu,%.2f,%.2f,0\n",
                    g_engines[e].name, g_engines[e].state_bytes, cpe, nse);
            printf("  %-16s : %6.2f cyc/event (%5.2f ns/event)\n", g_engines[e].name, cpe, nse);
        }
    }

    static const uint64_t disc_zs[3] = { 16ULL, 255ULL, 1024ULL };
    printf("\n=== [Suite 4C] `init + discard(z) + next_u32` Latency ===\n");
    for (int dzi = 0; dzi < 3; ++dzi) {
        uint64_t dz = disc_zs[dzi];
        size_t n_calls = (dz <= 255ULL) ? 200000u : 80000u;
        double secs[NUM_ENGINES][REPS_MEDIAN], cycs[NUM_ENGINES][REPS_MEDIAN];
        for (int r = 0; r < REPS_MEDIAN; ++r) {
            for (int e = 0; e < NUM_ENGINES; ++e) {
                g_engines[e].discard_fn(dz, n_calls, &secs[e][r], &cycs[e][r]);
            }
        }
        char dname[32];
        snprintf(dname, sizeof(dname), "discard_%llu", (unsigned long long)dz);
        printf("--- %s ---\n", dname);
        for (int e = 0; e < NUM_ENGINES; ++e) {
            double med_s = median_of(secs[e], REPS_MEDIAN);
            double med_c = median_of(cycs[e], REPS_MEDIAN);
            double cpc   = med_c / (double)n_calls;
            double nsc   = (med_s * 1e9) / (double)n_calls;
            fprintf(f_wk, "%s,%s,%zu,%.2f,%.2f,0\n",
                    dname, g_engines[e].name, g_engines[e].state_bytes, cpc, nsc);
            printf("  %-16s : %7.1f cyc/call (%6.1f ns/call)\n", g_engines[e].name, cpc, nsc);
        }
    }

    run_ra_lifecycle_ops(f_wk);

    fclose(f_wk);
    free(raw_buf);
    pmu_close();
    printf("\nAll Post-B2 CSV artifacts written. (sink=%016llx)\n", (unsigned long long)g_sink);
    return 0;
}
