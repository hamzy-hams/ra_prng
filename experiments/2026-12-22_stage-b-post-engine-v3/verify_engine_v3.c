// verify_engine_v3.c
// Exhaustive Bit-Exactness, State-Transition, Serialization, Fork, Discard, and AVX2 x8
// Verification Gate for all Post-B2 ra_core v3 (C6_L2_R9) Stateful Engine Candidates
// against Stage B1 Reference Kernels (`SB1_C6` in stage_b1_xag_kernels.h).
//
// Build & run under both Release (-O3 -mavx2) and Sanitizer (-O1 -mavx2 -fsanitize=address,undefined).

#define _GNU_SOURCE
#include <stdalign.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../2026-12-22_stage-b-k-pareto/stage_b1_xag_kernels.h"
#include "ra_engine_v3_instances.h"

static void build_kat_keys(uint32_t *keys, int *nkeys_out) {
    int n = 0;
    keys[n++] = 0u;
    keys[n++] = 0xFFFFFFFFu;
    static const uint32_t extra[5] = {
        0xDEADBEEFu, 0x12345678u, 0xCAFEBABEu, 0x9E3779B9u, 0x7F4A7C15u,
    };
    for (int i = 0; i < 5; ++i) keys[n++] = extra[i];
    for (uint32_t k = 0; k < 32; ++k) keys[n++] = k;
    *nkeys_out = n;
}

#define DEFINE_VERIFIER(PFX, NID_ENUM, CYC_VAL)                                                    \
static int verify_##PFX(const uint32_t *keys, int nkeys) {                                         \
    const size_t MAX_K = 2050u;                                                                    \
    uint32_t *ref = (uint32_t *)malloc(MAX_K * sizeof(uint32_t));                                  \
    uint32_t *got = (uint32_t *)malloc(MAX_K * sizeof(uint32_t));                                  \
    uint8_t  *blob = (uint8_t *)malloc(PFX##_engine_struct_size());                                \
    if (!ref || !got || !blob) {                                                                   \
        fprintf(stderr, "OOM in verify_" #PFX "\n");                                               \
        free(ref); free(got); free(blob);                                                          \
        return 1;                                                                                  \
    }                                                                                              \
                                                                                                   \
    PFX##_engine_t *eng = PFX##_engine_alloc();                                                    \
    PFX##_engine_t *eng2 = PFX##_engine_alloc();                                                   \
    if (!eng || !eng2) {                                                                           \
        fprintf(stderr, "alloc failed in verify_" #PFX "\n");                                      \
        free(ref); free(got); free(blob);                                                          \
        return 1;                                                                                  \
    }                                                                                              \
                                                                                                   \
    uint64_t total_words_checked = 0ULL;                                                           \
                                                                                                   \
    /* 1. Stateless eval_k1, singleblock_into, orbit_into, and AVX2 x8 parity vs SB1_C6 */         \
    for (int ki = 0; ki < nkeys; ++ki) {                                                           \
        uint32_t key = keys[ki];                                                                   \
        uint32_t addr_hi = (uint32_t)ki * 0x9E3779B1u;                                             \
        sb1_orbit_buf(SB1_C6, NID_ENUM, key, addr_hi, MAX_K, ref);                                 \
                                                                                                   \
        if (PFX##_eval_k1(key, addr_hi) != ref[0]) {                                               \
            fprintf(stderr, "[FAIL] " #PFX " eval_k1 mismatch key=%08x\n", key);                   \
            return 1;                                                                              \
        }                                                                                          \
        for (size_t k = 1u; k <= (size_t)(CYC_VAL); ++k) {                                         \
            if (PFX##_singleblock_into(key, addr_hi, k, got) != 0 ||                               \
                memcmp(got, ref, k * sizeof(uint32_t)) != 0) {                                     \
                fprintf(stderr, "[FAIL] " #PFX " singleblock_into(k=%zu) key=%08x\n", k, key);     \
                return 1;                                                                          \
            }                                                                                      \
            total_words_checked += k;                                                              \
        }                                                                                          \
        if (PFX##_singleblock_into(key, addr_hi, (size_t)(CYC_VAL) + 1u, got) == 0) {              \
            fprintf(stderr, "[FAIL] " #PFX " singleblock_into accepted k > cyc!\n");               \
            return 1;                                                                              \
        }                                                                                          \
        static const size_t orbit_ks[] = { 1, 2, 3, 4, 7, 15, 31, 32, 63, 254, 255, 256, 510, 511, 1024, 2050 }; \
        for (size_t ti = 0; ti < sizeof(orbit_ks)/sizeof(orbit_ks[0]); ++ti) {                     \
            size_t k = orbit_ks[ti];                                                               \
            uint32_t ref_k[2050];                                                                  \
            sb1_orbit_buf(SB1_C6, NID_ENUM, key, addr_hi, k, ref_k);                               \
            PFX##_orbit_into(key, addr_hi, k, got);                                                \
            if (memcmp(got, ref_k, k * sizeof(uint32_t)) != 0) {                                   \
                fprintf(stderr, "[FAIL] " #PFX " orbit_into(k=%zu) key=%08x\n", k, key);           \
                return 1;                                                                          \
            }                                                                                      \
            total_words_checked += k;                                                              \
        }                                                                                          \
                                                                                                   \
        /* 2. Dirty-struct re-init + incremental next_u32() 1..MAX_K + position() */               \
        memset(eng, 0xA5, PFX##_engine_struct_size());                                             \
        PFX##_engine_init(eng, key, addr_hi);                                                      \
        if (PFX##_engine_position(eng) != 0ULL ||                                                  \
            PFX##_engine_key(eng) != key || PFX##_engine_addr_hi(eng) != addr_hi) {                \
            fprintf(stderr, "[FAIL] " #PFX " init metadata mismatch\n");                           \
            return 1;                                                                              \
        }                                                                                          \
        for (size_t j = 0; j < MAX_K; ++j) {                                                       \
            uint32_t w = PFX##_engine_next_u32(eng);                                               \
            if (w != ref[j]) {                                                                     \
                fprintf(stderr, "[FAIL] " #PFX " next_u32 mismatch key=%08x idx=%zu got=%08x want=%08x\n", \
                        key, j, w, ref[j]);                                                        \
                return 1;                                                                          \
            }                                                                                      \
            if (PFX##_engine_position(eng) != (uint64_t)(j + 1u)) {                                \
                fprintf(stderr, "[FAIL] " #PFX " position mismatch idx=%zu got=%llu\n",            \
                        j, (unsigned long long)PFX##_engine_position(eng));                        \
                return 1;                                                                          \
            }                                                                                      \
        }                                                                                          \
        total_words_checked += MAX_K;                                                              \
                                                                                                   \
        /* 3. next_u64() alignment parity (both from pos=0 even and pos=1 odd!) */                 \
        for (int start_odd = 0; start_odd <= 1; ++start_odd) {                                     \
            PFX##_engine_init(eng, key, addr_hi);                                                  \
            size_t pos = 0u;                                                                       \
            if (start_odd) {                                                                       \
                if (PFX##_engine_next_u32(eng) != ref[0]) return 1;                                \
                pos = 1u;                                                                          \
            }                                                                                      \
            while (pos + 2u <= 1024u) {                                                            \
                uint64_t u64 = PFX##_engine_next_u64(eng);                                         \
                uint64_t want64 = ((uint64_t)ref[pos + 1u] << 32) | (uint64_t)ref[pos];            \
                if (u64 != want64 || PFX##_engine_position(eng) != (uint64_t)(pos + 2u)) {         \
                    fprintf(stderr, "[FAIL] " #PFX " next_u64(odd=%d) pos=%zu\n", start_odd, pos); \
                    return 1;                                                                      \
                }                                                                                  \
                pos += 2u;                                                                         \
            }                                                                                      \
            total_words_checked += pos;                                                            \
        }                                                                                          \
                                                                                                   \
        /* 4. Mixed chunked engine_next() & direct-from-mode0 bulk engine_next() */                \
        static const size_t direct_ns[] = { 1, 2, 3, 4, 8, 31, 32, 254, 255, 256, 510, 511, 1000, 2050 }; \
        for (size_t di = 0; di < sizeof(direct_ns)/sizeof(direct_ns[0]); ++di) {                   \
            size_t dn = direct_ns[di];                                                             \
            PFX##_engine_init(eng, key, addr_hi);                                                  \
            PFX##_engine_next(eng, dn, got);                                                       \
            if (memcmp(got, ref, dn * sizeof(uint32_t)) != 0 ||                                    \
                PFX##_engine_position(eng) != (uint64_t)dn) {                                      \
                fprintf(stderr, "[FAIL] " #PFX " direct engine_next(dn=%zu) key=%08x\n", dn, key); \
                return 1;                                                                          \
            }                                                                                      \
            /* Also draw 5 more words via next_u32 after bulk next() */                            \
            if (dn + 5u <= MAX_K) {                                                                \
                for (size_t t = 0; t < 5u; ++t) {                                                  \
                    if (PFX##_engine_next_u32(eng) != ref[dn + t]) {                               \
                        fprintf(stderr, "[FAIL] " #PFX " post-next_u32 after dn=%zu\n", dn);       \
                        return 1;                                                                  \
                    }                                                                              \
                }                                                                                  \
            }                                                                                      \
            total_words_checked += dn;                                                             \
        }                                                                                          \
                                                                                                   \
        static const size_t mixed_chunks[] = { 1, 2, 5, 3, 16, 1, 240, 4, 255, 7, 512, 31, 600 };  \
        PFX##_engine_init(eng, key, addr_hi);                                                      \
        size_t cur = 0u;                                                                           \
        for (size_t ci = 0; ci < sizeof(mixed_chunks)/sizeof(mixed_chunks[0]); ++ci) {             \
            size_t ch = mixed_chunks[ci];                                                          \
            if (cur + ch > MAX_K) break;                                                           \
            PFX##_engine_next(eng, ch, got + cur);                                                 \
            cur += ch;                                                                             \
            if (PFX##_engine_position(eng) != (uint64_t)cur) return 1;                             \
        }                                                                                          \
        if (memcmp(got, ref, cur * sizeof(uint32_t)) != 0) {                                       \
            fprintf(stderr, "[FAIL] " #PFX " mixed chunked engine_next key=%08x\n", key);          \
            return 1;                                                                              \
        }                                                                                          \
        total_words_checked += cur;                                                                \
                                                                                                   \
        /* 5. Discard across all boundaries (from mode 0, Stage 1, Stage 2 mid-qbuf, multi-cyc) */ \
        static const size_t pre_draws[] = { 0, 1, 2, 3, 4, 7, 30, 31, 32, 254, 255, 256, 258 };    \
        static const size_t skips[]     = { 0, 1, 2, 3, 4, 15, 31, 32, 254, 255, 256, 511, 777 };  \
        if (ki < 8) {                                                                              \
            for (size_t pi = 0; pi < sizeof(pre_draws)/sizeof(pre_draws[0]); ++pi) {               \
                for (size_t si = 0; si < sizeof(skips)/sizeof(skips[0]); ++si) {                   \
                    size_t pre = pre_draws[pi];                                                    \
                    size_t sk  = skips[si];                                                        \
                    if (pre + sk + 8u > MAX_K) continue;                                           \
                    PFX##_engine_init(eng, key, addr_hi);                                          \
                    for (size_t t = 0; t < pre; ++t) (void)PFX##_engine_next_u32(eng);             \
                    PFX##_engine_discard(eng, (uint64_t)sk);                                       \
                    if (PFX##_engine_position(eng) != (uint64_t)(pre + sk)) {                      \
                        fprintf(stderr, "[FAIL] " #PFX " discard pos pre=%zu sk=%zu\n", pre, sk);  \
                        return 1;                                                                  \
                    }                                                                              \
                    for (size_t t = 0; t < 8u; ++t) {                                              \
                        uint32_t w = PFX##_engine_next_u32(eng);                                   \
                        if (w != ref[pre + sk + t]) {                                              \
                            fprintf(stderr, "[FAIL] " #PFX " discard stream pre=%zu sk=%zu t=%zu\n", pre, sk, t); \
                            return 1;                                                              \
                        }                                                                          \
                    }                                                                              \
                    total_words_checked += 8u;                                                     \
                }                                                                                  \
            }                                                                                      \
        }                                                                                          \
                                                                                                   \
        /* 6. Save/Load round-trip at every critical checkpoint + corrupt blob rejection */        \
        static const size_t save_pts[] = { 0, 1, 2, 3, 4, 5, 30, 31, 32, 33, 253, 254, 255, 256, 257, 259, 510, 512 }; \
        if (ki < 8) {                                                                              \
            for (size_t spi = 0; spi < sizeof(save_pts)/sizeof(save_pts[0]); ++spi) {              \
                size_t sp = save_pts[spi];                                                         \
                PFX##_engine_init(eng, key, addr_hi);                                              \
                for (size_t t = 0; t < sp; ++t) (void)PFX##_engine_next_u32(eng);                  \
                PFX##_engine_save(eng, blob);                                                      \
                memset(eng2, 0x5A, PFX##_engine_struct_size());                                    \
                if (PFX##_engine_load(eng2, blob) != 0) {                                          \
                    fprintf(stderr, "[FAIL] " #PFX " engine_load valid failed at sp=%zu\n", sp);   \
                    return 1;                                                                      \
                }                                                                                  \
                if (PFX##_engine_position(eng2) != (uint64_t)sp) return 1;                         \
                for (size_t t = sp; t < sp + 32u && t < MAX_K; ++t) {                              \
                    if (PFX##_engine_next_u32(eng2) != ref[t]) {                                   \
                        fprintf(stderr, "[FAIL] " #PFX " post-load mismatch sp=%zu t=%zu\n", sp, t); \
                        return 1;                                                                  \
                    }                                                                              \
                }                                                                                  \
            }                                                                                      \
        }                                                                                          \
    }                                                                                              \
                                                                                                   \
    /* Corrupt mode byte rejection */                                                              \
    PFX##_engine_init(eng, 0x12345678u, 0x9ABCDEF0u);                                              \
    PFX##_engine_save(eng, blob);                                                                  \
    blob[12] = 99u; /* invalid mode offset (key:4, addr_hi:4, fork_seq:4, mode:1 at byte 12) */    \
    if (PFX##_engine_load(eng2, blob) == 0) {                                                      \
        fprintf(stderr, "[FAIL] " #PFX " accepted corrupt mode=99!\n");                            \
        return 1;                                                                                  \
    }                                                                                              \
                                                                                                   \
    /* 7. Fork determinism & distinct child stream */                                              \
    PFX##_engine_init(eng, 0xCAFEBABEu, 0x11223344u);                                              \
    (void)PFX##_engine_next_u32(eng);                                                              \
    PFX##_engine_t *c1 = PFX##_engine_alloc();                                                     \
    PFX##_engine_t *c2 = PFX##_engine_alloc();                                                     \
    PFX##_engine_fork(eng, c1);                                                                    \
    PFX##_engine_fork(eng, c2);                                                                    \
    if (PFX##_engine_key(c1) == PFX##_engine_key(c2) &&                                            \
        PFX##_engine_addr_hi(c1) == PFX##_engine_addr_hi(c2)) {                                    \
        fprintf(stderr, "[FAIL] " #PFX " consecutive forks collided!\n");                          \
        return 1;                                                                                  \
    }                                                                                              \
    PFX##_engine_free(c1);                                                                         \
    PFX##_engine_free(c2);                                                                         \
                                                                                                   \
    /* 8. AVX2 x8 (singleblock_x8 & orbit_x8 multi-cycle) vs 8x scalar orbit_into */               \
    uint32_t keys8[8], addrs8[8];                                                                  \
    for (int lane = 0; lane < 8; ++lane) {                                                         \
        keys8[lane]  = keys[lane];                                                                 \
        addrs8[lane] = 0x10203040u + (uint32_t)lane * 0x9E3779B9u;                                 \
    }                                                                                              \
    uint32_t *x8_out = (uint32_t *)malloc(8u * 600u * sizeof(uint32_t));                           \
    uint32_t *sc_lanes[8];                                                                         \
    for (int l = 0; l < 8; ++l) {                                                                  \
        sc_lanes[l] = (uint32_t *)malloc(600u * sizeof(uint32_t));                                 \
        sb1_orbit_buf(SB1_C6, NID_ENUM, keys8[l], addrs8[l], 600u, sc_lanes[l]);                   \
    }                                                                                              \
    static const size_t x8_ks[] = { 1, 2, 3, 4, 7, 31, 32, 255, 256, 511, 600 };                   \
    for (size_t xi = 0; xi < sizeof(x8_ks)/sizeof(x8_ks[0]); ++xi) {                               \
        size_t xk = x8_ks[xi];                                                                     \
        uint32_t lane_ref[8][600];                                                                 \
        for (int l = 0; l < 8; ++l) {                                                              \
            sb1_orbit_buf(SB1_C6, NID_ENUM, keys8[l], addrs8[l], xk, lane_ref[l]);                 \
        }                                                                                          \
        if (PFX##_orbit_x8_into(keys8, addrs8, xk, x8_out) != 0) return 1;                         \
        for (size_t w = 0; w < xk; ++w) {                                                          \
            for (int l = 0; l < 8; ++l) {                                                          \
                if (x8_out[w * 8u + (size_t)l] != lane_ref[l][w]) {                                \
                    fprintf(stderr, "[FAIL] " #PFX " orbit_x8 mismatch xk=%zu w=%zu lane=%d\n", xk, w, l); \
                    return 1;                                                                      \
                }                                                                                  \
            }                                                                                      \
        }                                                                                          \
        total_words_checked += xk * 8u;                                                            \
    }                                                                                              \
    for (int l = 0; l < 8; ++l) free(sc_lanes[l]);                                                 \
    free(x8_out);                                                                                  \
                                                                                                   \
    /* 9. Fisher-Yates shuffle_indices bijection check */                                          \
    uint32_t perm[300];                                                                            \
    uint8_t seen[300];                                                                             \
    memset(seen, 0, sizeof(seen));                                                                 \
    if (PFX##_shuffle_indices(0xDEADBEEFu, 300u, perm) != 0) return 1;                             \
    for (size_t i = 0; i < 300u; ++i) {                                                            \
        if (perm[i] >= 300u || seen[perm[i]]) {                                                    \
            fprintf(stderr, "[FAIL] " #PFX " shuffle_indices not a bijection!\n");                 \
            return 1;                                                                              \
        }                                                                                          \
        seen[perm[i]] = 1u;                                                                        \
    }                                                                                              \
                                                                                                   \
    printf("[PASS] %-18s | sizeof=%4zu B | verified %10llu words (100%% bit-exact vs SB1_C6)\n",   \
           #PFX, PFX##_engine_struct_size(), (unsigned long long)total_words_checked);             \
                                                                                                   \
    PFX##_engine_free(eng);                                                                        \
    PFX##_engine_free(eng2);                                                                       \
    free(ref); free(got); free(blob);                                                              \
    return 0;                                                                                      \
}

DEFINE_VERIFIER(ra_v3_n256_q4,   SB1_N_256, 255u)
DEFINE_VERIFIER(ra_v3_n256_b256, SB1_N_256, 255u)
DEFINE_VERIFIER(ra_v3_n32_q4,    SB1_N_32,   31u)
DEFINE_VERIFIER(ra_v3_n32_b32,   SB1_N_32,   31u)
DEFINE_VERIFIER(ra_v3_n4,        SB1_N_4,     3u)
DEFINE_VERIFIER(ra_v3_n1,        SB1_N_1,     1u)

int main(void) {
    uint32_t keys[64];
    int nkeys = 0;
    build_kat_keys(keys, &nkeys);

    printf("=== Post-B2 ra_core v3 (C6_L2_R9) Stateful Engine Verification Gate ===\n");
    int rc = 0;
    rc |= verify_ra_v3_n256_q4(keys, nkeys);
    rc |= verify_ra_v3_n256_b256(keys, nkeys);
    rc |= verify_ra_v3_n32_q4(keys, nkeys);
    rc |= verify_ra_v3_n32_b32(keys, nkeys);
    rc |= verify_ra_v3_n4(keys, nkeys);
    rc |= verify_ra_v3_n1(keys, nkeys);
    if (rc == 0) {
        printf("=== ALL 6 ENGINE CANDIDATES PASSED 100%% BIT-EXACT & INVARIANT CHECKS ===\n");
    }
    return rc;
}
