// verify_bench_b1.c
// Stage B1 verification (100% bit-exact vs stage_a_kernels.h) and A/B unroll & speedup benchmarks.
//
// Usage:
//   ./verify_bench_b1 verify
//   ./verify_bench_b1 ab_unroll
//   ./verify_bench_b1 bench

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <time.h>

#include "../2026-12-21_stage-a-ablation-and-n-floor/stage_a_kernels.h"
#include "stage_b1_xag_kernels.h"

static const sa_nid_t MAP_SA_NID[SB1_NUM_NIDS] = { SA_N_256, SA_N_32, SA_N_4, SA_N_1 };
static const sa_base_t MAP_SA_BASE[SB1_NUM_BASES] = { SA_BASE_C5, SA_BASE_C6 };

static double now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static int cmp_double(const void *a, const void *b) {
    double da = *(const double *)a, db = *(const double *)b;
    return (da < db) ? -1 : (da > db);
}

// ----------------------------------------------------------------------
// Mode 1: Exhaustive Bit-Exact Verification vs Stage A Reference
// ----------------------------------------------------------------------

static int cmd_verify(void) {
    const uint32_t GUARD_CANARY = 0xa5a55a5au;
    const size_t MAX_K = 4096u;
    const size_t PAD = 16u;

    uint32_t *ref_sc = (uint32_t *)aligned_alloc(64, (MAX_K + 2u * PAD) * sizeof(uint32_t));
    uint32_t *got_sc = (uint32_t *)aligned_alloc(64, (MAX_K + 2u * PAD) * sizeof(uint32_t));
    uint32_t *ref_x8 = (uint32_t *)aligned_alloc(64, (MAX_K + 2u * PAD) * 8u * sizeof(uint32_t));
    uint32_t *got_x8 = (uint32_t *)aligned_alloc(64, (MAX_K + 2u * PAD) * 8u * sizeof(uint32_t));
    if (!ref_sc || !got_sc || !ref_x8 || !got_x8) {
        fprintf(stderr, "OOM\n");
        return 1;
    }

    const uint32_t edge_keys[8] = {
        0u, 1u, 0xFFFFFFFFu, 0x80000000u,
        0x12345678u, 0xdeadbeefu, 0x7FFFFFFFu, 0x9e3779b9u
    };
    const uint32_t edge_addrs[8] = {
        0u, 0xFFFFFFFFu, 1u, 0x55555555u,
        0xCAFEBABEu, 0x00000100u, 0xAAAAAAAAu, 0x00000007u
    };

    size_t total_checks = 0u;
    size_t total_words = 0u;

    for (int bi = 0; bi < SB1_NUM_BASES; ++bi) {
        sb1_base_t b = (sb1_base_t)bi;
        sa_base_t sab = MAP_SA_BASE[bi];

        for (int ni = 0; ni < SB1_NUM_NIDS; ++ni) {
            sb1_nid_t nid = (sb1_nid_t)ni;
            sa_nid_t sanid = MAP_SA_NID[ni];

            // Test count == 0 no-op safety
            for (size_t k = 0; k < 2u * PAD; ++k) got_sc[k] = GUARD_CANARY;
            for (size_t k = 0; k < 2u * PAD * 8u; ++k) got_x8[k] = GUARD_CANARY;
            sb1_orbit_u2_buf(b, nid, 42u, 7u, 0u, got_sc + PAD);
            sb1_orbit_u4_buf(b, nid, 42u, 7u, 0u, got_sc + PAD);
            sb1_orbit_u2_x8_buf(b, nid, edge_keys, edge_addrs, 0u, got_x8 + PAD * 8u);
            sb1_orbit_u4_x8_buf(b, nid, edge_keys, edge_addrs, 0u, got_x8 + PAD * 8u);
            sb1_singleblock_buf(nid, 42u, 7u, 0u, got_sc + PAD);
            sb1_singleblock_x8_buf(nid, edge_keys, edge_addrs, 0u, got_x8 + PAD * 8u);
            for (size_t k = 0; k < 2u * PAD; ++k) {
                if (got_sc[k] != GUARD_CANARY) {
                    fprintf(stderr, "FAIL count=0 scalar overwrite (%s N=%s)\n",
                            SB1_BASE_NAMES[bi], SB1_NID_NAMES[ni]);
                    return 1;
                }
            }
            for (size_t k = 0; k < 2u * PAD * 8u; ++k) {
                if (got_x8[k] != GUARD_CANARY) {
                    fprintf(stderr, "FAIL count=0 x8 overwrite (%s N=%s)\n",
                            SB1_BASE_NAMES[bi], SB1_NID_NAMES[ni]);
                    return 1;
                }
            }

            // Build K sweep: exhaustive 1..520 + large K checkpoints
            size_t extra_k[] = { 521u, 764u, 765u, 766u, 1020u, 1023u, 1024u, 1025u, 2048u, 4096u };
            size_t n_extra = sizeof(extra_k) / sizeof(extra_k[0]);
            size_t n_k = 520u + n_extra;

            for (size_t ki = 0; ki < n_k; ++ki) {
                size_t K = (ki < 520u) ? (ki + 1u) : extra_k[ki - 520u];

                // Pick deterministic key/addr sets that cover all edge vectors + varied inputs
                uint32_t keys[8], addrs[8];
                if (ki < 16u || ki >= 520u) {
                    for (int lane = 0; lane < 8; ++lane) {
                        keys[lane]  = edge_keys[(lane + (int)ki) & 7];
                        addrs[lane] = edge_addrs[(lane * 3 + (int)ki) & 7];
                    }
                } else {
                    for (int lane = 0; lane < 8; ++lane) {
                        keys[lane]  = (uint32_t)(ki * 0x9e3779b1u + (uint32_t)lane * 0x85ebca6bu);
                        addrs[lane] = (uint32_t)(ki * 0xc2b2ae35u ^ ((uint32_t)lane << 16));
                    }
                }

                // Oracle x8
                sa_orbit_x8_buf(sab, SA_LI_L2, SA_R9, sanid, keys, addrs, K, ref_x8 + PAD * 8u);

                // Check B1 u2, u4, and default for x8 + guard canaries
                for (int mode = 0; mode < 3; ++mode) {
                    for (size_t g = 0; g < PAD * 8u; ++g) {
                        got_x8[g] = GUARD_CANARY;
                        got_x8[(PAD + K) * 8u + g] = GUARD_CANARY;
                    }
                    if (mode == 0)      sb1_orbit_u2_x8_buf(b, nid, keys, addrs, K, got_x8 + PAD * 8u);
                    else if (mode == 1) sb1_orbit_u4_x8_buf(b, nid, keys, addrs, K, got_x8 + PAD * 8u);
                    else                sb1_orbit_x8_buf(b, nid, keys, addrs, K, got_x8 + PAD * 8u);

                    for (size_t g = 0; g < PAD * 8u; ++g) {
                        if (got_x8[g] != GUARD_CANARY || got_x8[(PAD + K) * 8u + g] != GUARD_CANARY) {
                            fprintf(stderr, "FAIL x8 canary (%s N=%s K=%zu mode=%d)\n",
                                    SB1_BASE_NAMES[bi], SB1_NID_NAMES[ni], K, mode);
                            return 1;
                        }
                    }
                    if (memcmp(ref_x8 + PAD * 8u, got_x8 + PAD * 8u, K * 8u * sizeof(uint32_t)) != 0) {
                        for (size_t w = 0; w < K * 8u; ++w) {
                            uint32_t r = ref_x8[PAD * 8u + w];
                            uint32_t g = got_x8[PAD * 8u + w];
                            if (r != g) {
                                fprintf(stderr,
                                        "FAIL x8 mismatch (%s N=%s K=%zu mode=%d word=%zu lane=%zu): ref=0x%08x got=0x%08x\n",
                                        SB1_BASE_NAMES[bi], SB1_NID_NAMES[ni], K, mode, w / 8u, w & 7u, r, g);
                                return 1;
                            }
                        }
                    }
                    total_checks++;
                    total_words += K * 8u;
                }

                // Cross-check scalar lanes vs x8 oracle AND vs sa_orbit_buf
                int lanes_to_check = (ki < 32u || ki >= 510u) ? 8 : 2;
                for (int lane = 0; lane < lanes_to_check; ++lane) {
                    sa_orbit_buf(sab, SA_LI_L2, SA_R9, sanid, keys[lane], addrs[lane], K, ref_sc + PAD);

                    for (int mode = 0; mode < 3; ++mode) {
                        for (size_t g = 0; g < PAD; ++g) {
                            got_sc[g] = GUARD_CANARY;
                            got_sc[PAD + K + g] = GUARD_CANARY;
                        }
                        if (mode == 0)      sb1_orbit_u2_buf(b, nid, keys[lane], addrs[lane], K, got_sc + PAD);
                        else if (mode == 1) sb1_orbit_u4_buf(b, nid, keys[lane], addrs[lane], K, got_sc + PAD);
                        else                sb1_orbit_buf(b, nid, keys[lane], addrs[lane], K, got_sc + PAD);

                        for (size_t g = 0; g < PAD; ++g) {
                            if (got_sc[g] != GUARD_CANARY || got_sc[PAD + K + g] != GUARD_CANARY) {
                                fprintf(stderr, "FAIL scalar canary (%s N=%s K=%zu lane=%d mode=%d)\n",
                                        SB1_BASE_NAMES[bi], SB1_NID_NAMES[ni], K, lane, mode);
                                return 1;
                            }
                        }
                        if (memcmp(ref_sc + PAD, got_sc + PAD, K * sizeof(uint32_t)) != 0) {
                            for (size_t w = 0; w < K; ++w) {
                                if (ref_sc[PAD + w] != got_sc[PAD + w]) {
                                    fprintf(stderr,
                                            "FAIL scalar mismatch (%s N=%s K=%zu lane=%d mode=%d word=%zu): ref=0x%08x got=0x%08x\n",
                                            SB1_BASE_NAMES[bi], SB1_NID_NAMES[ni], K, lane, mode, w,
                                            ref_sc[PAD + w], got_sc[PAD + w]);
                                    return 1;
                                }
                            }
                        }
                        // Also verify scalar == de-interleaved x8
                        if (mode == 2) {
                            for (size_t w = 0; w < K; ++w) {
                                uint32_t x8w = got_x8[(PAD + w) * 8u + (size_t)lane];
                                if (got_sc[PAD + w] != x8w) {
                                    fprintf(stderr,
                                            "FAIL scalar-vs-x8 mismatch (%s N=%s K=%zu lane=%d word=%zu): sc=0x%08x x8=0x%08x\n",
                                            SB1_BASE_NAMES[bi], SB1_NID_NAMES[ni], K, lane, w,
                                            got_sc[PAD + w], x8w);
                                    return 1;
                                }
                            }
                        }
                        total_checks++;
                        total_words += K;
                    }
                }

                // Verify singleblock API for K <= cyc
                if (bi == 0 && K <= (size_t)SB1_NID_CYC[ni]) {
                    sb1_singleblock_buf(nid, keys[0], addrs[0], K, got_sc + PAD);
                    sa_orbit_buf(SA_BASE_C5, SA_LI_L2, SA_R9, sanid, keys[0], addrs[0], K, ref_sc + PAD);
                    if (memcmp(ref_sc + PAD, got_sc + PAD, K * sizeof(uint32_t)) != 0) {
                        fprintf(stderr, "FAIL singleblock scalar mismatch (N=%s K=%zu)\n", SB1_NID_NAMES[ni], K);
                        return 1;
                    }
                    sb1_singleblock_x8_buf(nid, keys, addrs, K, got_x8 + PAD * 8u);
                    if (memcmp(ref_x8 + PAD * 8u, got_x8 + PAD * 8u, K * 8u * sizeof(uint32_t)) != 0) {
                        fprintf(stderr, "FAIL singleblock x8 mismatch (N=%s K=%zu)\n", SB1_NID_NAMES[ni], K);
                        return 1;
                    }
                    total_checks += 2u;
                }
            }
        }
    }

    // Extra carry-cascade edge test: force 0xFFFFFFFF limbs via long N=1 and N=4 runs (K=4096) with 0xFFFFFFFF keys
    for (int bi = 0; bi < SB1_NUM_BASES; ++bi) {
        sb1_base_t b = (sb1_base_t)bi;
        sa_base_t sab = MAP_SA_BASE[bi];
        for (int ni = 2; ni < SB1_NUM_NIDS; ++ni) {
            sb1_nid_t nid = (sb1_nid_t)ni;
            sa_nid_t sanid = MAP_SA_NID[ni];
            uint32_t kmax[8], amax[8];
            for (int l = 0; l < 8; ++l) { kmax[l] = 0xFFFFFFFFu - (uint32_t)l; amax[l] = 0xFFFFFFFFu; }
            sa_orbit_x8_buf(sab, SA_LI_L2, SA_R9, sanid, kmax, amax, 4096u, ref_x8 + PAD * 8u);
            sb1_orbit_u4_x8_buf(b, nid, kmax, amax, 4096u, got_x8 + PAD * 8u);
            if (memcmp(ref_x8 + PAD * 8u, got_x8 + PAD * 8u, 4096u * 8u * sizeof(uint32_t)) != 0) {
                fprintf(stderr, "FAIL carry-cascade x8 (%s N=%s)\n", SB1_BASE_NAMES[bi], SB1_NID_NAMES[ni]);
                return 1;
            }
            for (int l = 0; l < 8; ++l) {
                sa_orbit_buf(sab, SA_LI_L2, SA_R9, sanid, kmax[l], amax[l], 4096u, ref_sc + PAD);
                sb1_orbit_u4_buf(b, nid, kmax[l], amax[l], 4096u, got_sc + PAD);
                if (memcmp(ref_sc + PAD, got_sc + PAD, 4096u * sizeof(uint32_t)) != 0) {
                    fprintf(stderr, "FAIL carry-cascade sc (%s N=%s lane=%d)\n", SB1_BASE_NAMES[bi], SB1_NID_NAMES[ni], l);
                    return 1;
                }
            }
        }
    }

    printf("VERIFY PASS: %zu bit-exact checks (%zu total words verified, 0 mismatches, 0 canary violations)\n",
           total_checks, total_words);

    free(ref_sc); free(got_sc); free(ref_x8); free(got_x8);
    return 0;
}

// ----------------------------------------------------------------------
// Mode 2 & 3: Benchmarks (ab_unroll and bench)
// ----------------------------------------------------------------------

static double bench_scalar_one(
    int impl, sb1_base_t b, sb1_nid_t nid, size_t K, size_t iters,
    uint32_t *buf, volatile uint32_t *sink, double *ns_call_out) {
    const int TRIALS = 7;
    double rates[TRIALS], nsc[TRIALS];
    sa_base_t sab = MAP_SA_BASE[b];
    sa_nid_t sanid = MAP_SA_NID[nid];

    for (int tr = 0; tr < TRIALS; ++tr) {
        uint32_t acc = 0u;
        double t0 = now_sec();
        for (size_t it = 0; it < iters; ++it) {
            if (impl == 0)      sa_orbit_buf(sab, SA_LI_L2, SA_R9, sanid, (uint32_t)it, (uint32_t)tr, K, buf);
            else if (impl == 1) sb1_orbit_u2_buf(b, nid, (uint32_t)it, (uint32_t)tr, K, buf);
            else if (impl == 2) sb1_orbit_u4_buf(b, nid, (uint32_t)it, (uint32_t)tr, K, buf);
            else                sb1_orbit_buf(b, nid, (uint32_t)it, (uint32_t)tr, K, buf);
            acc ^= buf[K - 1u];
        }
        double dt = now_sec() - t0;
        *sink ^= acc;
        rates[tr] = ((double)(iters * K * 4u) / (1024.0 * 1024.0)) / dt;
        nsc[tr]   = (dt * 1e9) / (double)iters;
    }
    qsort(rates, TRIALS, sizeof(double), cmp_double);
    qsort(nsc,   TRIALS, sizeof(double), cmp_double);
    if (ns_call_out) *ns_call_out = nsc[TRIALS / 2];
    return rates[TRIALS / 2];
}

static double bench_x8_one(
    int impl, sb1_base_t b, sb1_nid_t nid, size_t K, size_t iters,
    uint32_t *buf, volatile uint32_t *sink, double *ns_stream_out) {
    const int TRIALS = 7;
    double rates[TRIALS], nss[TRIALS];
    sa_base_t sab = MAP_SA_BASE[b];
    sa_nid_t sanid = MAP_SA_NID[nid];

    for (int tr = 0; tr < TRIALS; ++tr) {
        uint32_t acc = 0u;
        uint32_t keys[8], addrs[8];
        for (uint32_t lane = 0; lane < 8u; ++lane) addrs[lane] = (uint32_t)tr + lane;
        double t0 = now_sec();
        for (size_t it = 0; it < iters; ++it) {
            for (uint32_t lane = 0; lane < 8u; ++lane) keys[lane] = (uint32_t)(it * 8u + lane);
            if (impl == 0)      sa_orbit_x8_buf(sab, SA_LI_L2, SA_R9, sanid, keys, addrs, K, buf);
            else if (impl == 1) sb1_orbit_u2_x8_buf(b, nid, keys, addrs, K, buf);
            else if (impl == 2) sb1_orbit_u4_x8_buf(b, nid, keys, addrs, K, buf);
            else                sb1_orbit_x8_buf(b, nid, keys, addrs, K, buf);
            acc ^= buf[(K - 1u) * 8u];
        }
        double dt = now_sec() - t0;
        *sink ^= acc;
        rates[tr] = ((double)(iters * K * 8u * 4u) / (1024.0 * 1024.0)) / dt;
        nss[tr]   = (dt * 1e9) / (double)(iters * 8u);
    }
    qsort(rates, TRIALS, sizeof(double), cmp_double);
    qsort(nss,   TRIALS, sizeof(double), cmp_double);
    if (ns_stream_out) *ns_stream_out = nss[TRIALS / 2];
    return rates[TRIALS / 2];
}

static size_t pick_iters(size_t K, bool is_x8) {
    size_t target_words;
    if (K <= 4u)       target_words = 1024u * 1024u;
    else if (K <= 32u) target_words = 2u * 1024u * 1024u;
    else               target_words = 4u * 1024u * 1024u;
    size_t div = is_x8 ? (K * 8u) : K;
    size_t it = target_words / div;
    return (it < 64u) ? 64u : it;
}

static int cmd_ab_unroll(void) {
    const size_t KS[] = { 1, 2, 4, 8, 16, 31, 32, 64, 255, 256, 1024, 4096 };
    const size_t NK = sizeof(KS) / sizeof(KS[0]);

    uint32_t *buf_sc = (uint32_t *)aligned_alloc(64, 4096u * sizeof(uint32_t));
    uint32_t *buf_x8 = (uint32_t *)aligned_alloc(64, 4096u * 8u * sizeof(uint32_t));
    if (!buf_sc || !buf_x8) return 1;
    volatile uint32_t sink = 0u;

    printf("spec,N,K,sc_stageA,sc_u2,sc_u4,x8_stageA,x8_u2,x8_u4,sc_u4_vs_u2,x8_u4_vs_u2\n");
    for (int ni = 0; ni < SB1_NUM_NIDS; ++ni) {
        sb1_nid_t nid = (sb1_nid_t)ni;
        for (size_t ki = 0; ki < NK; ++ki) {
            size_t K = KS[ki];
            size_t it_sc = pick_iters(K, false);
            size_t it_x8 = pick_iters(K, true);
            // Warmup & thermal-interleaved measurements for C5_L2_R9
            double sc_a  = bench_scalar_one(0, SB1_C5, nid, K, it_sc, buf_sc, &sink, NULL);
            double sc_u2 = bench_scalar_one(1, SB1_C5, nid, K, it_sc, buf_sc, &sink, NULL);
            double sc_u4 = bench_scalar_one(2, SB1_C5, nid, K, it_sc, buf_sc, &sink, NULL);
            double x8_a  = bench_x8_one(0, SB1_C5, nid, K, it_x8, buf_x8, &sink, NULL);
            double x8_u2 = bench_x8_one(1, SB1_C5, nid, K, it_x8, buf_x8, &sink, NULL);
            double x8_u4 = bench_x8_one(2, SB1_C5, nid, K, it_x8, buf_x8, &sink, NULL);
            printf("%s,%s,%zu,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.3f,%.3f\n",
                   SB1_BASE_NAMES[SB1_C5], SB1_NID_NAMES[ni], K,
                   sc_a, sc_u2, sc_u4, x8_a, x8_u2, x8_u4,
                   sc_u4 / sc_u2, x8_u4 / x8_u2);
            fflush(stdout);
        }
    }
    (void)sink;
    free(buf_sc); free(buf_x8);
    return 0;
}

static int cmd_bench(void) {
    const size_t KS[] = { 1, 2, 4, 8, 16, 31, 32, 64, 255, 256, 1024, 4096 };
    const size_t NK = sizeof(KS) / sizeof(KS[0]);

    uint32_t *buf_sc = (uint32_t *)aligned_alloc(64, 4096u * sizeof(uint32_t));
    uint32_t *buf_x8 = (uint32_t *)aligned_alloc(64, 4096u * 8u * sizeof(uint32_t));
    if (!buf_sc || !buf_x8) return 1;
    volatile uint32_t sink = 0u;

    printf("spec,N,K,sc_stageA_MiB_s,sc_b1_MiB_s,sc_speedup,sc_b1_ns_call,"
           "x8_stageA_MiB_s,x8_b1_MiB_s,x8_speedup,x8_b1_ns_stream\n");
    for (int bi = 0; bi < SB1_NUM_BASES; ++bi) {
        sb1_base_t b = (sb1_base_t)bi;
        for (int ni = 0; ni < SB1_NUM_NIDS; ++ni) {
            sb1_nid_t nid = (sb1_nid_t)ni;
            for (size_t ki = 0; ki < NK; ++ki) {
                size_t K = KS[ki];
                size_t it_sc = pick_iters(K, false);
                size_t it_x8 = pick_iters(K, true);
                double sc_ns = 0.0, x8_ns = 0.0;
                double sc_a  = bench_scalar_one(0, b, nid, K, it_sc, buf_sc, &sink, NULL);
                double sc_b1 = bench_scalar_one(3, b, nid, K, it_sc, buf_sc, &sink, &sc_ns);
                double x8_a  = bench_x8_one(0, b, nid, K, it_x8, buf_x8, &sink, NULL);
                double x8_b1 = bench_x8_one(3, b, nid, K, it_x8, buf_x8, &sink, &x8_ns);
                printf("%s,%s,%zu,%.1f,%.1f,%.2fx,%.2f,%.1f,%.1f,%.2fx,%.2f\n",
                       SB1_BASE_NAMES[bi], SB1_NID_NAMES[ni], K,
                       sc_a, sc_b1, sc_b1 / sc_a, sc_ns,
                       x8_a, x8_b1, x8_b1 / x8_a, x8_ns);
                fflush(stdout);
            }
        }
    }
    (void)sink;
    free(buf_sc); free(buf_x8);
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <verify|ab_unroll|bench>\n", argv[0]);
        return 1;
    }
    if (strcmp(argv[1], "verify") == 0)    return cmd_verify();
    if (strcmp(argv[1], "ab_unroll") == 0) return cmd_ab_unroll();
    if (strcmp(argv[1], "bench") == 0)     return cmd_bench();
    fprintf(stderr, "Unknown command: %s\n", argv[1]);
    return 1;
}
