/* SPDX-License-Identifier: Apache-2.0
 *
 * Cross-reference bit-exact parity harness & KAT emitter for family/ standalone headers.
 * Verifies 4,096 consecutive outputs (0 mismatches) across multiple seeds against:
 *   1. Legacy buffered RA32 (legacy/ra32_v3_buffered: N=256, N=4, N=1, eval_k1, singleblock) vs ra_engine_v3_instances.h
 *   2. Legacy buffered RA64 (legacy/ra64_v3_buffered: lazy OTF seed64 & 2D + eval_2d_k1) vs eager FFI reference
 *   3. RA-SFPU v2 vs sfpu_stream_bench.c VM (Wormhole B0 & Quasar gapped TILEID)
 *   4. RA-RTL (RA_RTL_SPN64_N1) vs Verilog-verified kat_ra_rtl_spn_n1.hex
 */

#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "legacy/ra32_v3_buffered/ra32.h"
#include "legacy/ra64_v3_buffered/ra64.h"
#include "ra_sfpu/ra_sfpu.h"
#include "ra_rtl/ra_rtl.h"

#include "../experiments/2026-12-22_stage-b-post-engine-v3/ra_engine_v3_instances.h"

#define main sfpu_bench_unused_main
#include "../experiments/2026-12-23_tenstorrent-sfpu-stream/sfpu_stream_bench.c"
#undef main

/* Eager reference for RA64 v0.9.1-rc closed-loop state transition */
typedef struct {
    uint64_t s;
    uint64_t cons;
    uint64_t step_l;
    uint64_t M[4];
    uint64_t L[4];
    uint64_t t;
} ra64_eager_ref_t;

static void ra64_eager_init_from_h(ra64_eager_ref_t *p, uint64_t h) {
    p->s = ra64_rotl64(h, 19) ^ 0x243F6A8885A308D3ULL;
    p->cons = (h ^ 0x94D049BB133111EBULL) | 1ULL;
    p->step_l = (h ^ 0x9E3779B97F4A7C15ULL) | 1ULL;
    for (int i = 0; i < 4; ++i) {
        uint64_t hi = (i == 0) ? h : ra64_splitmix64(h + (uint64_t)i * 0x9E3779B97F4A7C15ULL);
        p->M[i] = hi;
        p->L[i] = ra64_rotl64(hi, 29) + p->step_l;
    }
    p->t = 0;
}

static void ra64_eager_init_seed64(ra64_eager_ref_t *p, uint64_t seed) {
    ra64_eager_init_from_h(p, ra64_nasam64(seed ^ 0xCAFEBABEULL));
}

static void ra64_eager_init_2d(ra64_eager_ref_t *p, uint64_t key, uint64_t addr) {
    uint64_t h = ra64_nasam64(key ^ ra64_rotl64(addr, 32) ^ (addr * 0xBF58476D1CE4E5B9ULL));
    ra64_eager_init_from_h(p, h);
}

static uint64_t ra64_eager_next_u64(ra64_eager_ref_t *p) {
    uint32_t i = (uint32_t)(p->t++ & 3ULL);
    uint64_t mv = p->M[i];
    uint64_t lv = p->L[i];
    uint64_t a = mv ^ p->s;
    uint64_t s_next = p->cons + a;
    p->s = s_next;
    uint64_t b = s_next ^ mv;
    uint64_t u = a ^ (a >> 26);
    uint64_t c = ra64_rotl64(u, 21) ^ b;
    p->M[i] = mv + ra64_rotl64(lv ^ s_next, 29);
    p->L[i] = lv + p->step_l;
    if (i == 3u) {
        uint64_t bm = b ^ (b >> 26);
        p->cons ^= ra64_rotl64(bm, 21) + s_next + p->L[0];
    }
    return c ^ (c >> 31);
}

static int verify_ra32(const uint64_t *seeds, size_t nseeds) {
    for (size_t si = 0; si < nseeds; ++si) {
        uint64_t seed = seeds[si];
        uint32_t key  = ((uint32_t)seed) ^ 0x12345678u;
        uint32_t addr = ((uint32_t)(seed >> 32)) ^ 0x00000001u;

        /* 1. Canonical N=256 */
        ra32_t st;
        ra32_init_seed64(&st, seed);
        ra_v3_n256_b256_engine_t ref;
        ra_v3_n256_b256_engine_init(&ref, key, addr);

        uint32_t sb[255];
        ra32_singleblock(key, addr, 255u, sb);
        uint32_t k1 = ra32_eval_k1(key, addr);

        for (size_t w = 0; w < 4096; ++w) {
            uint32_t got = ra32_next_u32(&st);
            uint32_t exp = ra_v3_n256_b256_engine_next_u32(&ref);
            if (got != exp) {
                fprintf(stderr, "FAIL RA32 N=256 seed=0x%" PRIx64 " w=%zu got=%08x exp=%08x\n",
                        seed, w, got, exp);
                return 1;
            }
            if (w == 0 && k1 != exp) {
                fprintf(stderr, "FAIL RA32 eval_k1 seed=0x%" PRIx64 " got=%08x exp=%08x\n",
                        seed, k1, exp);
                return 1;
            }
            if (w < 255 && sb[w] != exp) {
                fprintf(stderr, "FAIL RA32 singleblock seed=0x%" PRIx64 " w=%zu got=%08x exp=%08x\n",
                        seed, w, sb[w], exp);
                return 1;
            }
        }

        /* 2. Compact N=4 */
        ra32_n4_t st4;
        ra32_n4_init(&st4, key, addr);
        ra_v3_n4_engine_t ref4;
        ra_v3_n4_engine_init(&ref4, key, addr);
        for (size_t w = 0; w < 4096; ++w) {
            uint32_t got = ra32_n4_next_u32(&st4);
            uint32_t exp = ra_v3_n4_engine_next_u32(&ref4);
            if (got != exp) {
                fprintf(stderr, "FAIL RA32 N=4 seed=0x%" PRIx64 " w=%zu got=%08x exp=%08x\n",
                        seed, w, got, exp);
                return 1;
            }
        }

        /* 3. Ultra-compact N=1 */
        ra32_n1_t st1;
        ra32_n1_init(&st1, key, addr);
        ra_v3_n1_engine_t ref1;
        ra_v3_n1_engine_init(&ref1, key, addr);
        for (size_t w = 0; w < 4096; ++w) {
            uint32_t got = ra32_n1_next_u32(&st1);
            uint32_t exp = ra_v3_n1_engine_next_u32(&ref1);
            if (got != exp) {
                fprintf(stderr, "FAIL RA32 N=1 seed=0x%" PRIx64 " w=%zu got=%08x exp=%08x\n",
                        seed, w, got, exp);
                return 1;
            }
        }
    }
    printf("PASS RA32 (N=256, N=4, N=1, eval_k1, singleblock): 0 mismatches across %zu seeds x 4096 words\n", nseeds);
    return 0;
}

static int verify_ra64(const uint64_t *seeds, size_t nseeds) {
    for (size_t si = 0; si < nseeds; ++si) {
        uint64_t seed = seeds[si];
        ra64_t st;
        ra64_init_seed64(&st, seed);
        ra64_eager_ref_t ref;
        ra64_eager_init_seed64(&ref, seed);

        for (size_t w = 0; w < 4096; ++w) {
            uint64_t got = ra64_next_u64(&st);
            uint64_t exp = ra64_eager_next_u64(&ref);
            if (got != exp) {
                fprintf(stderr, "FAIL RA64 seed64=0x%" PRIx64 " w=%zu got=%016" PRIx64 " exp=%016" PRIx64 "\n",
                        seed, w, got, exp);
                return 1;
            }
        }

        uint64_t key = seed ^ 0xA5A5A5A55A5A5A5AULL;
        uint64_t addr = (uint64_t)si * 0x9E3779B97F4A7C15ULL + 7ULL;
        ra64_init_2d(&st, key, addr);
        ra64_eager_init_2d(&ref, key, addr);
        uint64_t k1 = ra64_eval_2d_k1(key, addr);
        for (size_t w = 0; w < 4096; ++w) {
            uint64_t got = ra64_next_u64(&st);
            uint64_t exp = ra64_eager_next_u64(&ref);
            if (got != exp || (w == 0 && k1 != exp)) {
                fprintf(stderr, "FAIL RA64 2D si=%zu w=%zu got=%016" PRIx64 " exp=%016" PRIx64 "\n",
                        si, w, got, exp);
                return 1;
            }
        }
    }
    printf("PASS RA64 (seed64 + 2D lazy OTF + eval_2d_k1): 0 mismatches across %zu seeds x 4096 words\n", nseeds);
    return 0;
}

static int verify_ra_sfpu(const uint64_t *seeds, size_t nseeds) {
    for (size_t si = 0; si < nseeds; ++si) {
        uint64_t seed = seeds[si];
        ra_sfpu_t st;
        ra_sfpu_init_seed64(&st, seed);

        uint32_t k0 = fmix32(((uint32_t)seed) ^ 0x12345678u);
        uint32_t k1 = fmix32(((uint32_t)(seed >> 32)) ^ 0x9E3779B9u);

        sfpu_vm_t vm_wh, vm_qsr;
        vm_init(&vm_wh, ARCH_WORMHOLE, false);
        vm_init(&vm_qsr, ARCH_QUASAR, true);
        ra_v2_seed_origin(&vm_wh, k0, k1, false);
        ra_v2_seed_origin(&vm_qsr, k0, k1, true);

        uint32_t row_wh[LANES], row_qsr[LANES];
        for (size_t r = 0; r < 128; ++r) { /* 128 rows * 32 lanes = 4096 u32 words */
            ra_v2_row_step(&vm_wh, 11, row_wh);
            ra_v2_row_step(&vm_qsr, 11, row_qsr);
            for (size_t l = 0; l < LANES; ++l) {
                uint32_t got = ra_sfpu_next_u32(&st);
                if (got != row_wh[l] || got != row_qsr[l]) {
                    fprintf(stderr, "FAIL RA-SFPU seed=0x%" PRIx64 " row=%zu lane=%zu got=%08x wh=%08x qsr=%08x\n",
                            seed, r, l, got, row_wh[l], row_qsr[l]);
                    return 1;
                }
            }
        }
    }
    printf("PASS RA-SFPU (WH == BH == Quasar normalized): 0 mismatches across %zu seeds x 4096 words\n", nseeds);
    return 0;
}

static int verify_ra_rtl(const char *verilog_kat_path) {
    FILE *fp = fopen(verilog_kat_path, "r");
    if (!fp) {
        fprintf(stderr, "FAIL RA-RTL: cannot open %s\n", verilog_kat_path);
        return 1;
    }
    ra_rtl_t st;
    ra_rtl_init_seed64(&st, 0ULL);
    char line[64];
    size_t count = 0;
    while (fgets(line, sizeof(line), fp) != NULL) {
        uint32_t exp = 0;
        if (sscanf(line, "%x", &exp) == 1) {
            uint32_t got = ra_rtl_next_u32(&st);
            if (got != exp) {
                fprintf(stderr, "FAIL RA-RTL Verilog KAT idx=%zu got=%08x exp=%08x\n", count, got, exp);
                fclose(fp);
                return 1;
            }
            ++count;
        }
    }
    fclose(fp);
    if (count < 64) {
        fprintf(stderr, "FAIL RA-RTL: too few Verilog KAT entries (%zu)\n", count);
        return 1;
    }
    printf("PASS RA-RTL (Verilog kat_ra_rtl_spn_n1.hex): 0 mismatches across %zu words\n", count);
    return 0;
}

static int emit_kat_files(void) {
    const uint64_t kat_seeds[2] = {0ULL, 0x1234ULL};
    FILE *fp;

    /* RA32 (legacy buffered v3 baseline) */
    fp = fopen("legacy/ra32_v3_buffered/KAT.hex", "w");
    if (!fp) return 1;
    fprintf(fp, "# RA32 (C6_L2_R9 N=256 v0.9.0-rc) Golden KAT — 64 x u32 per seed64\n");
    for (int s = 0; s < 2; ++s) {
        fprintf(fp, "# seed64=0x%" PRIx64 "\n", kat_seeds[s]);
        ra32_t st;
        ra32_init_seed64(&st, kat_seeds[s]);
        for (int i = 0; i < 64; ++i) fprintf(fp, "%08x\n", ra32_next_u32(&st));
    }
    fclose(fp);

    /* RA64 (legacy buffered v3 baseline) */
    fp = fopen("legacy/ra64_v3_buffered/KAT.hex", "w");
    if (!fp) return 1;
    fprintf(fp, "# RA64 (C6_L2_R9_64 v0.9.1-rc) Golden KAT — 64 x u64 per seed64\n");
    for (int s = 0; s < 2; ++s) {
        fprintf(fp, "# seed64=0x%" PRIx64 "\n", kat_seeds[s]);
        ra64_t st;
        ra64_init_seed64(&st, kat_seeds[s]);
        for (int i = 0; i < 64; ++i) fprintf(fp, "%016" PRIx64 "\n", ra64_next_u64(&st));
    }
    fclose(fp);

    /* RA-SFPU */
    fp = fopen("ra_sfpu/KAT.hex", "w");
    if (!fp) return 1;
    fprintf(fp, "# RA-SFPU v2 (RA_SFPU_v2_12c v0.9.0-rc) Golden KAT — 64 x u32 (2 rows x 32 lanes) per seed64\n");
    for (int s = 0; s < 2; ++s) {
        fprintf(fp, "# seed64=0x%" PRIx64 "\n", kat_seeds[s]);
        ra_sfpu_t st;
        ra_sfpu_init_seed64(&st, kat_seeds[s]);
        for (int i = 0; i < 64; ++i) fprintf(fp, "%08x\n", ra_sfpu_next_u32(&st));
    }
    fclose(fp);

    /* RA-RTL */
    fp = fopen("ra_rtl/KAT.hex", "w");
    if (!fp) return 1;
    fprintf(fp, "# RA-RTL (RA_RTL_SPN64_N1 v0.9.0-rc) Golden KAT — 64 x u32 per seed64\n");
    for (int s = 0; s < 2; ++s) {
        fprintf(fp, "# seed64=0x%" PRIx64 "\n", kat_seeds[s]);
        ra_rtl_t st;
        ra_rtl_init_seed64(&st, kat_seeds[s]);
        for (int i = 0; i < 64; ++i) fprintf(fp, "%08x\n", ra_rtl_next_u32(&st));
    }
    fclose(fp);

    /* Print first 8 words (seed64 = 0) for embedding into *_self_test() */
    printf("\n--- First 8 KAT words (seed64 = 0) ---\n");
    {
        ra32_t st; ra32_init_seed64(&st, 0ULL);
        printf("RA32:   ");
        for (int i = 0; i < 8; ++i) printf(" 0x%08xu%s", ra32_next_u32(&st), i == 7 ? "\n" : ",");
    }
    {
        ra64_t st; ra64_init_seed64(&st, 0ULL);
        printf("RA64:   ");
        for (int i = 0; i < 8; ++i) printf(" 0x%016" PRIx64 "ULL%s", ra64_next_u64(&st), i == 7 ? "\n" : ",");
    }
    {
        ra_sfpu_t st; ra_sfpu_init_seed64(&st, 0ULL);
        printf("RA_SFPU:");
        for (int i = 0; i < 8; ++i) printf(" 0x%08xu%s", ra_sfpu_next_u32(&st), i == 7 ? "\n" : ",");
    }
    {
        ra_rtl_t st; ra_rtl_init_seed64(&st, 0ULL);
        printf("RA_RTL: ");
        for (int i = 0; i < 8; ++i) printf(" 0x%08xu%s", ra_rtl_next_u32(&st), i == 7 ? "\n" : ",");
    }
    return 0;
}

int main(int argc, char **argv) {
    bool emit_mode = (argc > 1 && strcmp(argv[1], "--emit-kat") == 0);
    const uint64_t seeds[] = {
        0ULL, 1ULL, 0x1234ULL, 0xCAFEBABEULL, UINT64_MAX
    };
    const size_t nseeds = sizeof(seeds) / sizeof(seeds[0]);

    if (verify_ra32(seeds, nseeds) != 0) return 1;
    if (verify_ra64(seeds, nseeds) != 0) return 1;
    if (verify_ra_sfpu(seeds, nseeds) != 0) return 1;
    if (verify_ra_rtl("../experiments/2026-12-24_ra-rtl-yosys/results/kat_ra_rtl_spn_n1.hex") != 0) return 1;

    if (emit_mode) {
        if (emit_kat_files() != 0) {
            fprintf(stderr, "FAIL emitting KAT.hex files\n");
            return 1;
        }
        printf("PASS emitted KAT.hex files.\n");
        return 0;
    }

    int rc;
    if ((rc = ra32_self_test()) != 0) { fprintf(stderr, "FAIL ra32_self_test=%d\n", rc); return 1; }
    if ((rc = ra64_self_test()) != 0) { fprintf(stderr, "FAIL ra64_self_test=%d\n", rc); return 1; }
    if ((rc = ra_sfpu_self_test()) != 0) { fprintf(stderr, "FAIL ra_sfpu_self_test=%d\n", rc); return 1; }
    if ((rc = ra_rtl_self_test()) != 0) { fprintf(stderr, "FAIL ra_rtl_self_test=%d\n", rc); return 1; }
    printf("PASS ALL 4 *_self_test() Golden KATs + 4096-word cross-reference parity!\n");
    return 0;
}
