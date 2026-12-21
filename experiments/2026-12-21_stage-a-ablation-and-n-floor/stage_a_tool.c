// stage_a_tool.c
// Verification, SAC/BIC diagnostics, PractRand streaming, and scalar/AVX2 benchmarks
// for Stage A fundamental ra_prng experiments (Task #153).
//
// Usage:
//   ./stage_a_tool verify
//   ./stage_a_tool stream <SPEC> <N> <cont|corr_seq|corr_addr|corr_bitplane> [seed]
//   ./stage_a_tool sac_bic <SPEC> <N> [trials]
//   ./stage_a_tool sac_bic_batch <N1,N2,...> <SPEC1> [SPEC2 ...]
//   ./stage_a_tool bench <N1,N2,...> <SPEC1> [SPEC2 ...]   (also accepts C0_REF)
//   ./stage_a_tool bench_k <N1,N2,...> <SPEC1> [SPEC2 ...] (also accepts C0_REF)
//
// SPEC format: <C5|C6|DEAD>_<L0|L1|L2|L3>_<R0|R1|...|R8a|R8b|R9|R10|R11>

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <signal.h>

#include "../2026-12-21_stage-c-permutation-vs-arx/stage_c_kernels.h"
#include "stage_a_kernels.h"

// ----------------------------------------------------------------------
// Parsing Helpers
// ----------------------------------------------------------------------

typedef struct {
    bool       is_c0_ref;
    sa_base_t  base;
    sa_li_t    li_var;
    sa_round_t rvar;
    char       name[32];
} sa_spec_t;

static int parse_nid(const char *s, sa_nid_t *out) {
    for (int i = 0; i < SA_NUM_NIDS; ++i) {
        if (strcmp(s, SA_NID_NAMES[i]) == 0) {
            *out = (sa_nid_t)i;
            return 0;
        }
    }
    return -1;
}

static int parse_spec(const char *s, sa_spec_t *out) {
    memset(out, 0, sizeof(*out));
    snprintf(out->name, sizeof(out->name), "%s", s);
    if (strcmp(s, "C0_REF") == 0) {
        out->is_c0_ref = true;
        return 0;
    }
    char buf[64];
    snprintf(buf, sizeof(buf), "%s", s);
    char *p1 = strchr(buf, '_');
    if (!p1) return -1;
    *p1++ = '\0';
    char *p2 = strchr(p1, '_');
    if (!p2) return -1;
    *p2++ = '\0';

    bool ok_b = false, ok_l = false, ok_r = false;
    for (int i = 0; i < SA_NUM_BASES; ++i) {
        if (strcmp(buf, SA_BASE_NAMES[i]) == 0) { out->base = (sa_base_t)i; ok_b = true; break; }
    }
    for (int i = 0; i < SA_NUM_LIS; ++i) {
        if (strcmp(p1, SA_LI_NAMES[i]) == 0) { out->li_var = (sa_li_t)i; ok_l = true; break; }
    }
    for (int i = 0; i < SA_NUM_ROUNDS; ++i) {
        if (strcmp(p2, SA_ROUND_NAMES[i]) == 0) { out->rvar = (sa_round_t)i; ok_r = true; break; }
    }
    return (ok_b && ok_l && ok_r) ? 0 : -1;
}

static double now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static int cmp_double(const void *a, const void *b) {
    double da = *(const double *)a, db = *(const double *)b;
    return (da < db) ? -1 : (da > db);
}

// Stage C C0 reference dispatchers for direct thermal-matched bench comparison
static void sc_c0_dispatch(sa_nid_t nid, uint32_t key, uint32_t addr, size_t count, uint32_t *out) {
    switch (nid) {
        case SA_N_256: sc_orbit_buf_256(SC_C0_SWAP, key, addr, count, out); break;
        case SA_N_64:  sc_orbit_buf_64(SC_C0_SWAP, key, addr, count, out);  break;
        case SA_N_32:  sc_orbit_buf_32(SC_C0_SWAP, key, addr, count, out);  break;
        case SA_N_16:  sc_orbit_buf_16(SC_C0_SWAP, key, addr, count, out);  break;
        case SA_N_8:   sc_orbit_buf_8(SC_C0_SWAP, key, addr, count, out);   break;
        case SA_N_4:   sc_orbit_buf_4(SC_C0_SWAP, key, addr, count, out);   break;
        default: break;
    }
}

static void sc_c0_x8_dispatch(
    sa_nid_t nid, const uint32_t keys[8], const uint32_t addrs[8], size_t count, uint32_t *out) {
    switch (nid) {
        case SA_N_256: sc_orbit_x8_buf_256(SC_C0_SWAP, keys, addrs, count, out); break;
        case SA_N_64:  sc_orbit_x8_buf_64(SC_C0_SWAP, keys, addrs, count, out);  break;
        case SA_N_32:  sc_orbit_x8_buf_32(SC_C0_SWAP, keys, addrs, count, out);  break;
        case SA_N_16:  sc_orbit_x8_buf_16(SC_C0_SWAP, keys, addrs, count, out);  break;
        case SA_N_8:   sc_orbit_x8_buf_8(SC_C0_SWAP, keys, addrs, count, out);   break;
        case SA_N_4:   sc_orbit_x8_buf_4(SC_C0_SWAP, keys, addrs, count, out);   break;
        default: break;
    }
}

static void sc_cand_dispatch(
    sa_nid_t nid, sc_cand_t cand, uint32_t key, uint32_t addr, size_t count, uint32_t *out) {
    switch (nid) {
        case SA_N_256: sc_orbit_buf_256(cand, key, addr, count, out); break;
        case SA_N_64:  sc_orbit_buf_64(cand, key, addr, count, out);  break;
        case SA_N_32:  sc_orbit_buf_32(cand, key, addr, count, out);  break;
        case SA_N_16:  sc_orbit_buf_16(cand, key, addr, count, out);  break;
        case SA_N_8:   sc_orbit_buf_8(cand, key, addr, count, out);   break;
        case SA_N_4:   sc_orbit_buf_4(cand, key, addr, count, out);   break;
        default: break;
    }
}

// ----------------------------------------------------------------------
// Mode: verify (Gate 1 Stage-C parity, Gate 2 canary bounds, Gate 3 AVX2 x8)
// ----------------------------------------------------------------------

static int cmd_verify(void) {
    printf("=== Stage A Verification Gates ===\n");

    // Gate 1: Bit-exact parity of C5_L0_R0 & C6_L0_R0 vs Stage C stage_c_kernels.h
    {
        uint32_t buf_a[4096], buf_c[4096];
        const sa_nid_t nids[6] = {SA_N_256, SA_N_64, SA_N_32, SA_N_16, SA_N_8, SA_N_4};
        const sa_base_t bases[3] = {SA_BASE_C5, SA_BASE_C6, SA_BASE_DEAD};
        const sc_cand_t sc_map[3] = {SC_C5_WEYL128, SC_C6_WEYL256, SC_C4_DEAD};
        int checks = 0;

        for (int ni = 0; ni < 6; ++ni) {
            sa_nid_t nid = nids[ni];
            uint32_t N = SA_NID_N[nid];
            size_t ks[6] = {1u, N - 1u, N, 2u * N, 4u * N, 16u * N};
            for (int bi = 0; bi < 3; ++bi) {
                for (uint32_t s = 0; s < 64u; ++s) {
                    uint32_t key = sa_fmix32(s * 0x9e3779b9u + 17u);
                    uint32_t addr = sa_fmix32(s * 0x85ebca6bu + 99u);
                    for (int ki = 0; ki < 6; ++ki) {
                        size_t K = ks[ki];
                        sa_orbit_buf(bases[bi], SA_LI_L0, SA_R0, nid, key, addr, K, buf_a);
                        sc_cand_dispatch(nid, sc_map[bi], key, addr, K, buf_c);
                        if (memcmp(buf_a, buf_c, K * sizeof(uint32_t)) != 0) {
                            fprintf(stderr, "GATE 1 FAIL: base=%s N=%u seed=%u K=%zu\n",
                                    SA_BASE_NAMES[bases[bi]], N, s, K);
                            return 1;
                        }
                        checks++;
                    }
                }
            }
        }
        printf("[PASS] Gate 1: Stage-C bit-exact parity for C5/C6/DEAD L0 R0 "
               "(%d checks across N=256..4, 64 seeds x 6 K)\n", checks);
    }

    // Gate 2: Canary bounds safety & determinism across all N=256..1, bases, L0..L3, R0..R11
    {
        uint32_t cyc_buf[256];
        uint32_t ref_buf[256];
        int checks = 0;
        for (int ni = 0; ni < SA_NUM_NIDS; ++ni) {
            sa_nid_t nid = (sa_nid_t)ni;
            for (int bi = 0; bi < SA_NUM_BASES; ++bi) {
                sa_base_t base = (sa_base_t)bi;
                int max_li = (base == SA_BASE_DEAD) ? 1 : SA_NUM_LIS;
                for (int li = 0; li < max_li; ++li) {
                    for (int ri = 0; ri < SA_NUM_ROUNDS; ++ri) {
                        sa_state_t st1, st2;
                        sa_fill_canaries(&st1);
                        sa_fill_canaries(&st2);
                        uint32_t key = 0x12345678u ^ ((uint32_t)ni * 0x9e3779b9u) ^ (uint32_t)ri;
                        uint32_t addr = 0x9abcdef0u ^ ((uint32_t)li * 0x85ebca6bu);

                        sa_init(&st1, base, (sa_li_t)li, (sa_round_t)ri, nid, key, addr);
                        sa_init(&st2, base, (sa_li_t)li, (sa_round_t)ri, nid, key, addr);
                        if (!sa_check_canaries(&st1)) {
                            fprintf(stderr, "GATE 2 FAIL (init): N=%s base=%s L=%s R=%s\n",
                                    SA_NID_NAMES[nid], SA_BASE_NAMES[base],
                                    SA_LI_NAMES[li], SA_ROUND_NAMES[ri]);
                            return 1;
                        }
                        for (int c = 0; c < 64; ++c) {
                            sa_full_cycle(&st1, cyc_buf);
                            sa_full_cycle(&st2, ref_buf);
                            if (memcmp(cyc_buf, ref_buf, SA_NID_CYC[nid] * sizeof(uint32_t)) != 0) {
                                fprintf(stderr, "GATE 2 FAIL (nondet): N=%s base=%s L=%s R=%s cyc=%d\n",
                                        SA_NID_NAMES[nid], SA_BASE_NAMES[base],
                                        SA_LI_NAMES[li], SA_ROUND_NAMES[ri], c);
                                return 1;
                            }
                            if (!sa_check_canaries(&st1)) {
                                fprintf(stderr, "GATE 2 FAIL (OOB full): N=%s base=%s L=%s R=%s cyc=%d\n",
                                        SA_NID_NAMES[nid], SA_BASE_NAMES[base],
                                        SA_LI_NAMES[li], SA_ROUND_NAMES[ri], c);
                                return 1;
                            }
                        }
                        // Also check single-cycle lazy init & tail cycle bounds
                        sa_fill_canaries(&st1);
                        sa_init_single(&st1, nid, (sa_round_t)ri, key, addr);
                        sa_tail_cycle(&st1, SA_NID_CYC[nid], cyc_buf);
                        if (!sa_check_canaries(&st1)) {
                            fprintf(stderr, "GATE 2 FAIL (OOB tail): N=%s R=%s\n",
                                    SA_NID_NAMES[nid], SA_ROUND_NAMES[ri]);
                            return 1;
                        }
                        checks++;
                    }
                }
            }
        }
        printf("[PASS] Gate 2: Canary bounds safety & determinism across all N=256..1 "
               "(%d state configurations x 64 cycles + tail, 0 OOB)\n", checks);
    }

    // Gate 3: Exact mod3 boundary test + AVX2 x8 vs 8 scalar parity for ALL configs
    {
        // First test sa_mod3_x8 on adversarial uint32_t edge cases + 1024 random vectors
        const uint32_t edge[16] = {
            0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u,
            0x7ffffffdu, 0x7ffffffeu, 0x7fffffffu, 0x80000000u,
            0xfffffffcu, 0xfffffffdu, 0xfffffffeu, 0xffffffffu
        };
        for (int b = 0; b < 2; ++b) {
            sa_u32x8 vx;
            memcpy(&vx, &edge[b * 8], 32);
            sa_u32x8 vr = sa_mod3_x8(vx);
            uint32_t r_arr[8];
            memcpy(r_arr, &vr, 32);
            for (int lane = 0; lane < 8; ++lane) {
                uint32_t exp = edge[b * 8 + lane] % 3u;
                if (r_arr[lane] != exp) {
                    fprintf(stderr, "GATE 3a FAIL (mod3 edge): x=0x%08x got=%u exp=%u\n",
                            edge[b * 8 + lane], r_arr[lane], exp);
                    return 1;
                }
            }
        }
        for (uint32_t t = 0; t < 1024u; ++t) {
            uint32_t in_arr[8], r_arr[8];
            for (int lane = 0; lane < 8; ++lane) {
                in_arr[lane] = sa_fmix32(t * 8u + (uint32_t)lane + 0x13579bdfu);
            }
            sa_u32x8 vx;
            memcpy(&vx, in_arr, 32);
            sa_u32x8 vr = sa_mod3_x8(vx);
            memcpy(r_arr, &vr, 32);
            for (int lane = 0; lane < 8; ++lane) {
                if (r_arr[lane] != (in_arr[lane] % 3u)) {
                    fprintf(stderr, "GATE 3a FAIL (mod3 rand): x=0x%08x\n", in_arr[lane]);
                    return 1;
                }
            }
        }

        uint32_t out_x8[2048 * 8];
        uint32_t out_sc[2048];
        int checks = 0;
        for (int ni = 0; ni < SA_NUM_NIDS; ++ni) {
            sa_nid_t nid = (sa_nid_t)ni;
            size_t cyc = SA_NID_CYC[nid];
            size_t ks[4] = {1u, cyc, 2u * cyc + 1u, (cyc >= 255u) ? (4u * cyc) : (8u * cyc)};
            uint32_t keys[8], addrs[8];
            for (uint32_t lane = 0; lane < 8u; ++lane) {
                keys[lane]  = sa_fmix32(lane * 0x9e3779b9u + (uint32_t)ni * 31u + 7u);
                addrs[lane] = sa_fmix32(lane * 0x85ebca6bu + (uint32_t)ni * 19u + 3u);
            }
            for (int bi = 0; bi < SA_NUM_BASES; ++bi) {
                sa_base_t base = (sa_base_t)bi;
                int max_li = (base == SA_BASE_DEAD) ? 1 : SA_NUM_LIS;
                for (int li = 0; li < max_li; ++li) {
                    for (int ri = 0; ri < SA_NUM_ROUNDS; ++ri) {
                        for (int ki = 0; ki < 4; ++ki) {
                            size_t K = ks[ki];
                            sa_orbit_x8_buf(base, (sa_li_t)li, (sa_round_t)ri, nid,
                                            keys, addrs, K, out_x8);
                            for (int lane = 0; lane < 8; ++lane) {
                                sa_orbit_buf(base, (sa_li_t)li, (sa_round_t)ri, nid,
                                             keys[lane], addrs[lane], K, out_sc);
                                for (size_t k = 0; k < K; ++k) {
                                    if (out_x8[k * 8u + (size_t)lane] != out_sc[k]) {
                                        fprintf(stderr, "GATE 3b FAIL: N=%s base=%s L=%s R=%s K=%zu lane=%d k=%zu\n",
                                                SA_NID_NAMES[nid], SA_BASE_NAMES[base],
                                                SA_LI_NAMES[li], SA_ROUND_NAMES[ri], K, lane, k);
                                        return 1;
                                    }
                                }
                            }
                            checks++;
                        }
                    }
                }
            }
        }
        printf("[PASS] Gate 3: mod3_x8 exactness + AVX2 x8 vs 8 scalar parity "
               "(%d checks across all N=256..1 x base x L x R, 0 mismatches)\n", checks);
    }

    printf("ALL STAGE A GATES PASSED.\n");
    return 0;
}

// ----------------------------------------------------------------------
// Mode: stream (PractRand stdin32 feeder)
// ----------------------------------------------------------------------

static int cmd_stream(int argc, char **argv) {
    if (argc < 5) {
        fprintf(stderr, "Usage: %s stream <SPEC> <N> <cont|corr_seq|corr_addr|corr_bitplane> [seed]\n", argv[0]);
        return 1;
    }
    sa_spec_t spec;
    sa_nid_t nid;
    if (parse_spec(argv[2], &spec) != 0 || spec.is_c0_ref) {
        fprintf(stderr, "Invalid spec: %s\n", argv[2]);
        return 1;
    }
    if (parse_nid(argv[3], &nid) != 0) {
        fprintf(stderr, "Invalid N: %s\n", argv[3]);
        return 1;
    }
    const char *mode = argv[4];
    uint32_t seed = (argc >= 6) ? (uint32_t)strtoul(argv[5], NULL, 0) : 42u;
    signal(SIGPIPE, SIG_IGN);

    if (strcmp(mode, "cont") == 0) {
        sa_state_t st;
        sa_init(&st, spec.base, spec.li_var, spec.rvar, nid, seed, 0u);
        const size_t cyc = SA_NID_CYC[nid];
        const size_t batches = (16384u / cyc) ? (16384u / cyc) : 1u;
        const size_t buf_words = batches * cyc;
        uint32_t *buf = (uint32_t *)malloc(buf_words * sizeof(uint32_t));
        if (!buf) return 1;
        for (;;) {
            uint32_t *p = buf;
            for (size_t b = 0; b < batches; ++b) {
                sa_full_cycle(&st, p);
                p += cyc;
            }
            if (fwrite(buf, sizeof(uint32_t), buf_words, stdout) != buf_words) break;
        }
        free(buf);
        return 0;
    }

    // For N=1,2,3 ensure K >= 8 (corr_seq/addr) or K >= 4 (corr_bitplane) so multi-cycle runs!
    uint32_t eff_n = SA_NID_N[nid];
    if (eff_n < 2u) eff_n = 2u;
    size_t K = (strcmp(mode, "corr_bitplane") == 0) ? (size_t)(2u * eff_n) : (size_t)(4u * eff_n);
    size_t streams_per_buf = (16384u / K) ? (16384u / K) : 1u;
    size_t buf_words = streams_per_buf * K;
    uint32_t *buf = (uint32_t *)malloc(buf_words * sizeof(uint32_t));
    if (!buf) return 1;

    uint32_t ctr = 0u;
    if (strcmp(mode, "corr_seq") == 0) {
        for (;;) {
            for (size_t s = 0; s < streams_per_buf; ++s) {
                sa_orbit_buf(spec.base, spec.li_var, spec.rvar, nid, ctr++, seed, K, buf + s * K);
            }
            if (fwrite(buf, sizeof(uint32_t), buf_words, stdout) != buf_words) break;
        }
    } else if (strcmp(mode, "corr_addr") == 0) {
        for (;;) {
            for (size_t s = 0; s < streams_per_buf; ++s) {
                sa_orbit_buf(spec.base, spec.li_var, spec.rvar, nid, seed, ctr++, K, buf + s * K);
            }
            if (fwrite(buf, sizeof(uint32_t), buf_words, stdout) != buf_words) break;
        }
    } else if (strcmp(mode, "corr_bitplane") == 0) {
        for (;;) {
            for (size_t s = 0; s < streams_per_buf; ++s) {
                uint32_t g = ctr ^ (ctr >> 1);
                uint32_t k = (g & 0xFFFFu) ^ seed;
                uint32_t a = (ctr >> 16);
                ctr++;
                sa_orbit_buf(spec.base, spec.li_var, spec.rvar, nid, k, a, K, buf + s * K);
            }
            if (fwrite(buf, sizeof(uint32_t), buf_words, stdout) != buf_words) break;
        }
    } else {
        fprintf(stderr, "Unknown stream mode: %s\n", mode);
        free(buf);
        return 1;
    }
    free(buf);
    return 0;
}

// ----------------------------------------------------------------------
// Mode: sac_bic (Multi-cycle SAC + Bit Independence Criterion + Inter-cycle)
// ----------------------------------------------------------------------

typedef struct {
    double sac_c0_pp;
    double bic_c0_pp;
    double sac_c1_pp;
    double bic_c1_pp;
    double sac_c7_pp;
    double bic_c7_pp;
    double inter_01_pp;
    double inter_17_pp;
} sa_sac_bic_res_t;

static void compute_sac_bic_from_deltas(
    const uint32_t *deltas, size_t trials, double *sac_max_pp, double *bic_max_pp) {
    size_t n_words = (trials + 63u) / 64u;
    uint64_t *bp = (uint64_t *)calloc(32u * n_words, sizeof(uint64_t));
    if (!bp) exit(1);

    for (size_t t = 0; t < trials; ++t) {
        uint32_t d = deltas[t];
        size_t w = t >> 6;
        uint64_t bit = 1ull << (t & 63u);
        for (int j = 0; j < 32; ++j) {
            if ((d >> j) & 1u) bp[(size_t)j * n_words + w] |= bit;
        }
    }

    double max_sac = 0.0;
    for (int j = 0; j < 32; ++j) {
        size_t ones = 0;
        const uint64_t *row = &bp[(size_t)j * n_words];
        for (size_t w = 0; w < n_words; ++w) ones += (size_t)__builtin_popcountll(row[w]);
        double pp = fabs(((double)ones / (double)trials) - 0.5) * 100.0;
        if (pp > max_sac) max_sac = pp;
    }

    double max_bic = 0.0;
    for (int j = 0; j < 32; ++j) {
        const uint64_t *rj = &bp[(size_t)j * n_words];
        for (int k = j + 1; k < 32; ++k) {
            const uint64_t *rk = &bp[(size_t)k * n_words];
            size_t diff_cnt = 0;
            for (size_t w = 0; w < n_words; ++w) {
                diff_cnt += (size_t)__builtin_popcountll(rj[w] ^ rk[w]);
            }
            double pp = fabs(((double)diff_cnt / (double)trials) - 0.5) * 100.0;
            if (pp > max_bic) max_bic = pp;
        }
    }

    free(bp);
    *sac_max_pp = max_sac;
    *bic_max_pp = max_bic;
}

static sa_sac_bic_res_t eval_sac_bic(const sa_spec_t *spec, sa_nid_t nid, size_t trials) {
    const size_t cyc = SA_NID_CYC[nid];
    const size_t n_cycles = 8u;
    const size_t total = n_cycles * cyc;
    // Sample last word of cycle 0 (captures intra-cycle feedback), plus word 0 of cycle 1 and cycle 7
    const size_t idx_c0 = cyc - 1u;
    const size_t idx_c1 = 1u * cyc;
    const size_t idx_c7 = 7u * cyc;

    uint32_t *out0 = (uint32_t *)malloc(total * sizeof(uint32_t));
    uint32_t *out1 = (uint32_t *)malloc(total * sizeof(uint32_t));
    uint32_t *d_c0 = (uint32_t *)malloc(trials * sizeof(uint32_t));
    uint32_t *d_c1 = (uint32_t *)malloc(trials * sizeof(uint32_t));
    uint32_t *d_c7 = (uint32_t *)malloc(trials * sizeof(uint32_t));
    uint32_t inter_01[32] = {0}, inter_17[32] = {0};

    for (size_t t = 0; t < trials; ++t) {
        uint32_t key  = sa_fmix32((uint32_t)t * 0x9e3779b9u + 0x12345u);
        uint32_t addr = sa_fmix32((uint32_t)t * 0x85ebca6bu + 0x6789au);
        uint32_t flip_bit = (uint32_t)(t & 31u);
        // Alternate flipping key bit (even t) and addr bit (odd t)
        uint32_t key2  = ((t & 32u) == 0u) ? (key ^ (1u << flip_bit)) : key;
        uint32_t addr2 = ((t & 32u) != 0u) ? (addr ^ (1u << flip_bit)) : addr;

        sa_orbit_buf(spec->base, spec->li_var, spec->rvar, nid, key, addr, total, out0);
        sa_orbit_buf(spec->base, spec->li_var, spec->rvar, nid, key2, addr2, total, out1);

        d_c0[t] = out0[idx_c0] ^ out1[idx_c0];
        d_c1[t] = out0[idx_c1] ^ out1[idx_c1];
        d_c7[t] = out0[idx_c7] ^ out1[idx_c7];

        uint32_t eq01 = ~(out0[0u * cyc] ^ out0[1u * cyc]);
        uint32_t eq17 = ~(out0[1u * cyc] ^ out0[7u * cyc]);
        for (int b = 0; b < 32; ++b) {
            inter_01[b] += (eq01 >> b) & 1u;
            inter_17[b] += (eq17 >> b) & 1u;
        }
    }

    sa_sac_bic_res_t res;
    compute_sac_bic_from_deltas(d_c0, trials, &res.sac_c0_pp, &res.bic_c0_pp);
    compute_sac_bic_from_deltas(d_c1, trials, &res.sac_c1_pp, &res.bic_c1_pp);
    compute_sac_bic_from_deltas(d_c7, trials, &res.sac_c7_pp, &res.bic_c7_pp);

    res.inter_01_pp = 0.0;
    res.inter_17_pp = 0.0;
    for (int b = 0; b < 32; ++b) {
        double p01 = fabs(((double)inter_01[b] / (double)trials) - 0.5) * 100.0;
        double p17 = fabs(((double)inter_17[b] / (double)trials) - 0.5) * 100.0;
        if (p01 > res.inter_01_pp) res.inter_01_pp = p01;
        if (p17 > res.inter_17_pp) res.inter_17_pp = p17;
    }

    free(out0); free(out1); free(d_c0); free(d_c1); free(d_c7);
    return res;
}

static int parse_nid_csv(const char *csv, sa_nid_t *out, int max_n) {
    char buf[256];
    snprintf(buf, sizeof(buf), "%s", csv);
    int cnt = 0;
    char *tok = strtok(buf, ",");
    while (tok && cnt < max_n) {
        if (parse_nid(tok, &out[cnt]) != 0) return -1;
        cnt++;
        tok = strtok(NULL, ",");
    }
    return cnt;
}

static int cmd_sac_bic_batch(int argc, char **argv) {
    if (argc < 4) {
        fprintf(stderr, "Usage: %s sac_bic_batch <N1,N2,...> <SPEC1> [SPEC2 ...]\n", argv[0]);
        return 1;
    }
    sa_nid_t nids[SA_NUM_NIDS];
    int n_cnt = parse_nid_csv(argv[2], nids, SA_NUM_NIDS);
    if (n_cnt <= 0) { fprintf(stderr, "Invalid N list: %s\n", argv[2]); return 1; }

    const size_t trials = 4096u;
    printf("spec,N,trials,sac_c0_pp,bic_c0_pp,sac_c1_pp,bic_c1_pp,sac_c7_pp,bic_c7_pp,inter_01_pp,inter_17_pp\n");
    for (int ni = 0; ni < n_cnt; ++ni) {
        for (int si = 3; si < argc; ++si) {
            sa_spec_t spec;
            if (parse_spec(argv[si], &spec) != 0 || spec.is_c0_ref) {
                fprintf(stderr, "Invalid spec: %s\n", argv[si]);
                return 1;
            }
            sa_sac_bic_res_t r = eval_sac_bic(&spec, nids[ni], trials);
            printf("%s,%s,%zu,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f\n",
                   spec.name, SA_NID_NAMES[nids[ni]], trials,
                   r.sac_c0_pp, r.bic_c0_pp, r.sac_c1_pp, r.bic_c1_pp,
                   r.sac_c7_pp, r.bic_c7_pp, r.inter_01_pp, r.inter_17_pp);
            fflush(stdout);
        }
    }
    return 0;
}

// ----------------------------------------------------------------------
// Mode: bench & bench_k (Scalar & AVX2 x8, median of 7 trials)
// ----------------------------------------------------------------------

static int cmd_bench(int argc, char **argv) {
    if (argc < 4) {
        fprintf(stderr, "Usage: %s bench <N1,N2,...> <SPEC1|C0_REF> [SPEC2 ...]\n", argv[0]);
        return 1;
    }
    sa_nid_t nids[SA_NUM_NIDS];
    int n_cnt = parse_nid_csv(argv[2], nids, SA_NUM_NIDS);
    if (n_cnt <= 0) { fprintf(stderr, "Invalid N list\n"); return 1; }

    const size_t TARGET_WORDS = 8u * 1024u * 1024u; // 32 MiB per trial
    const int TRIALS = 7;
    uint32_t *buf_sc = (uint32_t *)aligned_alloc(64, 4096u * sizeof(uint32_t));
    uint32_t *buf_x8 = (uint32_t *)aligned_alloc(64, 4096u * 8u * sizeof(uint32_t));
    if (!buf_sc || !buf_x8) return 1;

    printf("N,K,spec,scalar_MiB_s,x8_MiB_s,scalar_ns_word,x8_ns_word\n");
    volatile uint32_t sink = 0u;

    for (int ni = 0; ni < n_cnt; ++ni) {
        sa_nid_t nid = nids[ni];
        uint32_t N = SA_NID_N[nid];
        size_t K = 16u * (size_t)((N >= 4u) ? N : 4u);
        size_t iters_sc = TARGET_WORDS / K;
        size_t iters_x8 = TARGET_WORDS / (K * 8u);
        if (iters_sc < 1u) iters_sc = 1u;
        if (iters_x8 < 1u) iters_x8 = 1u;

        for (int si = 3; si < argc; ++si) {
            sa_spec_t spec;
            if (parse_spec(argv[si], &spec) != 0) {
                fprintf(stderr, "Invalid spec: %s\n", argv[si]);
                return 1;
            }
            if (spec.is_c0_ref && N < 4u) continue;

            double sc_rates[TRIALS], x8_rates[TRIALS];
            for (int tr = 0; tr < TRIALS; ++tr) {
                uint32_t acc = 0u;
                double t0 = now_sec();
                for (size_t it = 0; it < iters_sc; ++it) {
                    if (spec.is_c0_ref) {
                        sc_c0_dispatch(nid, (uint32_t)it, (uint32_t)tr, K, buf_sc);
                    } else {
                        sa_orbit_buf(spec.base, spec.li_var, spec.rvar, nid,
                                     (uint32_t)it, (uint32_t)tr, K, buf_sc);
                    }
                    acc ^= buf_sc[K - 1u];
                }
                double dt = now_sec() - t0;
                sink ^= acc;
                sc_rates[tr] = ((double)(iters_sc * K * 4u) / (1024.0 * 1024.0)) / dt;
            }
            for (int tr = 0; tr < TRIALS; ++tr) {
                uint32_t acc = 0u;
                uint32_t keys[8], addrs[8];
                for (uint32_t lane = 0; lane < 8u; ++lane) addrs[lane] = (uint32_t)tr + lane;
                double t0 = now_sec();
                for (size_t it = 0; it < iters_x8; ++it) {
                    for (uint32_t lane = 0; lane < 8u; ++lane) keys[lane] = (uint32_t)(it * 8u + lane);
                    if (spec.is_c0_ref) {
                        sc_c0_x8_dispatch(nid, keys, addrs, K, buf_x8);
                    } else {
                        sa_orbit_x8_buf(spec.base, spec.li_var, spec.rvar, nid,
                                        keys, addrs, K, buf_x8);
                    }
                    acc ^= buf_x8[(K - 1u) * 8u];
                }
                double dt = now_sec() - t0;
                sink ^= acc;
                x8_rates[tr] = ((double)(iters_x8 * K * 8u * 4u) / (1024.0 * 1024.0)) / dt;
            }
            qsort(sc_rates, TRIALS, sizeof(double), cmp_double);
            qsort(x8_rates, TRIALS, sizeof(double), cmp_double);
            double sc_med = sc_rates[TRIALS / 2];
            double x8_med = x8_rates[TRIALS / 2];
            double sc_ns_w = (4.0 * 1e9) / (sc_med * 1024.0 * 1024.0);
            double x8_ns_w = (4.0 * 1e9) / (x8_med * 1024.0 * 1024.0);
            printf("%s,%zu,%s,%.1f,%.1f,%.3f,%.3f\n",
                   SA_NID_NAMES[nid], K, spec.name, sc_med, x8_med, sc_ns_w, x8_ns_w);
            fflush(stdout);
        }
    }
    (void)sink;
    free(buf_sc);
    free(buf_x8);
    return 0;
}

static int cmd_bench_k(int argc, char **argv) {
    if (argc < 4) {
        fprintf(stderr, "Usage: %s bench_k <N1,N2,...> <SPEC1|C0_REF> [SPEC2 ...]\n", argv[0]);
        return 1;
    }
    sa_nid_t nids[SA_NUM_NIDS];
    int n_cnt = parse_nid_csv(argv[2], nids, SA_NUM_NIDS);
    if (n_cnt <= 0) return 1;

    const int TRIALS = 7;
    uint32_t *buf_sc = (uint32_t *)aligned_alloc(64, 4096u * sizeof(uint32_t));
    uint32_t *buf_x8 = (uint32_t *)aligned_alloc(64, 4096u * 8u * sizeof(uint32_t));
    if (!buf_sc || !buf_x8) return 1;

    printf("N,regime,K,spec,scalar_MiB_s,x8_MiB_s,scalar_ns_call,x8_ns_call_per_stream\n");
    volatile uint32_t sink = 0u;

    for (int ni = 0; ni < n_cnt; ++ni) {
        sa_nid_t nid = nids[ni];
        uint32_t N = SA_NID_N[nid];
        uint32_t cyc = SA_NID_CYC[nid];
        struct { const char *lbl; size_t K; } regimes[4] = {
            {"K1_lazy",      1u},
            {"K_cyc_lazy",   cyc},
            {"K_cyc_plus1",  cyc + 1u},
            {"K_16N",        16u * (size_t)((N >= 4u) ? N : 4u)}
        };
        for (int r = 0; r < 4; ++r) {
            size_t K = regimes[r].K;
            if (r == 1 && K == 1u) continue; // avoid duplicate K=1 for N=1,2
            size_t target_w = (K <= 8u) ? (512u * 1024u) : (4u * 1024u * 1024u);
            size_t iters_sc = target_w / K;
            size_t iters_x8 = target_w / (K * 8u);
            if (iters_sc < 16u) iters_sc = 16u;
            if (iters_x8 < 8u)  iters_x8 = 8u;

            for (int si = 3; si < argc; ++si) {
                sa_spec_t spec;
                if (parse_spec(argv[si], &spec) != 0) return 1;
                if (spec.is_c0_ref && N < 4u) continue;

                double sc_rates[TRIALS], x8_rates[TRIALS];
                double sc_ns[TRIALS], x8_ns[TRIALS];
                for (int tr = 0; tr < TRIALS; ++tr) {
                    uint32_t acc = 0u;
                    double t0 = now_sec();
                    for (size_t it = 0; it < iters_sc; ++it) {
                        if (spec.is_c0_ref) sc_c0_dispatch(nid, (uint32_t)it, (uint32_t)tr, K, buf_sc);
                        else sa_orbit_buf(spec.base, spec.li_var, spec.rvar, nid, (uint32_t)it, (uint32_t)tr, K, buf_sc);
                        acc ^= buf_sc[K - 1u];
                    }
                    double dt = now_sec() - t0;
                    sink ^= acc;
                    sc_rates[tr] = ((double)(iters_sc * K * 4u) / (1024.0 * 1024.0)) / dt;
                    sc_ns[tr] = (dt * 1e9) / (double)iters_sc;
                }
                for (int tr = 0; tr < TRIALS; ++tr) {
                    uint32_t acc = 0u;
                    uint32_t keys[8], addrs[8];
                    for (uint32_t lane = 0; lane < 8u; ++lane) addrs[lane] = (uint32_t)tr + lane;
                    double t0 = now_sec();
                    for (size_t it = 0; it < iters_x8; ++it) {
                        for (uint32_t lane = 0; lane < 8u; ++lane) keys[lane] = (uint32_t)(it * 8u + lane);
                        if (spec.is_c0_ref) sc_c0_x8_dispatch(nid, keys, addrs, K, buf_x8);
                        else sa_orbit_x8_buf(spec.base, spec.li_var, spec.rvar, nid, keys, addrs, K, buf_x8);
                        acc ^= buf_x8[(K - 1u) * 8u];
                    }
                    double dt = now_sec() - t0;
                    sink ^= acc;
                    x8_rates[tr] = ((double)(iters_x8 * K * 8u * 4u) / (1024.0 * 1024.0)) / dt;
                    x8_ns[tr] = (dt * 1e9) / (double)(iters_x8 * 8u);
                }
                qsort(sc_rates, TRIALS, sizeof(double), cmp_double);
                qsort(x8_rates, TRIALS, sizeof(double), cmp_double);
                qsort(sc_ns, TRIALS, sizeof(double), cmp_double);
                qsort(x8_ns, TRIALS, sizeof(double), cmp_double);
                printf("%s,%s,%zu,%s,%.1f,%.1f,%.2f,%.2f\n",
                       SA_NID_NAMES[nid], regimes[r].lbl, K, spec.name,
                       sc_rates[TRIALS/2], x8_rates[TRIALS/2],
                       sc_ns[TRIALS/2], x8_ns[TRIALS/2]);
                fflush(stdout);
            }
        }
    }
    (void)sink;
    free(buf_sc);
    free(buf_x8);
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <verify|stream|sac_bic_batch|bench|bench_k> ...\n", argv[0]);
        return 1;
    }
    if (strcmp(argv[1], "verify") == 0)        return cmd_verify();
    if (strcmp(argv[1], "stream") == 0)        return cmd_stream(argc, argv);
    if (strcmp(argv[1], "sac_bic_batch") == 0) return cmd_sac_bic_batch(argc, argv);
    if (strcmp(argv[1], "bench") == 0)         return cmd_bench(argc, argv);
    if (strcmp(argv[1], "bench_k") == 0)       return cmd_bench_k(argc, argv);
    fprintf(stderr, "Unknown subcommand: %s\n", argv[1]);
    return 1;
}
