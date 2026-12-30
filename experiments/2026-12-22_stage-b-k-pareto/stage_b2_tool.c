#define _POSIX_C_SOURCE 200809L

#include <signal.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "stage_b1_xag_kernels.h"
#include "stage_b2_competitors.h"

/* =========================================================================
 * Literal Widynski (arXiv:2004.06278) reference functions for KAT Gate 3
 * ========================================================================= */

static inline uint32_t ref_widynski_squares32(uint64_t ctr, uint64_t key) {
    uint64_t x, y, z;
    y = x = ctr * key;
    z = y + key;
    x = x * x + y; x = (x >> 32) | (x << 32); /* round 1 */
    x = x * x + z; x = (x >> 32) | (x << 32); /* round 2 */
    x = x * x + y; x = (x >> 32) | (x << 32); /* round 3 */
    return (uint32_t)((x * x + z) >> 32);     /* round 4 */
}

static inline uint64_t ref_widynski_squares64(uint64_t ctr, uint64_t key) {
    uint64_t t, x, y, z;
    y = x = ctr * key;
    z = y + key;
    x = x * x + y; x = (x >> 32) | (x << 32); /* round 1 */
    x = x * x + z; x = (x >> 32) | (x << 32); /* round 2 */
    x = x * x + y; x = (x >> 32) | (x << 32); /* round 3 */
    t = x = x * x + z; x = (x >> 32) | (x << 32); /* round 4 */
    return t ^ ((x * x + y) >> 32);           /* round 5 */
}

/* =========================================================================
 * Spec parser (28 external competitors + 6 RA B1 winners for corr_k1 check)
 * ========================================================================= */

typedef struct {
    bool is_ra;
    sb2_gen_id_t gen;
    sb1_base_t ra_base;
    sb1_nid_t ra_nid;
} spec_ref_t;

static bool parse_spec(const char *s, spec_ref_t *out) {
    for (int i = 0; i < (int)SB2_NUM_GENS; ++i) {
        if (strcmp(s, SB2_GEN_TABLE[i].name) == 0) {
            out->is_ra = false;
            out->gen = (sb2_gen_id_t)i;
            out->ra_base = SB1_C5;
            out->ra_nid = SB1_N_256;
            return true;
        }
    }
    struct { const char *name; sb1_base_t base; sb1_nid_t nid; } ra_map[] = {
        { "RA_C5_N256", SB1_C5, SB1_N_256 },
        { "RA_C5_N32",  SB1_C5, SB1_N_32  },
        { "RA_C5_N4",   SB1_C5, SB1_N_4   },
        { "RA_C5_N1",   SB1_C5, SB1_N_1   },
        { "RA_C6_N256", SB1_C6, SB1_N_256 },
        { "RA_C6_N32",  SB1_C6, SB1_N_32  },
    };
    for (size_t i = 0; i < sizeof(ra_map) / sizeof(ra_map[0]); ++i) {
        if (strcmp(s, ra_map[i].name) == 0) {
            out->is_ra = true;
            out->gen = SB2_NUM_GENS;
            out->ra_base = ra_map[i].base;
            out->ra_nid = ra_map[i].nid;
            return true;
        }
    }
    return false;
}

static bool is_sq32_ctr(sb2_gen_id_t g) {
    return g == SB2_SQ32_CTR_R4 || g == SB2_SQ32_CTR_R3 || g == SB2_SQ32_CTR_R2;
}

static bool is_sq64_ctr(sb2_gen_id_t g) {
    return g == SB2_SQ64_CTR_R5 || g == SB2_SQ64_CTR_R4 || g == SB2_SQ64_CTR_R3;
}

/* =========================================================================
 * Verification Gates (Official KATs + Scalar vs AVX2 x8 Bit-Exact Parity)
 * ========================================================================= */

static int cmd_verify(void) {
    uint64_t total_checks = 0ULL;
    uint64_t total_words = 0ULL;

    /* Gate 1: Philox4x32-10 official Random123 KAT vectors (3 vectors) */
    {
        static const struct {
            uint32_t ctr[4];
            uint32_t key[2];
            uint32_t expect[4];
        } pkats[3] = {
            { { 0u, 0u, 0u, 0u }, { 0u, 0u },
              { 0x6627e8d5u, 0xe169c58du, 0xbc57ac4cu, 0x9b00dbd8u } },
            { { 0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu },
              { 0xffffffffu, 0xffffffffu },
              { 0x408f276du, 0x41c83b0eu, 0xa20bc7c6u, 0x6d5451fdu } },
            { { 0x243f6a88u, 0x85a308d3u, 0x13198a2eu, 0x03707344u },
              { 0xa4093822u, 0x299f31d0u },
              { 0xd16cfe09u, 0x94fdccebu, 0x5001e420u, 0x24126ea1u } },
        };
        for (int i = 0; i < 3; ++i) {
            uint32_t got[4];
            sb2_philox4x32_r_block(got, pkats[i].ctr, pkats[i].key, 10);
            if (memcmp(got, pkats[i].expect, sizeof(got)) != 0) {
                fprintf(stderr, "GATE 1 FAIL: Philox4x32-10 official KAT vector %d\n", i);
                return 1;
            }
            total_checks++;
            total_words += 4ULL;
        }
        printf("Gate 1 PASS: Philox4x32-10 official Random123 KATs (3/3 vectors)\n");
    }

    /* Gate 2: ChaCha20 official RFC 8439 block KATs (2 independent vectors) */
    {
        /* RFC 8439 Section 2.3.2 (counter = 1, key = 00..1f, LE nonce) */
        const uint32_t in1[16] = {
            0x61707865u, 0x3320646eu, 0x79622d32u, 0x6b206574u,
            0x03020100u, 0x07060504u, 0x0b0a0908u, 0x0f0e0d0cu,
            0x13121110u, 0x17161514u, 0x1b1a1918u, 0x1f1e1d1cu,
            0x00000001u, 0x09000000u, 0x4a000000u, 0x00000000u
        };
        const uint32_t exp1[16] = {
            0xe4e7f110u, 0x15593bd1u, 0x1fdd0f50u, 0xc47120a3u,
            0xc7f4d1c7u, 0x0368c033u, 0x9aaa2204u, 0x4e6cd4c3u,
            0x466482d2u, 0x09aa9f07u, 0x05d7c214u, 0xa2028bd9u,
            0xd19c12b5u, 0xb94e16deu, 0xe883d0cbu, 0x4e3c50a2u
        };
        uint32_t out1[16];
        sb2_chacha_block_r(out1, in1, 20);
        if (memcmp(out1, exp1, sizeof(out1)) != 0) {
            fprintf(stderr, "GATE 2 FAIL: ChaCha20 RFC 8439 sec 2.3.2 KAT\n");
            return 1;
        }
        /* RFC 8439 Section 2.4.2 / 2.6.2 (counter = 0, key = 80..9f, LE nonce) */
        const uint32_t in2[16] = {
            0x61707865u, 0x3320646eu, 0x79622d32u, 0x6b206574u,
            0x83828180u, 0x87868584u, 0x8b8a8988u, 0x8f8e8d8cu,
            0x93929190u, 0x97969594u, 0x9b9a9998u, 0x9f9e9d9cu,
            0x00000000u, 0x00000000u, 0x03020100u, 0x07060504u
        };
        const uint32_t exp2[16] = {
            0x8ba0d58au, 0xcc815f90u, 0x27405081u, 0x7194b24au,
            0x37b633a8u, 0xa50dfde3u, 0xe2b8db08u, 0x46a6d1fdu,
            0x7da03782u, 0x9183a233u, 0x148ad271u, 0xb46773d1u,
            0x3cc1875au, 0x8607def1u, 0xca5c3086u, 0x7085eb87u
        };
        uint32_t out2[16];
        sb2_chacha_block_r(out2, in2, 20);
        if (memcmp(out2, exp2, sizeof(out2)) != 0) {
            fprintf(stderr, "GATE 2 FAIL: ChaCha20 RFC 8439 sec 2.4.2 KAT\n");
            return 1;
        }
        total_checks += 2ULL;
        total_words += 32ULL;
        printf("Gate 2 PASS: ChaCha20 official RFC 8439 KATs (2/2 vectors: sec 2.3.2 & 2.4.2)\n");
    }

    /* Gate 3: Squares32-4 & Squares64-5 literal Widynski oracle + key invariants */
    {
        if (!sb2_check_widynski_key(SB2_WIDYNSKI_DEFAULT_KEY)) {
            fprintf(stderr, "GATE 3 FAIL: SB2_WIDYNSKI_DEFAULT_KEY violates Widynski invariants\n");
            return 1;
        }
        const uint32_t extra_seeds[5] = { 0u, 42u, 0x12345678u, 0x9E3779B9u, 0xffffffffu };
        for (uint32_t s = 0u; s < 1000u; ++s) {
            if (!sb2_check_widynski_key(sb2_widynski_valid_key(s))) {
                fprintf(stderr, "GATE 3 FAIL: sb2_widynski_valid_key(%u) invalid\n", s);
                return 1;
            }
        }
        for (int i = 0; i < 5; ++i) {
            if (!sb2_check_widynski_key(sb2_widynski_valid_key(extra_seeds[i]))) {
                fprintf(stderr, "GATE 3 FAIL: sb2_widynski_valid_key(0x%08x) invalid\n", extra_seeds[i]);
                return 1;
            }
        }

        const uint64_t edge_ctrs[8] = {
            0ULL, 1ULL, 2ULL, 0xffffffffULL, 0x100000000ULL,
            0x123456789abcdef0ULL, 0xfffffffffffffffeULL, 0xffffffffffffffffULL
        };
        uint64_t sm = 0xfeedfacecafebeefULL;
        for (uint32_t t = 0u; t < 65536u; ++t) {
            uint64_t k = (t < 8u) ? sb2_widynski_valid_key(t) : sb2_splitmix64(&sm) | 1ULL;
            uint64_t c = (t < 8u) ? edge_ctrs[t] : sb2_splitmix64(&sm);
            uint32_t g32 = sb2_squares32_r_raw(c, k, 4);
            uint32_t r32 = ref_widynski_squares32(c, k);
            if (g32 != r32) {
                fprintf(stderr, "GATE 3 FAIL: squares32-4 mismatch at t=%u\n", t);
                return 1;
            }
            uint64_t g64 = sb2_squares64_r_raw(c, k, 5);
            uint64_t r64 = ref_widynski_squares64(c, k);
            if (g64 != r64) {
                fprintf(stderr, "GATE 3 FAIL: squares64-5 mismatch at t=%u\n", t);
                return 1;
            }
            total_checks += 2ULL;
            total_words += 3ULL;
        }
        printf("Gate 3 PASS: Squares32-4 & Squares64-5 Widynski literal oracle (65536 pairs) + 1006 valid keys\n");
    }

    /* Gate 4: Scalar vs AVX2 x8 bit-exact parity + guard canary bounds check */
    {
        static const size_t test_ks[] = {
            1u, 2u, 3u, 4u, 7u, 8u, 15u, 16u, 17u, 31u, 32u, 64u, 128u, 255u, 256u, 513u
        };
        const size_t n_ks = sizeof(test_ks) / sizeof(test_ks[0]);
        const uint32_t CANARY = 0xA5A55A5Au;
        const size_t max_k = 513u;
        const size_t pad = 16u;

        uint32_t *sc_buf = (uint32_t *)malloc((max_k + 2u * pad) * sizeof(uint32_t));
        uint32_t *x8_buf = (uint32_t *)malloc((max_k * 8u + 2u * pad) * sizeof(uint32_t));
        if (!sc_buf || !x8_buf) {
            fprintf(stderr, "OOM in Gate 4\n");
            free(sc_buf);
            free(x8_buf);
            return 1;
        }

        uint64_t sm = 0x13579bdf2468ace0ULL;
        for (int g = 0; g < (int)SB2_NUM_GENS; ++g) {
            for (size_t ki = 0u; ki < n_ks; ++ki) {
                size_t K = test_ks[ki];
                for (int trial = 0; trial < 3; ++trial) {
                    uint32_t keys[8], addrs[8];
                    if (trial == 0) {
                        for (int l = 0; l < 8; ++l) {
                            keys[l] = (l == 0) ? 0u : ((l == 1) ? 0xffffffffu : (uint32_t)l);
                            addrs[l] = (l == 2) ? 0u : ((l == 3) ? 0xffffffffu : (uint32_t)(l * 17 + 42));
                        }
                    } else {
                        for (int l = 0; l < 8; ++l) {
                            keys[l] = (uint32_t)sb2_splitmix64(&sm);
                            addrs[l] = (uint32_t)sb2_splitmix64(&sm);
                        }
                    }

                    for (size_t p = 0u; p < pad; ++p) {
                        x8_buf[p] = CANARY;
                        x8_buf[pad + K * 8u + p] = CANARY;
                    }
                    sb2_x8_into((sb2_gen_id_t)g, keys, addrs, K, x8_buf + pad);
                    for (size_t p = 0u; p < pad; ++p) {
                        if (x8_buf[p] != CANARY || x8_buf[pad + K * 8u + p] != CANARY) {
                            fprintf(stderr, "GATE 4 FAIL: x8 canary violation spec=%s K=%zu\n",
                                    SB2_GEN_TABLE[g].name, K);
                            free(sc_buf);
                            free(x8_buf);
                            return 1;
                        }
                    }

                    for (int l = 0; l < 8; ++l) {
                        for (size_t p = 0u; p < pad; ++p) {
                            sc_buf[p] = CANARY;
                            sc_buf[pad + K + p] = CANARY;
                        }
                        sb2_into((sb2_gen_id_t)g, keys[l], addrs[l], K, sc_buf + pad);
                        for (size_t p = 0u; p < pad; ++p) {
                            if (sc_buf[p] != CANARY || sc_buf[pad + K + p] != CANARY) {
                                fprintf(stderr, "GATE 4 FAIL: sc canary violation spec=%s K=%zu\n",
                                        SB2_GEN_TABLE[g].name, K);
                                free(sc_buf);
                                free(x8_buf);
                                return 1;
                            }
                        }
                        for (size_t w = 0u; w < K; ++w) {
                            uint32_t got = x8_buf[pad + w * 8u + (size_t)l];
                            uint32_t want = sc_buf[pad + w];
                            if (got != want) {
                                fprintf(stderr,
                                        "GATE 4 FAIL: parity mismatch spec=%s K=%zu lane=%d w=%zu got=0x%08x want=0x%08x\n",
                                        SB2_GEN_TABLE[g].name, K, l, w, got, want);
                                free(sc_buf);
                                free(x8_buf);
                                return 1;
                            }
                        }
                    }
                    total_checks++;
                    total_words += (uint64_t)(K * 8u);
                }
            }
        }

        /* Also verify direct 64-bit counter wraparound in AVX2 Squares32/64 */
        {
            uint64_t skeys[8], ctrs[8];
            for (int l = 0; l < 8; ++l) {
                skeys[l] = sb2_widynski_valid_key((uint32_t)(l + 100));
                ctrs[l] = (l == 0) ? 0xfffffffeULL :
                          (l == 1) ? 0xfffffffffffffffeULL :
                          ((uint64_t)(l + 1) << 32) | 0xfffffffdULL;
            }
            const size_t K = 19u;
            const int r32[3] = { 4, 3, 2 };
            for (int ri = 0; ri < 3; ++ri) {
                sb2_sq32_direct_x8_into(skeys, ctrs, K, r32[ri], x8_buf + pad);
                for (int l = 0; l < 8; ++l) {
                    sb2_sq32_direct_into(skeys[l], ctrs[l], K, r32[ri], sc_buf + pad);
                    for (size_t w = 0u; w < K; ++w) {
                        if (x8_buf[pad + w * 8u + (size_t)l] != sc_buf[pad + w]) {
                            fprintf(stderr, "GATE 4 FAIL: sq32 direct wrap mismatch r=%d lane=%d w=%zu\n",
                                    r32[ri], l, w);
                            free(sc_buf);
                            free(x8_buf);
                            return 1;
                        }
                    }
                }
                total_checks++;
                total_words += (uint64_t)(K * 8u);
            }
            const int r64[3] = { 5, 4, 3 };
            for (int ri = 0; ri < 3; ++ri) {
                sb2_sq64_direct_x8_into(skeys, ctrs, K, r64[ri], x8_buf + pad);
                for (int l = 0; l < 8; ++l) {
                    sb2_sq64_direct_into(skeys[l], ctrs[l], K, r64[ri], sc_buf + pad);
                    for (size_t w = 0u; w < K; ++w) {
                        if (x8_buf[pad + w * 8u + (size_t)l] != sc_buf[pad + w]) {
                            fprintf(stderr, "GATE 4 FAIL: sq64 direct wrap mismatch r=%d lane=%d w=%zu\n",
                                    r64[ri], l, w);
                            free(sc_buf);
                            free(x8_buf);
                            return 1;
                        }
                    }
                }
                total_checks++;
                total_words += (uint64_t)(K * 8u);
            }
        }

        free(sc_buf);
        free(x8_buf);
        printf("Gate 4 PASS: Scalar vs AVX2 x8 parity across all %d specs x %zu lengths (0 mismatches, 0 canary violations)\n",
               (int)SB2_NUM_GENS, n_ks);
    }

    /* Gate 5: RA B1 winners K=1 dispatch sanity */
    {
        const char *ra_names[6] = {
            "RA_C5_N256", "RA_C5_N32", "RA_C5_N4", "RA_C5_N1", "RA_C6_N256", "RA_C6_N32"
        };
        for (int i = 0; i < 6; ++i) {
            spec_ref_t ref;
            if (!parse_spec(ra_names[i], &ref) || !ref.is_ra) {
                fprintf(stderr, "GATE 5 FAIL: parse %s\n", ra_names[i]);
                return 1;
            }
            uint32_t a = 0u, b = 0u;
            sb1_orbit_buf(ref.ra_base, ref.ra_nid, 42u, 0u, 1u, &a);
            sb1_orbit_buf(ref.ra_base, ref.ra_nid, 42u, 1u, 1u, &b);
            if (a == b) {
                fprintf(stderr, "GATE 5 FAIL: degenerate RA K=1 on %s\n", ra_names[i]);
                return 1;
            }
            total_checks++;
            total_words += 2ULL;
        }
        printf("Gate 5 PASS: RA B1 winners K=1 dispatch (6/6 specs)\n");
    }

    printf("VERIFY PASS: %llu total checks (%llu words verified, 0 mismatches, 0 canary violations)\n",
           (unsigned long long)total_checks, (unsigned long long)total_words);
    return 0;
}

/* =========================================================================
 * PractRand stdin32 Streamer
 * ========================================================================= */

static int stream_cont_external(sb2_gen_id_t gen, uint32_t seed) {
    const size_t buf_words = 16384u;
    uint32_t *buf = (uint32_t *)malloc(buf_words * sizeof(uint32_t));
    if (!buf) return 1;

    const int rounds = SB2_GEN_TABLE[gen].rounds;

    if (gen >= SB2_PHILOX_R10 && gen <= SB2_PHILOX_R4) {
        uint32_t ctr[4] = { 0u, 0u, 0u, 0u };
        uint32_t pkey[2] = { seed, 0u };
        for (;;) {
            for (size_t i = 0u; i < buf_words; i += 4u) {
                sb2_philox4x32_r_block(&buf[i], ctr, pkey, rounds);
                if (++ctr[0] == 0u) ++ctr[1];
            }
            if (fwrite(buf, sizeof(uint32_t), buf_words, stdout) != buf_words) break;
        }
    } else if (gen >= SB2_CHACHA_R20 && gen <= SB2_CHACHA_R2) {
        uint32_t st[16] = {
            0x61707865u, 0x3320646eu, 0x79622d32u, 0x6b206574u,
            seed, 0u, 0u, 0u,
            0u,   0u, 0u, 0u,
            0u,   0u, 0u, 0u
        };
        for (;;) {
            for (size_t i = 0u; i < buf_words; i += 16u) {
                sb2_chacha_block_r(&buf[i], st, rounds);
                if (++st[12] == 0u) ++st[13];
            }
            if (fwrite(buf, sizeof(uint32_t), buf_words, stdout) != buf_words) break;
        }
    } else if (is_sq32_ctr(gen) ||
               (gen >= SB2_SQ32_KEY_R4 && gen <= SB2_SQ32_RAWKEY_R3)) {
        uint64_t skey = is_sq32_ctr(gen)
            ? sb2_widynski_valid_key(seed)
            : ((gen >= SB2_SQ32_RAWKEY_R4)
                ? sb2_squares_derive_rawkey(seed, 0u)
                : sb2_squares_derive_fmix(seed, 0u));
        uint64_t ctr = 1ULL;
        for (;;) {
            sb2_sq32_direct_into(skey, ctr, buf_words, rounds, buf);
            ctr += (uint64_t)buf_words;
            if (fwrite(buf, sizeof(uint32_t), buf_words, stdout) != buf_words) break;
        }
    } else if (is_sq64_ctr(gen) ||
               (gen >= SB2_SQ64_KEY_R5 && gen <= SB2_SQ64_KEY_R3)) {
        uint64_t skey = is_sq64_ctr(gen)
            ? sb2_widynski_valid_key(seed)
            : sb2_squares_derive_fmix(seed, 0u);
        uint64_t ctr = 1ULL;
        for (;;) {
            sb2_sq64_direct_into(skey, ctr, buf_words, rounds, buf);
            ctr += (uint64_t)(buf_words / 2u);
            if (fwrite(buf, sizeof(uint32_t), buf_words, stdout) != buf_words) break;
        }
    } else {
        free(buf);
        return 1;
    }

    free(buf);
    return 0;
}

static int cmd_stream(int argc, char **argv) {
    if (argc < 4) {
        fprintf(stderr, "Usage: %s stream <SPEC> <cont|corr_seq|corr_addr|corr_bitplane|corr_k1|corr_k1_bp> [seed]\n", argv[0]);
        return 1;
    }
    spec_ref_t spec;
    if (!parse_spec(argv[2], &spec)) {
        fprintf(stderr, "Unknown spec: %s\n", argv[2]);
        return 1;
    }
    const char *mode = argv[3];
    uint32_t seed = (argc >= 5) ? (uint32_t)strtoul(argv[4], NULL, 0) : 42u;
    signal(SIGPIPE, SIG_IGN);

    if (strcmp(mode, "cont") == 0) {
        if (spec.is_ra) {
            fprintf(stderr, "Use stage_a_tool for RA continuous mode\n");
            return 1;
        }
        return stream_cont_external(spec.gen, seed);
    }

    size_t K = 0u;
    int m_id = -1;
    if (strcmp(mode, "corr_seq") == 0)           { m_id = 0; K = 128u; }
    else if (strcmp(mode, "corr_addr") == 0)     { m_id = 1; K = 128u; }
    else if (strcmp(mode, "corr_bitplane") == 0) { m_id = 2; K =  64u; }
    else if (strcmp(mode, "corr_k1") == 0)       { m_id = 3; K =   1u; }
    else if (strcmp(mode, "corr_k1_bp") == 0)    { m_id = 4; K =   1u; }
    else {
        fprintf(stderr, "Unknown stream mode: %s\n", mode);
        return 1;
    }

    const size_t streams_per_buf = 16384u / K;
    const size_t buf_words = streams_per_buf * K;
    uint32_t *buf = (uint32_t *)malloc(buf_words * sizeof(uint32_t));
    if (!buf) return 1;

    uint32_t ctr = 0u;

    if (!spec.is_ra && (is_sq32_ctr(spec.gen) || is_sq64_ctr(spec.gen))) {
        const uint64_t skey = sb2_widynski_valid_key(seed);
        const int rounds = SB2_GEN_TABLE[spec.gen].rounds;
        const bool is64 = is_sq64_ctr(spec.gen);
        for (;;) {
            for (size_t s = 0u; s < streams_per_buf; ++s) {
                uint32_t c = ctr++;
                uint64_t base_ctr = 1ULL;
                if (m_id == 0) {
                    /* corr_seq: adjacent packed streams in low counter bits */
                    base_ctr = (uint64_t)c * 256ULL + 1ULL;
                } else if (m_id == 1 || m_id == 3) {
                    /* corr_addr & corr_k1 (word 0 of corr_addr): upper-32-bit address */
                    base_ctr = ((uint64_t)c << 32) | 1ULL;
                } else {
                    /* corr_bitplane & corr_k1_bp (word 0 of corr_bitplane): Gray bitplanes */
                    uint32_t g = c ^ (c >> 1);
                    uint32_t lo16 = g & 0xFFFFu;
                    uint32_t hi16 = c >> 16;
                    base_ctr = ((uint64_t)hi16 << 48) | ((uint64_t)lo16 << 16) | 1ULL;
                }
                if (is64) {
                    sb2_sq64_direct_into(skey, base_ctr, K, rounds, buf + s * K);
                } else {
                    sb2_sq32_direct_into(skey, base_ctr, K, rounds, buf + s * K);
                }
            }
            if (fwrite(buf, sizeof(uint32_t), buf_words, stdout) != buf_words) break;
        }
        free(buf);
        return 0;
    }

    for (;;) {
        for (size_t s = 0u; s < streams_per_buf; ++s) {
            uint32_t c = ctr++;
            uint32_t k = 0u, a = 0u;
            if (m_id == 0) {
                k = c; a = seed;
            } else if (m_id == 1 || m_id == 3) {
                k = seed; a = c;
            } else {
                uint32_t g = c ^ (c >> 1);
                k = (g & 0xFFFFu) ^ seed;
                a = c >> 16;
            }
            if (spec.is_ra) {
                sb1_orbit_buf(spec.ra_base, spec.ra_nid, k, a, K, buf + s * K);
            } else {
                sb2_into(spec.gen, k, a, K, buf + s * K);
            }
        }
        if (fwrite(buf, sizeof(uint32_t), buf_words, stdout) != buf_words) break;
    }

    free(buf);
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <verify|stream> ...\n", argv[0]);
        return 1;
    }
    if (strcmp(argv[1], "verify") == 0) {
        return cmd_verify();
    }
    if (strcmp(argv[1], "stream") == 0) {
        return cmd_stream(argc, argv);
    }
    fprintf(stderr, "Unknown subcommand: %s\n", argv[1]);
    return 1;
}
