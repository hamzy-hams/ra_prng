// stage_c_tool.c
// Unified Stage C verification, streaming emitter (PractRand), multi-cycle SAC/correlation
// diagnostic, and Scalar vs AVX2 x8 benchmark tool.
//
// Usage:
//   ./stage_c_tool verify
//   ./stage_c_tool stream <C0..C6> <N> <cont|corr_seq|corr_addr|corr_bitplane> [seed]
//   ./stage_c_tool sac_multi <N>
//   ./stage_c_tool bench [C0 C2 C5 C6 ...]
//   ./stage_c_tool bench_k [C0 C2 C5 C6 ...]

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <signal.h>

#include "../../src/ra_core/c/ra_core.h"
#include "stage_c_kernels.h"

static const int SC_N_LIST[6] = {256, 64, 32, 16, 8, 4};

static int parse_cand(const char *s, sc_cand_t *out) {
    if (strcmp(s, "C0") == 0) { *out = SC_C0_SWAP;     return 0; }
    if (strcmp(s, "C1") == 0) { *out = SC_C1_READONLY; return 0; }
    if (strcmp(s, "C2") == 0) { *out = SC_C2_WEYL;     return 0; }
    if (strcmp(s, "C3") == 0) { *out = SC_C3_RING4;    return 0; }
    if (strcmp(s, "C4") == 0) { *out = SC_C4_DEAD;     return 0; }
    if (strcmp(s, "C5") == 0) { *out = SC_C5_WEYL128;  return 0; }
    if (strcmp(s, "C6") == 0) { *out = SC_C6_WEYL256;  return 0; }
    return -1;
}

static void sc_orbit_dispatch(int N, sc_cand_t cand, uint32_t key, uint32_t addr_hi,
                              size_t count, uint32_t *out) {
    switch (N) {
        case 256: sc_orbit_buf_256(cand, key, addr_hi, count, out); break;
        case 64:  sc_orbit_buf_64(cand, key, addr_hi, count, out);  break;
        case 32:  sc_orbit_buf_32(cand, key, addr_hi, count, out);  break;
        case 16:  sc_orbit_buf_16(cand, key, addr_hi, count, out);  break;
        case 8:   sc_orbit_buf_8(cand, key, addr_hi, count, out);   break;
        case 4:   sc_orbit_buf_4(cand, key, addr_hi, count, out);   break;
        default:  fprintf(stderr, "Unsupported N=%d\n", N); exit(1);
    }
}

static void sc_orbit_x8_dispatch(int N, sc_cand_t cand,
                                 const uint32_t keys[8], const uint32_t addr_his[8],
                                 size_t count, uint32_t *out) {
    switch (N) {
        case 256: sc_orbit_x8_buf_256(cand, keys, addr_his, count, out); break;
        case 64:  sc_orbit_x8_buf_64(cand, keys, addr_his, count, out);  break;
        case 32:  sc_orbit_x8_buf_32(cand, keys, addr_his, count, out);  break;
        case 16:  sc_orbit_x8_buf_16(cand, keys, addr_his, count, out);  break;
        case 8:   sc_orbit_x8_buf_8(cand, keys, addr_his, count, out);   break;
        case 4:   sc_orbit_x8_buf_4(cand, keys, addr_his, count, out);   break;
        default:  fprintf(stderr, "Unsupported N=%d\n", N); exit(1);
    }
}

static double now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

// ----------------------------------------------------------------------
// Mode: verify (Gates 1, 2, 3)
// ----------------------------------------------------------------------

static int cmd_verify(void) {
    // Gate 1: C0 at N=256 bit-exact parity vs locked ra_orbit_v2_buf
    const size_t test_ks[] = {1, 2, 7, 8, 9, 64, 255, 256, 257, 510, 511, 1024, 4096};
    const size_t n_ks = sizeof(test_ks) / sizeof(test_ks[0]);
    uint32_t ref[4096], got[4096];

    for (uint32_t t = 0; t < 64u; ++t) {
        uint32_t key, addr;
        if (t == 0u)      { key = 0u; addr = 0u; }
        else if (t == 1u) { key = 1u; addr = 0u; }
        else if (t == 2u) { key = 0u; addr = 1u; }
        else if (t < 35u) { key = 1u << (t - 3u); addr = 0u; }
        else              { key = t * 0x9e3779b9u; addr = (t ^ 0x5au) * 0x85ebca6bu; }

        for (size_t ki = 0; ki < n_ks; ++ki) {
            size_t K = test_ks[ki];
            memset(ref, 0xA5, K * sizeof(uint32_t));
            memset(got, 0x5A, K * sizeof(uint32_t));
            ra_orbit_v2_buf(key, addr, K, ref);
            sc_orbit_buf_256(SC_C0_SWAP, key, addr, K, got);
            if (memcmp(ref, got, K * sizeof(uint32_t)) != 0) {
                for (size_t w = 0; w < K; ++w) {
                    if (ref[w] != got[w]) {
                        fprintf(stderr,
                            "FAIL Gate 1 (ra_core.h parity): t=%u key=0x%08x addr=0x%08x K=%zu word=%zu ref=0x%08x got=0x%08x\n",
                            t, key, addr, K, w, ref[w], got[w]);
                        return 1;
                    }
                }
            }
        }
    }
    printf("PASS Gate 1: C0 (N=256) bit-exact vs ra_orbit_v2_buf across 64 seeds x 13 K values (1..4096)\n");

    // Gate 2: Single-cycle invariance (K = N - 1 identical across C0..C6; multi-cycle diverges)
    for (int ni = 0; ni < 6; ++ni) {
        int N = SC_N_LIST[ni];
        size_t K0 = (size_t)(N - 1);
        size_t K2 = (N < 32) ? 64u : (size_t)(2 * N);
        uint32_t base0[256], cur0[256];
        uint32_t out2[SC_NUM_CANDS][512];

        for (uint32_t s = 0; s < 8u; ++s) {
            uint32_t key = s * 0x9e3779b9u + 13u;
            uint32_t addr = s * 0x85ebca6bu;
            sc_orbit_dispatch(N, SC_C0_SWAP, key, addr, K0, base0);
            for (int c = 1; c < SC_NUM_CANDS; ++c) {
                sc_orbit_dispatch(N, (sc_cand_t)c, key, addr, K0, cur0);
                if (memcmp(base0, cur0, K0 * sizeof(uint32_t)) != 0) {
                    fprintf(stderr, "FAIL Gate 2 (Cycle-0 invariance): N=%d cand=%s seed=%u\n",
                            N, SC_CAND_NAMES[c], s);
                    return 1;
                }
            }
            for (int c = 0; c < SC_NUM_CANDS; ++c) {
                sc_orbit_dispatch(N, (sc_cand_t)c, key, addr, K2, out2[c]);
            }
            for (int a = 0; a < SC_NUM_CANDS; ++a) {
                for (int b = a + 1; b < SC_NUM_CANDS; ++b) {
                    if (memcmp(out2[a] + K0, out2[b] + K0, (K2 - K0) * sizeof(uint32_t)) == 0) {
                        fprintf(stderr, "FAIL Gate 2 (Multi-cycle divergence): N=%d %s == %s at seed=%u\n",
                                N, SC_CAND_NAMES[a], SC_CAND_NAMES[b], s);
                        return 1;
                    }
                }
            }
        }
    }
    printf("PASS Gate 2: Cycle-0 (K=N-1) 100%% identical across C0..C6 and Cycle>=1 distinct for all N\n");

    // Gate 3: AVX2 x8 bit-exact parity vs 8 scalar calls for all C0..C6 and all N
    uint32_t keys[8], addrs[8];
    for (int l = 0; l < 8; ++l) {
        keys[l]  = (uint32_t)l * 0x9e3779b9u + 0x12345u;
        addrs[l] = (uint32_t)(l + 3) * 0x85ebca6bu;
    }
    uint32_t scalar_out[8][1024];
    uint32_t x8_out[1024 * 8];

    for (int ni = 0; ni < 6; ++ni) {
        int N = SC_N_LIST[ni];
        size_t ks[3] = {(size_t)(N - 1), (size_t)(2 * N), (size_t)(4 * N)};
        for (int ki = 0; ki < 3; ++ki) {
            size_t K = ks[ki];
            for (int c = 0; c < SC_NUM_CANDS; ++c) {
                for (int l = 0; l < 8; ++l) {
                    sc_orbit_dispatch(N, (sc_cand_t)c, keys[l], addrs[l], K, scalar_out[l]);
                }
                sc_orbit_x8_dispatch(N, (sc_cand_t)c, keys, addrs, K, x8_out);
                for (size_t w = 0; w < K; ++w) {
                    for (int l = 0; l < 8; ++l) {
                        if (x8_out[w * 8u + (size_t)l] != scalar_out[l][w]) {
                            fprintf(stderr,
                                "FAIL Gate 3 (AVX2 x8 parity): N=%d cand=%s K=%zu word=%zu lane=%d scalar=0x%08x x8=0x%08x\n",
                                N, SC_CAND_NAMES[c], K, w, l, scalar_out[l][w], x8_out[w * 8u + (size_t)l]);
                            return 1;
                        }
                    }
                }
            }
        }
    }
    printf("PASS Gate 3: AVX2 x8 100%% bit-exact vs scalar for all 7 candidates x 6 N values (K=N-1, 2N, 4N)\n");

    // Gate 4: Algebraic multi-limb carry-cascade & half-period 2^(B-1) anti-periodicity proof (C5 & C6)
    {
        // 4a. Edge-case carry cascades (scalar vs unsigned __int128 and AVX2 x8)
        uint32_t a128[8][4] = {
            {0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0x7FFFFFFFu},
            {0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu},
            {0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu},
            {0x80000000u, 0x7FFFFFFFu, 0xFFFFFFFFu, 0x00000000u},
            {0x00000000u, 0xFFFFFFFFu, 0x00000000u, 0xFFFFFFFFu},
            {0x12345678u, 0x9ABCDEF0u, 0xFEDCBA98u, 0x76543210u},
            {0xFFFFFFFEu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu},
            {0x00000001u, 0x00000000u, 0xFFFFFFFFu, 0x7FFFFFFFu}
        };
        uint32_t b128[8][4] = {
            {0x00000001u, 0x00000000u, 0x00000000u, 0x00000000u},
            {0x00000001u, 0x00000000u, 0x00000000u, 0x00000000u},
            {0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu},
            {0x80000000u, 0x80000000u, 0x00000000u, 0xFFFFFFFFu},
            {0x00000001u, 0x00000001u, 0xFFFFFFFFu, 0x00000001u},
            {0xEDCBA989u, 0x6543210Fu, 0x01234567u, 0x89ABCDEFu},
            {0x00000003u, 0x00000000u, 0x00000000u, 0x00000000u},
            {0xFFFFFFFFu, 0xFFFFFFFFu, 0x00000000u, 0x80000000u}
        };
        sc_u32x8 va[4], vb[4];
        for (int j = 0; j < 4; ++j) {
            uint32_t ta[8], tb[8];
            for (int l = 0; l < 8; ++l) { ta[l] = a128[l][j]; tb[l] = b128[l][j]; }
            memcpy(&va[j], ta, 32);
            memcpy(&vb[j], tb, 32);
        }
        sc_weyl_step_x8(va, vb, 4);
        for (int l = 0; l < 8; ++l) {
            uint32_t s_wc[4];
            memcpy(s_wc, a128[l], sizeof(s_wc));
            sc_weyl_step(s_wc, b128[l], 4);
            unsigned __int128 ua = 0, ub = 0;
            for (int j = 3; j >= 0; --j) {
                ua = (ua << 32) | (unsigned __int128)a128[l][j];
                ub = (ub << 32) | (unsigned __int128)b128[l][j];
            }
            unsigned __int128 uref = ua + ub;
            for (int j = 0; j < 4; ++j) {
                uint32_t expected = (uint32_t)(uref >> (32 * j));
                uint32_t lane_vals[8];
                memcpy(lane_vals, &va[j], 32);
                if (s_wc[j] != expected || lane_vals[l] != expected) {
                    fprintf(stderr,
                        "FAIL Gate 4a (128-bit carry): lane=%d limb=%d exp=0x%08x sc=0x%08x x8=0x%08x\n",
                        l, j, expected, s_wc[j], lane_vals[l]);
                    return 1;
                }
            }
        }

        // 4b. 256-bit full rollover carry cascade (scalar & AVX2 x8)
        uint32_t w256[8] = {
            0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu,
            0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu
        };
        uint32_t one256[8] = {1u, 0u, 0u, 0u, 0u, 0u, 0u, 0u};
        sc_u32x8 vw256[8], vone256[8];
        for (int j = 0; j < 8; ++j) {
            vw256[j] = sc_splat_x8(w256[j]);
            vone256[j] = sc_splat_x8(one256[j]);
        }
        sc_weyl_step(w256, one256, 8);
        sc_weyl_step_x8(vw256, vone256, 8);
        for (int j = 0; j < 8; ++j) {
            uint32_t lv[8];
            memcpy(lv, &vw256[j], 32);
            if (w256[j] != 0u || lv[0] != 0u || lv[7] != 0u) {
                fprintf(stderr, "FAIL Gate 4b (256-bit rollover): limb=%d sc=0x%08x x8=0x%08x\n",
                        j, w256[j], lv[0]);
                return 1;
            }
        }

        // 4c. Exact half-period 2^(B-1) doubling & w_fold anti-periodicity across 64 seeds
        for (uint32_t s = 0; s < 64u; ++s) {
            uint32_t k = s * 0x9e3779b9u + 1u;
            uint32_t a = (s ^ 0xA5u) * 0x85ebca6bu;
            sc_state_4_t st5, st6;
            sc_init_4(&st5, SC_C5_WEYL128, k, a);
            sc_init_4(&st6, SC_C6_WEYL256, k, a);
            if ((st5.sc[0] & 1u) != 1u || (st6.sc[0] & 1u) != 1u) {
                fprintf(stderr, "FAIL Gate 4c (odd increment): seed=%u\n", s);
                return 1;
            }

            // C5: 127 doublings -> 2^127 * S mod 2^128 == {0,0,0,0x80000000}
            uint32_t d5[4];
            memcpy(d5, st5.sc, sizeof(d5));
            for (int bit = 0; bit < 127; ++bit) sc_weyl_step(d5, d5, 4);
            if (d5[0] != 0u || d5[1] != 0u || d5[2] != 0u || d5[3] != 0x80000000u) {
                fprintf(stderr, "FAIL Gate 4c (C5 half-period order): seed=%u\n", s);
                return 1;
            }
            uint32_t f5_0 = sc_weyl128_fold(st5.wc);
            uint32_t wc5_half[4];
            memcpy(wc5_half, st5.wc, sizeof(wc5_half));
            sc_weyl_step(wc5_half, d5, 4);
            uint32_t f5_h = sc_weyl128_fold(wc5_half);
            if ((f5_0 ^ f5_h) != (1u << 22u)) {
                fprintf(stderr, "FAIL Gate 4c (C5 fold flip): seed=%u delta=0x%08x\n", s, f5_0 ^ f5_h);
                return 1;
            }
            sc_weyl_step(d5, d5, 4); // 128th doubling -> 0 mod 2^128
            if ((d5[0] | d5[1] | d5[2] | d5[3]) != 0u) {
                fprintf(stderr, "FAIL Gate 4c (C5 full-period zero): seed=%u\n", s);
                return 1;
            }

            // C6: 255 doublings -> 2^255 * S mod 2^256 == {0..0, 0x80000000}
            uint32_t d6[8];
            memcpy(d6, st6.sc, sizeof(d6));
            for (int bit = 0; bit < 255; ++bit) sc_weyl_step(d6, d6, 8);
            uint32_t lo_or = d6[0] | d6[1] | d6[2] | d6[3] | d6[4] | d6[5] | d6[6];
            if (lo_or != 0u || d6[7] != 0x80000000u) {
                fprintf(stderr, "FAIL Gate 4c (C6 half-period order): seed=%u\n", s);
                return 1;
            }
            uint32_t f6_0 = sc_weyl256_fold(st6.wc);
            uint32_t wc6_half[8];
            memcpy(wc6_half, st6.wc, sizeof(wc6_half));
            sc_weyl_step(wc6_half, d6, 8);
            uint32_t f6_h = sc_weyl256_fold(wc6_half);
            if ((f6_0 ^ f6_h) != (1u << 28u)) {
                fprintf(stderr, "FAIL Gate 4c (C6 fold flip): seed=%u delta=0x%08x\n", s, f6_0 ^ f6_h);
                return 1;
            }
            sc_weyl_step(d6, d6, 8); // 256th doubling -> 0 mod 2^256
            uint32_t all_or = 0u;
            for (int j = 0; j < 8; ++j) all_or |= d6[j];
            if (all_or != 0u) {
                fprintf(stderr, "FAIL Gate 4c (C6 full-period zero): seed=%u\n", s);
                return 1;
            }
        }
    }
    printf("PASS Gate 4: C5 (2^128) & C6 (2^256) carry-cascade parity + exact half-period fold anti-periodicity (64 seeds)\n");
    return 0;
}

// ----------------------------------------------------------------------
// Mode: stream (PractRand stdout emitter)
// ----------------------------------------------------------------------

#define DEFINE_STREAM_CONT(SC_N)                                                         \
static void stream_cont_##SC_N(sc_cand_t cand, uint32_t seed) {                          \
    sc_state_##SC_N##_t st;                                                              \
    sc_init_##SC_N(&st, cand, seed, 0u);                                                 \
    const size_t cyc = (size_t)((SC_N) - 1);                                             \
    const size_t batches = (16384u / cyc) ? (16384u / cyc) : 1u;                         \
    const size_t buf_words = batches * cyc;                                              \
    uint32_t *buf = (uint32_t *)malloc(buf_words * sizeof(uint32_t));                    \
    if (!buf) exit(1);                                                                   \
    for (;;) {                                                                           \
        uint32_t *p = buf;                                                               \
        for (size_t b = 0; b < batches; ++b) {                                           \
            sc_full_cycle_##SC_N(&st, p);                                                \
            p += cyc;                                                                    \
        }                                                                                \
        if (fwrite(buf, sizeof(uint32_t), buf_words, stdout) != buf_words) break;        \
    }                                                                                    \
    free(buf);                                                                           \
}

DEFINE_STREAM_CONT(256)
DEFINE_STREAM_CONT(64)
DEFINE_STREAM_CONT(32)
DEFINE_STREAM_CONT(16)
DEFINE_STREAM_CONT(8)
DEFINE_STREAM_CONT(4)

static int cmd_stream(int argc, char **argv) {
    if (argc < 5) {
        fprintf(stderr, "Usage: %s stream <C0..C4> <N> <cont|corr_seq|corr_addr|corr_bitplane> [seed]\n", argv[0]);
        return 1;
    }
    sc_cand_t cand;
    if (parse_cand(argv[2], &cand) != 0) {
        fprintf(stderr, "Invalid candidate: %s\n", argv[2]);
        return 1;
    }
    int N = atoi(argv[3]);
    const char *mode = argv[4];
    uint32_t seed = (argc >= 6) ? (uint32_t)strtoul(argv[5], NULL, 0) : 42u;

    signal(SIGPIPE, SIG_IGN);

    if (strcmp(mode, "cont") == 0) {
        switch (N) {
            case 256: stream_cont_256(cand, seed); break;
            case 64:  stream_cont_64(cand, seed);  break;
            case 32:  stream_cont_32(cand, seed);  break;
            case 16:  stream_cont_16(cand, seed);  break;
            case 8:   stream_cont_8(cand, seed);   break;
            case 4:   stream_cont_4(cand, seed);   break;
            default:  fprintf(stderr, "Unsupported N=%d\n", N); return 1;
        }
        return 0;
    }

    size_t K = (strcmp(mode, "corr_bitplane") == 0) ? (size_t)(2 * N) : (size_t)(4 * N);
    size_t streams_per_buf = (16384u / K) ? (16384u / K) : 1u;
    size_t buf_words = streams_per_buf * K;
    uint32_t *buf = (uint32_t *)malloc(buf_words * sizeof(uint32_t));
    if (!buf) return 1;

    uint32_t ctr = 0u;
    if (strcmp(mode, "corr_seq") == 0) {
        for (;;) {
            for (size_t s = 0; s < streams_per_buf; ++s) {
                sc_orbit_dispatch(N, cand, ctr++, seed, K, buf + s * K);
            }
            if (fwrite(buf, sizeof(uint32_t), buf_words, stdout) != buf_words) break;
        }
    } else if (strcmp(mode, "corr_addr") == 0) {
        for (;;) {
            for (size_t s = 0; s < streams_per_buf; ++s) {
                sc_orbit_dispatch(N, cand, seed, ctr++, K, buf + s * K);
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
                sc_orbit_dispatch(N, cand, k, a, K, buf + s * K);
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
// Mode: sac_multi (Multi-cycle avalanche & inter-cycle self-correlation)
// ----------------------------------------------------------------------

static int cmd_sac_multi(int argc, char **argv) {
    int N = (argc >= 3) ? atoi(argv[2]) : 16;
    const size_t cyc = (size_t)(N - 1);
    const size_t n_cycles = 8u;
    const size_t K = n_cycles * cyc;
    const int trials = 2048;

    uint32_t *base = (uint32_t *)malloc(K * sizeof(uint32_t));
    uint32_t *pert = (uint32_t *)malloc(K * sizeof(uint32_t));
    if (!base || !pert) return 1;

    printf("N=%d cyc=%zu trials=%d\n", N, cyc, trials);
    printf("cand  sac_key_c0_pp  sac_key_c1_pp  sac_key_c3_pp  sac_key_c7_pp  inter_c0_c1_pp  inter_c1_c2_pp  inter_c1_c7_pp\n");

    for (int c = 0; c < SC_NUM_CANDS; ++c) {
        double sac_max_pp[8] = {0};
        // Track bit-flip counts per cycle (first word of cycle, 32 output bits vs 32 key input bits -> aggregated per output bit for speed, plus max bias over (in_bit, out_bit) on 8 representative bits)
        // To keep fast & exact across all 32x32 pairs at 2048 trials: flip 1 random/cycled input bit? Better: test all 32 input bits x 64 seeds = 2048 samples per cycle!
        int flip_cnt[8][32];
        memset(flip_cnt, 0, sizeof(flip_cnt));
        int same_c01[32] = {0}, same_c12[32] = {0}, same_c17[32] = {0};

        for (int t = 0; t < trials; ++t) {
            uint32_t key = (uint32_t)(t + 1) * 0x9e3779b9u + 0x243f6a88u;
            uint32_t addr = (uint32_t)(t + 7) * 0x85ebca6bu;
            uint32_t flip_bit = (uint32_t)(t & 31);

            sc_orbit_dispatch(N, (sc_cand_t)c, key, addr, K, base);
            sc_orbit_dispatch(N, (sc_cand_t)c, key ^ (1u << flip_bit), addr, K, pert);

            for (size_t cy = 0; cy < n_cycles; ++cy) {
                uint32_t diff = base[cy * cyc] ^ pert[cy * cyc];
                for (int b = 0; b < 32; ++b) {
                    flip_cnt[cy][b] += (int)((diff >> b) & 1u);
                }
            }
            // Inter-cycle bit equality at matching phase offset (j=0) across cycles
            uint32_t eq01 = ~(base[0 * cyc] ^ base[1 * cyc]);
            uint32_t eq12 = ~(base[1 * cyc] ^ base[2 * cyc]);
            uint32_t eq17 = ~(base[1 * cyc] ^ base[7 * cyc]);
            for (int b = 0; b < 32; ++b) {
                same_c01[b] += (int)((eq01 >> b) & 1u);
                same_c12[b] += (int)((eq12 >> b) & 1u);
                same_c17[b] += (int)((eq17 >> b) & 1u);
            }
        }

        for (size_t cy = 0; cy < n_cycles; ++cy) {
            double mx = 0.0;
            for (int b = 0; b < 32; ++b) {
                double pp = fabs(((double)flip_cnt[cy][b] / (double)trials) - 0.5) * 100.0;
                if (pp > mx) mx = pp;
            }
            sac_max_pp[cy] = mx;
        }
        double mx01 = 0.0, mx12 = 0.0, mx17 = 0.0;
        for (int b = 0; b < 32; ++b) {
            double p01 = fabs(((double)same_c01[b] / (double)trials) - 0.5) * 100.0;
            double p12 = fabs(((double)same_c12[b] / (double)trials) - 0.5) * 100.0;
            double p17 = fabs(((double)same_c17[b] / (double)trials) - 0.5) * 100.0;
            if (p01 > mx01) mx01 = p01;
            if (p12 > mx12) mx12 = p12;
            if (p17 > mx17) mx17 = p17;
        }
        printf("%-4s  %12.3f  %12.3f  %12.3f  %12.3f  %13.3f  %13.3f  %13.3f\n",
               SC_CAND_NAMES[c],
               sac_max_pp[0], sac_max_pp[1], sac_max_pp[3], sac_max_pp[7],
               mx01, mx12, mx17);
    }

    free(base);
    free(pert);
    return 0;
}

// ----------------------------------------------------------------------
// Mode: bench (Scalar vs AVX2 x8 multi-cycle throughput)
// ----------------------------------------------------------------------

static int cmp_double(const void *a, const void *b) {
    double da = *(const double *)a, db = *(const double *)b;
    return (da < db) ? -1 : (da > db) ? 1 : 0;
}

static int parse_cand_filter(int argc, char **argv, sc_cand_t *list_out) {
    if (argc <= 2) {
        for (int c = 0; c < SC_NUM_CANDS; ++c) list_out[c] = (sc_cand_t)c;
        return SC_NUM_CANDS;
    }
    int n = 0;
    for (int i = 2; i < argc && n < SC_NUM_CANDS; ++i) {
        sc_cand_t c;
        if (parse_cand(argv[i], &c) != 0) {
            fprintf(stderr, "Invalid candidate filter: %s\n", argv[i]);
            return -1;
        }
        list_out[n++] = c;
    }
    return n;
}

static int cmd_bench(int argc, char **argv) {
    sc_cand_t cands[SC_NUM_CANDS];
    int n_cands = parse_cand_filter(argc, argv, cands);
    if (n_cands <= 0) return 1;

    const int mults[2] = {4, 16}; // K = 4*N and K = 16*N
    const int trials = 5;
    const size_t target_words = 1u << 21; // ~2M words = 8 MiB per trial

    uint32_t *out_s = (uint32_t *)aligned_alloc(64, 4096 * sizeof(uint32_t));
    uint32_t *out_v = (uint32_t *)aligned_alloc(64, 4096 * 8 * sizeof(uint32_t));
    if (!out_s || !out_v) return 1;

    volatile uint32_t sink = 0;

    printf("N,K_mult,K,cand,scalar_MiBs,x8_MiBs,speedup_x8,scalar_ns_w,x8_ns_w\n");

    for (int ni = 0; ni < 6; ++ni) {
        int N = SC_N_LIST[ni];
        for (int mi = 0; mi < 2; ++mi) {
            size_t K = (size_t)(mults[mi] * N);
            size_t iters_s = target_words / K;
            if (iters_s < 16u) iters_s = 16u;
            size_t iters_v = (target_words / (K * 8u));
            if (iters_v < 8u) iters_v = 8u;

            for (int ci = 0; ci < n_cands; ++ci) {
                sc_cand_t c = cands[ci];
                double sc_rates[5], v_rates[5];

                // Warmup
                sc_orbit_dispatch(N, c, 1u, 2u, K, out_s);
                uint32_t wk[8] = {1,2,3,4,5,6,7,8}, wa[8] = {0,0,0,0,0,0,0,0};
                sc_orbit_x8_dispatch(N, c, wk, wa, K, out_v);

                for (int tr = 0; tr < trials; ++tr) {
                    uint32_t acc = 0;
                    double t0 = now_sec();
                    for (size_t it = 0; it < iters_s; ++it) {
                        sc_orbit_dispatch(N, c, (uint32_t)it + (uint32_t)tr * 1000003u, 7u, K, out_s);
                        acc ^= out_s[K - 1u];
                    }
                    double dt = now_sec() - t0;
                    sink ^= acc;
                    double bytes = (double)(iters_s * K) * 4.0;
                    sc_rates[tr] = (bytes / (1024.0 * 1024.0)) / dt;
                }

                for (int tr = 0; tr < trials; ++tr) {
                    uint32_t acc = 0;
                    uint32_t keys[8], addrs[8] = {7,7,7,7,7,7,7,7};
                    double t0 = now_sec();
                    for (size_t it = 0; it < iters_v; ++it) {
                        uint32_t base_k = (uint32_t)(it * 8u) + (uint32_t)tr * 1000003u;
                        for (int l = 0; l < 8; ++l) keys[l] = base_k + (uint32_t)l;
                        sc_orbit_x8_dispatch(N, c, keys, addrs, K, out_v);
                        acc ^= out_v[K * 8u - 1u];
                    }
                    double dt = now_sec() - t0;
                    sink ^= acc;
                    double bytes = (double)(iters_v * K * 8u) * 4.0;
                    v_rates[tr] = (bytes / (1024.0 * 1024.0)) / dt;
                }

                qsort(sc_rates, (size_t)trials, sizeof(double), cmp_double);
                qsort(v_rates,  (size_t)trials, sizeof(double), cmp_double);
                double med_s = sc_rates[trials / 2];
                double med_v = v_rates[trials / 2];
                double ns_s = 1e9 / (med_s * 1024.0 * 1024.0 / 4.0);
                double ns_v = 1e9 / (med_v * 1024.0 * 1024.0 / 4.0);

                printf("%d,%d,%zu,%s,%.2f,%.2f,%.2f,%.3f,%.3f\n",
                       N, mults[mi], K, SC_CAND_NAMES[c], med_s, med_v, med_v / med_s, ns_s, ns_v);
                fflush(stdout);
            }
        }
    }
    (void)sink;
    free(out_s);
    free(out_v);
    return 0;
}

static int cmd_bench_k(int argc, char **argv) {
    sc_cand_t cands[SC_NUM_CANDS];
    int n_cands = parse_cand_filter(argc, argv, cands);
    if (n_cands <= 0) return 1;

    const int ns[3] = {256, 32, 4};
    const int trials = 5;
    const size_t target_words = 1u << 20; // ~1M words = 4 MiB per trial

    uint32_t *out_s = (uint32_t *)aligned_alloc(64, 4096 * sizeof(uint32_t));
    uint32_t *out_v = (uint32_t *)aligned_alloc(64, 4096 * 8 * sizeof(uint32_t));
    if (!out_s || !out_v) return 1;

    volatile uint32_t sink = 0;

    printf("N,regime,K,cand,scalar_MiBs,x8_MiBs,speedup_x8,scalar_ns_call,x8_ns_call\n");

    for (int ni = 0; ni < 3; ++ni) {
        int N = ns[ni];
        struct { const char *name; size_t K; } regimes[5] = {
            {"K=1",    1u},
            {"K=N-1",  (size_t)(N - 1)},
            {"K=N",    (size_t)N},
            {"K=4N",   (size_t)(4 * N)},
            {"K=16N",  (size_t)(16 * N)}
        };
        for (int ri = 0; ri < 5; ++ri) {
            size_t K = regimes[ri].K;
            size_t iters_s = target_words / K;
            if (iters_s < 16u) iters_s = 16u;
            if (K == 1u && iters_s > 65536u) iters_s = 65536u;
            size_t iters_v = target_words / (K * 8u);
            if (iters_v < 8u) iters_v = 8u;
            if (K == 1u && iters_v > 16384u) iters_v = 16384u;

            for (int ci = 0; ci < n_cands; ++ci) {
                sc_cand_t c = cands[ci];
                double sc_rates[5], v_rates[5];
                double sc_call_ns[5], v_call_ns[5];

                sc_orbit_dispatch(N, c, 1u, 2u, K, out_s);
                uint32_t wk[8] = {1,2,3,4,5,6,7,8}, wa[8] = {0,0,0,0,0,0,0,0};
                sc_orbit_x8_dispatch(N, c, wk, wa, K, out_v);

                for (int tr = 0; tr < trials; ++tr) {
                    uint32_t acc = 0;
                    double t0 = now_sec();
                    for (size_t it = 0; it < iters_s; ++it) {
                        sc_orbit_dispatch(N, c, (uint32_t)it + (uint32_t)tr * 1000003u, 7u, K, out_s);
                        acc ^= out_s[K - 1u];
                    }
                    double dt = now_sec() - t0;
                    sink ^= acc;
                    double bytes = (double)(iters_s * K) * 4.0;
                    sc_rates[tr] = (bytes / (1024.0 * 1024.0)) / dt;
                    sc_call_ns[tr] = (dt * 1e9) / (double)iters_s;
                }

                for (int tr = 0; tr < trials; ++tr) {
                    uint32_t acc = 0;
                    uint32_t keys[8], addrs[8] = {7,7,7,7,7,7,7,7};
                    double t0 = now_sec();
                    for (size_t it = 0; it < iters_v; ++it) {
                        uint32_t base_k = (uint32_t)(it * 8u) + (uint32_t)tr * 1000003u;
                        for (int l = 0; l < 8; ++l) keys[l] = base_k + (uint32_t)l;
                        sc_orbit_x8_dispatch(N, c, keys, addrs, K, out_v);
                        acc ^= out_v[K * 8u - 1u];
                    }
                    double dt = now_sec() - t0;
                    sink ^= acc;
                    double bytes = (double)(iters_v * K * 8u) * 4.0;
                    v_rates[tr] = (bytes / (1024.0 * 1024.0)) / dt;
                    v_call_ns[tr] = (dt * 1e9) / (double)(iters_v * 8u);
                }

                qsort(sc_rates,   (size_t)trials, sizeof(double), cmp_double);
                qsort(v_rates,    (size_t)trials, sizeof(double), cmp_double);
                qsort(sc_call_ns, (size_t)trials, sizeof(double), cmp_double);
                qsort(v_call_ns,  (size_t)trials, sizeof(double), cmp_double);
                double med_s = sc_rates[trials / 2];
                double med_v = v_rates[trials / 2];
                printf("%d,%s,%zu,%s,%.2f,%.2f,%.2f,%.1f,%.1f\n",
                       N, regimes[ri].name, K, SC_CAND_NAMES[c],
                       med_s, med_v, med_v / med_s,
                       sc_call_ns[trials / 2], v_call_ns[trials / 2]);
                fflush(stdout);
            }
        }
    }
    (void)sink;
    free(out_s);
    free(out_v);
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <verify|stream|sac_multi|bench|bench_k> ...\n", argv[0]);
        return 1;
    }
    if (strcmp(argv[1], "verify") == 0)    return cmd_verify();
    if (strcmp(argv[1], "stream") == 0)    return cmd_stream(argc, argv);
    if (strcmp(argv[1], "sac_multi") == 0) return cmd_sac_multi(argc, argv);
    if (strcmp(argv[1], "bench") == 0)     return cmd_bench(argc, argv);
    if (strcmp(argv[1], "bench_k") == 0)   return cmd_bench_k(argc, argv);
    fprintf(stderr, "Unknown command: %s\n", argv[1]);
    return 1;
}
