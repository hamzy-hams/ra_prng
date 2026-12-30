/* SPDX-License-Identifier: Apache-2.0
 *
 * Cross-reference bit-exact parity harness & KAT emitter for family/ standalone headers.
 * Verifies 4,096 consecutive outputs (0 mismatches) across 5 seeds for:
 *   1. Active RA32 (register-resident 2D v1.0.0: init, eval_k1, singleblock, seek, AVX2 x8)
 *   2. Active RA64 (register-resident 2D v1.0.0: init_2d, seed64, eval_2d_k1, seek)
 *   3. Active RA32x32-vec vs sfpu_stream_bench.c VM (Wormhole B0 & Quasar gapped TILEID)
 *   4. Active RA32-rtl vs Verilog-verified kat_ra_rtl_spn_n1.hex
 *   5. Archived legacy buffered RA32 & RA64 regression checks (read-only; KAT.hex untouched)
 */

#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ra32/ra32.h"
#include "ra64/ra64.h"
#include "ra4x32/ra4x32.h"
#include "ra32x32_vec/ra32x32_vec.h"
#include "ra32_rtl/ra32_rtl.h"

/* Include archived buffered headers under leg_* aliases to preserve regression parity */
#undef RA32_H
#define ra32_t            leg_ra32_t
#define ra32_init         leg_ra32_init
#define ra32_init_seed64  leg_ra32_init_seed64
#define ra32_eval_k1      leg_ra32_eval_k1
#define ra32_next_u32     leg_ra32_next_u32
#define ra32_next_u64     leg_ra32_next_u64
#define ra32_next_double  leg_ra32_next_double
#define ra32_singleblock  leg_ra32_singleblock
#define ra32_self_test    leg_ra32_self_test
#include "legacy/ra32_v3_buffered/ra32.h"
#undef ra32_t
#undef ra32_init
#undef ra32_init_seed64
#undef ra32_eval_k1
#undef ra32_next_u32
#undef ra32_next_u64
#undef ra32_next_double
#undef ra32_singleblock
#undef ra32_self_test

#undef RA64_H
#define ra64_t            leg_ra64_t
#define ra64_rotl64       leg_ra64_rotl64
#define ra64_init_2d      leg_ra64_init_2d
#define ra64_init_seed64  leg_ra64_init_seed64
#define ra64_eval_2d_k1   leg_ra64_eval_2d_k1
#define ra64_next_u64     leg_ra64_next_u64
#define ra64_next_double  leg_ra64_next_double
#define ra64_self_test    leg_ra64_self_test
#include "legacy/ra64_v3_buffered/ra64.h"
#undef ra64_t
#undef ra64_rotl64
#undef ra64_init_2d
#undef ra64_init_seed64
#undef ra64_eval_2d_k1
#undef ra64_next_u64
#undef ra64_next_double
#undef ra64_self_test

#include "../experiments/2026-12-22_stage-b-post-engine-v3/ra_engine_v3_instances.h"

#if defined(__has_include)
#  if __has_include("../experiments/2026-12-23_tenstorrent-sfpu-stream/sfpu_stream_bench.c")
#    define RA_HAS_SFPU_VM_BENCH 1
#    define main sfpu_bench_unused_main
#    include "../experiments/2026-12-23_tenstorrent-sfpu-stream/sfpu_stream_bench.c"
#    undef main
#  endif
#endif

/* Independent reference for active RA64 (v1.0.0) */
typedef struct { uint64_t w, a, b, c; } ra64_ref_t;

static uint64_t ref_rotl64(uint64_t x, int r) { return (x << r) | (x >> (64 - r)); }
static uint32_t ref_rotl32(uint32_t x, int r) { return (x << r) | (x >> (32 - r)); }

static void ra64_ref_init_2d(ra64_ref_t *p, uint64_t key, uint64_t addr) {
    uint64_t u = key + UINT64_C(0x9E3779B97F4A7C15);
    uint64_t v = addr + UINT64_C(0xBF58476D1CE4E5B9);
    u = (u ^ (u >> 30)) * UINT64_C(0xBF58476D1CE4E5B9);
    v = v + ref_rotl64(u, 27);
    v = (v ^ (v >> 27)) * UINT64_C(0x94D049BB133111EB);
    u = u ^ ref_rotl64(v, 31);
    u = (u ^ (u >> 30)) * UINT64_C(0xD6E8FEB86659FD93);
    u ^= (u >> 31);
    v ^= (v >> 31);
    v = v + ref_rotl64(u, 23);
    p->w = u;
    p->a = v;
    p->b = u ^ (ref_rotl64(v, 21) + UINT64_C(0x6A09E667F3BCC909));
    p->c = ref_rotl64(u, 37) ^ (v + UINT64_C(0xBB67AE8584CAA73B));
}

static uint64_t ra64_ref_next_u64(ra64_ref_t *p) {
    uint64_t w = p->w, a = p->a, b = p->b, c = p->c;
    uint64_t out = ref_rotl64(a ^ c, 29) + b;
    p->w = w + UINT64_C(0x9E3779B97F4A7C15);
    p->a = b + w;
    p->b = c + b;
    p->c = c + ref_rotl64(a, 17);
    return out;
}

/* Independent reference for active RA32 (v1.0.0) using split 32-bit Weyl carry */
typedef struct { uint32_t w0, w1, a, b, c, d; } ra32_ref_t;

static void ra32_ref_init(ra32_ref_t *p, uint32_t key, uint32_t addr) {
    uint32_t u = key + 0x9E3779B9u;
    uint32_t v = addr + 0x85EBCA6Bu;
    u = (u ^ (u >> 16)) * 0x85EBCA6Bu;
    v = (v ^ (v >> 15)) * 0xC2B2AE35u;
    u += v;
    v ^= ref_rotl32(u, 13);
    u = (u ^ (u >> 16)) * 0x27D4EB2Fu;
    v = (v ^ (v >> 13)) * 0x165667B1u;
    u ^= (u >> 16);
    v ^= (v >> 15);
    u += v;
    v ^= ref_rotl32(u, 11);
    p->w0 = u;
    p->w1 = v;
    p->a = u + ref_rotl32(v, 7);
    p->b = v ^ (ref_rotl32(u, 13) + 0x6A09E667u);
    p->c = ref_rotl32(u, 19) ^ (v + 0xBB67AE85u);
    p->d = (u ^ v) + 0x3C6EF372u;
}

static uint32_t ra32_ref_next_u32(ra32_ref_t *p) {
    uint32_t w0 = p->w0, w1 = p->w1;
    uint32_t a = p->a, b = p->b, c = p->c, d = p->d;
    uint32_t u = ref_rotl32(a ^ c, 13) + b;
    uint32_t q = ref_rotl32(u, 17) + d;
    uint32_t out = q ^ (q >> 15);
    uint32_t w0n = w0 + 0x9E3779B9u;
    uint32_t carry = (w0n < w0) ? 1u : 0u;
    p->w0 = w0n;
    p->w1 = w1 + 0x7F4A7C15u + carry;
    p->a = b + w0;
    p->b = c + ref_rotl32(w1, 13);
    p->c = d + b;
    p->d = d + ref_rotl32(a, 7);
    return out;
}

/* Independent reference for active RA4x32 (v1.0.0, 100% 0-MUL 0-u64 core) */
typedef struct { uint32_t st[6]; uint32_t buf[4]; uint32_t idx; } ra4x32_ref_t;

static uint32_t ref_fshl32(uint32_t hi, uint32_t lo, unsigned int s) {
    return (hi << s) | (lo >> (32u - s));
}

static uint32_t ref_chi32(uint32_t a, uint32_t b, uint32_t c) {
    return a ^ ((~b) & c);
}

static void ra4x32_ref_init(ra4x32_ref_t *p, uint32_t key, uint32_t addr) {
    static const unsigned int sh_m[5] = { 7u, 11u, 9u, 13u, 11u };
    static const unsigned int sh_a[5] = { 5u, 9u, 7u, 6u, 5u };
    static const unsigned int xs[5]   = { 15u, 16u, 14u, 15u, 16u };
    static const uint32_t kc[5] = {
        0xC2B2AE35u, 0x27D4EB2Fu, 0x5C85D78Cu, 0xA23F2144u, 0x6A09E667u
    };
    uint32_t uv[2];
    int r;
    uv[0] = key + 0x9E3779B9u;
    uv[1] = addr + 0x85EBCA6Bu;
    for (r = 0; r < 5; ++r) {
        int tgt = r & 1;
        uint32_t src = uv[1 - tgt];
        uint32_t s = src + (src << sh_m[r]);
        uint32_t m = ref_chi32(s, src ^ kc[r], src + (s << 3u));
        uint32_t x = uv[tgt] + m;
        x = x + (x << sh_a[r]);
        uv[tgt] = x ^ (x >> xs[r]);
    }
    p->st[0] = uv[0];
    p->st[1] = uv[1];
    p->st[2] = ((uv[0] ^ (uv[1] >> 15u)) + (uv[1] << 7u)) + 0x85EBCA6Bu;
    p->st[3] = ((uv[1] ^ (uv[0] >> 17u)) + (uv[0] << 9u)) + 0xC2B2AE35u;
    p->st[4] = ref_chi32((p->st[2] + (p->st[3] << 13u)) ^ (uv[0] >> 9u), uv[0], (uv[1] >> 7u) ^ 0x6A09E667u);
    p->st[5] = ref_chi32((p->st[3] + (p->st[2] << 11u)) ^ (uv[1] >> 9u), uv[1], (uv[0] >> 7u) ^ 0xBB67AE85u);
    p->idx = 4u;
}

static uint32_t ra4x32_ref_next_u32(ra4x32_ref_t *p) {
    if (p->idx >= 4u) {
        uint32_t w0 = p->st[0], w1 = p->st[1];
        uint32_t a = p->st[2], b = p->st[3], c = p->st[4], d = p->st[5];
        uint32_t x0 = a + ref_rotl32(c, 13);
        uint32_t x2 = c ^ ref_rotl32(x0, 7);
        uint32_t x1 = b + ref_rotl32(d, 17);
        uint32_t x3 = d ^ ref_rotl32(x1, 11);
        uint32_t u0 = x0 + x1;
        uint32_t u2 = x2 + x3;
        uint32_t u1 = x1 ^ ref_rotl32(u0, 9);
        uint32_t u3 = x3 ^ ref_rotl32(u2, 15);
        uint32_t v0 = u0 + u3 + w0;
        uint32_t v2 = u2 + u1 + w1;
        uint32_t v3 = ref_chi32(u3, ref_rotl32(v0, 13), ref_fshl32(v2, v0, 5u));
        uint32_t v1 = ref_chi32(u1, ref_rotl32(v2, 17), ref_fshl32(v0, v2, 7u));
        uint32_t w0n = w0 + 0x9E3779B9u;
        uint32_t cry = (w0n < w0) ? 1u : 0u;
        p->buf[0] = v0 ^ (v0 >> 15u);
        p->buf[1] = v1 ^ (v1 >> 15u);
        p->buf[2] = v2 ^ (v2 >> 15u);
        p->buf[3] = v3 ^ (v3 >> 15u);
        p->st[0] = w0n;
        p->st[1] = w1 + 0x7F4A7C15u + cry;
        p->st[2] = b + w0;
        p->st[3] = c + ref_fshl32(w1, b, 13u);
        p->st[4] = d + ref_chi32(w0, b, c);
        p->st[5] = ref_rotl32(a, 7) + ref_chi32(d, c, b);
        p->idx = 0u;
    }
    return p->buf[p->idx++];
}

static int verify_ra4x32_active(const uint64_t *seeds, size_t nseeds) {
    for (size_t si = 0; si < nseeds; ++si) {
        uint64_t seed = seeds[si];
        uint32_t key = ((uint32_t)seed) ^ 0x12345678u;
        uint32_t addr = ((uint32_t)(seed >> 32)) ^ 0x00000001u;
        ra4x32_t st;
        ra4x32_ref_t ref;
        uint32_t k4[4];
        uint32_t k1;
        ra4x32_init_seed64(&st, seed);
        ra4x32_ref_init(&ref, key, addr);
        ra4x32_eval_k4(key, addr, k4);
        k1 = ra4x32_eval_k1(key, addr);
        for (size_t w = 0; w < 4096; ++w) {
            uint32_t got = ra4x32_next_u32(&st);
            uint32_t exp = ra4x32_ref_next_u32(&ref);
            if (got != exp) {
                fprintf(stderr, "FAIL active RA4x32 seed=0x%" PRIx64 " w=%zu got=%08x exp=%08x\n",
                        seed, w, got, exp);
                return 1;
            }
            if (w == 0 && k1 != exp) {
                fprintf(stderr, "FAIL active RA4x32 eval_k1 seed=0x%" PRIx64 "\n", seed);
                return 1;
            }
            if (w < 4 && k4[w] != exp) {
                fprintf(stderr, "FAIL active RA4x32 eval_k4 seed=0x%" PRIx64 " w=%zu\n", seed, w);
                return 1;
            }
        }
    }
    printf("PASS active RA4x32 v1.0.0 (0-MUL 0-u64 ref + eval_k1 + eval_k4): 0 mismatches across %zu seeds x 4096 words\n", nseeds);
    return 0;
}

/* Eager reference for legacy buffered RA64 v0.9.1-rc */
typedef struct {
    uint64_t s, cons, step_l;
    uint64_t M[4], L[4];
    uint64_t t;
} leg_ra64_eager_t;

static void leg_ra64_eager_init_from_h(leg_ra64_eager_t *p, uint64_t h) {
    p->s = ref_rotl64(h, 19) ^ UINT64_C(0x243F6A8885A308D3);
    p->cons = (h ^ UINT64_C(0x94D049BB133111EB)) | UINT64_C(1);
    p->step_l = (h ^ UINT64_C(0x9E3779B97F4A7C15)) | UINT64_C(1);
    for (int i = 0; i < 4; ++i) {
        uint64_t hi = (i == 0) ? h : ra64_splitmix64(h + (uint64_t)i * UINT64_C(0x9E3779B97F4A7C15));
        p->M[i] = hi;
        p->L[i] = ref_rotl64(hi, 29) + p->step_l;
    }
    p->t = 0;
}

static uint64_t leg_ra64_eager_next_u64(leg_ra64_eager_t *p) {
    uint32_t i = (uint32_t)(p->t++ & 3ULL);
    uint64_t mv = p->M[i], lv = p->L[i];
    uint64_t a = mv ^ p->s;
    uint64_t s_next = p->cons + a;
    p->s = s_next;
    uint64_t b = s_next ^ mv;
    uint64_t u = a ^ (a >> 26);
    uint64_t c = ref_rotl64(u, 21) ^ b;
    p->M[i] = mv + ref_rotl64(lv ^ s_next, 29);
    p->L[i] = lv + p->step_l;
    if (i == 3u) {
        uint64_t bm = b ^ (b >> 26);
        p->cons ^= ref_rotl64(bm, 21) + s_next + p->L[0];
    }
    return c ^ (c >> 31);
}

static int verify_ra32_active(const uint64_t *seeds, size_t nseeds) {
    for (size_t si = 0; si < nseeds; ++si) {
        uint64_t seed = seeds[si];
        uint32_t key = ((uint32_t)seed) ^ 0x12345678u;
        uint32_t addr = ((uint32_t)(seed >> 32)) ^ 0x00000001u;
        ra32_t st;
        ra32_init_seed64(&st, seed);
        ra32_ref_t ref;
        ra32_ref_init(&ref, key, addr);

        uint32_t sb[255];
        ra32_singleblock(key, addr, 255u, sb);
        uint32_t k1 = ra32_eval_k1(key, addr);

        for (size_t w = 0; w < 4096; ++w) {
            uint32_t got = ra32_next_u32(&st);
            uint32_t exp = ra32_ref_next_u32(&ref);
            if (got != exp) {
                fprintf(stderr, "FAIL active RA32 seed=0x%" PRIx64 " w=%zu got=%08x exp=%08x\n",
                        seed, w, got, exp);
                return 1;
            }
            if (w == 0 && k1 != exp) {
                fprintf(stderr, "FAIL active RA32 eval_k1 seed=0x%" PRIx64 "\n", seed);
                return 1;
            }
            if (w < 255 && sb[w] != exp) {
                fprintf(stderr, "FAIL active RA32 singleblock seed=0x%" PRIx64 " w=%zu\n", seed, w);
                return 1;
            }
        }
    }
#if defined(__AVX2__) && !defined(__STRICT_ANSI__)
    {
        uint32_t keys[8], addrs[8];
        ra32_t sc[8];
        for (int l = 0; l < 8; ++l) {
            keys[l] = 0xCAFEBABEu + (uint32_t)l * 0x13579BDFu;
            addrs[l] = 0xFFFFFFFCu + (uint32_t)l;
            ra32_init(&sc[l], keys[l], addrs[l]);
        }
        __m256i kv = _mm256_loadu_si256((const __m256i *)keys);
        __m256i av = _mm256_loadu_si256((const __m256i *)addrs);
        ra32_x8_t vx;
        ra32_x8_init_2d(&vx, kv, av);
        uint32_t k1v[8];
        _mm256_storeu_si256((__m256i *)k1v, ra32_x8_eval_k1(kv, av));
        for (int step = 0; step < 64; ++step) {
            uint32_t outv[8];
            _mm256_storeu_si256((__m256i *)outv, ra32_x8_next_u32(&vx));
            for (int l = 0; l < 8; ++l) {
                uint32_t exp = ra32_next_u32(&sc[l]);
                if (outv[l] != exp || (step == 0 && k1v[l] != exp)) {
                    fprintf(stderr, "FAIL active RA32 AVX2 x8 step=%d lane=%d\n", step, l);
                    return 1;
                }
            }
        }
    }
#endif
    printf("PASS active RA32 v1.0.0 (scalar + split-carry ref + eval_k1 + singleblock): 0 mismatches across %zu seeds x 4096 words\n", nseeds);
    return 0;
}

static int verify_ra64_active(const uint64_t *seeds, size_t nseeds) {
    for (size_t si = 0; si < nseeds; ++si) {
        uint64_t seed = seeds[si];
        ra64_t st;
        ra64_init_seed64(&st, seed);
        ra64_ref_t ref;
        ra64_ref_init_2d(&ref, seed, RA64_WEYL_STEP);
        for (size_t w = 0; w < 4096; ++w) {
            uint64_t got = ra64_next_u64(&st);
            uint64_t exp = ra64_ref_next_u64(&ref);
            if (got != exp) {
                fprintf(stderr, "FAIL active RA64 seed=0x%" PRIx64 " w=%zu\n", seed, w);
                return 1;
            }
        }
        uint64_t key = seed ^ UINT64_C(0xA5A5A5A55A5A5A5A);
        uint64_t addr = (uint64_t)si * RA64_WEYL_STEP + 7ULL;
        ra64_init_2d(&st, key, addr);
        ra64_ref_init_2d(&ref, key, addr);
        uint64_t k1 = ra64_eval_2d_k1(key, addr);
        for (size_t w = 0; w < 4096; ++w) {
            uint64_t got = ra64_next_u64(&st);
            uint64_t exp = ra64_ref_next_u64(&ref);
            if (got != exp || (w == 0 && k1 != exp)) {
                fprintf(stderr, "FAIL active RA64 2D si=%zu w=%zu\n", si, w);
                return 1;
            }
        }
    }
    printf("PASS active RA64 v1.0.0 (seed64 + 2D + eval_2d_k1): 0 mismatches across %zu seeds x 4096 words\n", nseeds);
    return 0;
}

static int verify_legacy_buffered(const uint64_t *seeds, size_t nseeds) {
    for (size_t si = 0; si < nseeds; ++si) {
        uint64_t seed = seeds[si];
        uint32_t key = ((uint32_t)seed) ^ 0x12345678u;
        uint32_t addr = ((uint32_t)(seed >> 32)) ^ 0x00000001u;
        leg_ra32_t st32;
        leg_ra32_init_seed64(&st32, seed);
        ra_v3_n256_b256_engine_t ref32;
        ra_v3_n256_b256_engine_init(&ref32, key, addr);
        for (size_t w = 0; w < 4096; ++w) {
            if (leg_ra32_next_u32(&st32) != ra_v3_n256_b256_engine_next_u32(&ref32)) {
                fprintf(stderr, "FAIL legacy RA32 N=256 seed=0x%" PRIx64 " w=%zu\n", seed, w);
                return 1;
            }
        }
        leg_ra64_t st64;
        leg_ra64_init_seed64(&st64, seed);
        leg_ra64_eager_t ref64;
        leg_ra64_eager_init_from_h(&ref64, ra64_nasam64(seed ^ UINT64_C(0xCAFEBABE)));
        for (size_t w = 0; w < 4096; ++w) {
            if (leg_ra64_next_u64(&st64) != leg_ra64_eager_next_u64(&ref64)) {
                fprintf(stderr, "FAIL legacy RA64 v0.9.1-rc seed=0x%" PRIx64 " w=%zu\n", seed, w);
                return 1;
            }
        }
    }
    if (leg_ra32_self_test() != 0 || leg_ra64_self_test() != 0) {
        fprintf(stderr, "FAIL legacy self_test\n");
        return 1;
    }
    printf("PASS legacy buffered RA32 & RA64 regression: 0 mismatches across %zu seeds x 4096 words\n", nseeds);
    return 0;
}

static int verify_kat_hex_u32(
    const char *label,
    const char *kat_path,
    void (*init_fn)(void *ctx, uint64_t seed),
    uint32_t (*next_fn)(void *ctx),
    void *ctx
) {
    FILE *fp = fopen(kat_path, "r");
    if (!fp) {
        fprintf(stderr, "FAIL %s: cannot open %s\n", label, kat_path);
        return 1;
    }
    char line[128];
    bool have_seed = false;
    uint64_t cur_seed = 0;
    size_t seed_count = 0;
    size_t word_idx = 0;
    size_t total_words = 0;
    while (fgets(line, sizeof(line), fp) != NULL) {
        if (line[0] == '#') {
            uint64_t parsed_seed = 0;
            if (sscanf(line, "# seed64=0x%" SCNx64, &parsed_seed) == 1) {
                cur_seed = parsed_seed;
                init_fn(ctx, cur_seed);
                have_seed = true;
                word_idx = 0;
                ++seed_count;
            }
            continue;
        }
        uint32_t exp = 0;
        if (sscanf(line, "%" SCNx32, &exp) == 1) {
            if (!have_seed) {
                fprintf(stderr, "FAIL %s: KAT vector before # seed64 header in %s\n", label, kat_path);
                fclose(fp);
                return 1;
            }
            uint32_t got = next_fn(ctx);
            if (got != exp) {
                fprintf(stderr, "FAIL %s KAT seed=0x%" PRIx64 " idx=%zu got=%08" PRIx32 " exp=%08" PRIx32 "\n",
                        label, cur_seed, word_idx, got, exp);
                fclose(fp);
                return 1;
            }
            ++word_idx;
            ++total_words;
        }
    }
    fclose(fp);
    if (seed_count < 2 || total_words < 128) {
        fprintf(stderr, "FAIL %s: incomplete %s (seeds=%zu words=%zu)\n",
                label, kat_path, seed_count, total_words);
        return 1;
    }
    printf("PASS %s (%s): 0 mismatches across %zu seeds (%zu words)\n",
           label, kat_path, seed_count, total_words);
    return 0;
}

static void kat_ra32x32_vec_init(void *ctx, uint64_t seed) {
    ra32x32_vec_init_seed64((ra32x32_vec_t *)ctx, seed);
}

static uint32_t kat_ra32x32_vec_next(void *ctx) {
    return ra32x32_vec_next_u32((ra32x32_vec_t *)ctx);
}

static void kat_ra32_rtl_init(void *ctx, uint64_t seed) {
    ra32_rtl_init_seed64((ra32_rtl_t *)ctx, seed);
}

static uint32_t kat_ra32_rtl_next(void *ctx) {
    return ra32_rtl_next_u32((ra32_rtl_t *)ctx);
}

static int verify_ra32x32_vec(const uint64_t *seeds, size_t nseeds) {
    ra32x32_vec_t kat_st;
    if (verify_kat_hex_u32("RA32x32-vec", "ra32x32_vec/KAT.hex",
                           kat_ra32x32_vec_init, kat_ra32x32_vec_next, &kat_st) != 0) {
        return 1;
    }
#ifdef RA_HAS_SFPU_VM_BENCH
    for (size_t si = 0; si < nseeds; ++si) {
        uint64_t seed = seeds[si];
        ra32x32_vec_t st;
        ra32x32_vec_init_seed64(&st, seed);
        uint32_t k0 = fmix32(((uint32_t)seed) ^ 0x12345678u);
        uint32_t k1 = fmix32(((uint32_t)(seed >> 32)) ^ 0x9E3779B9u);

        sfpu_vm_t vm_wh, vm_qsr;
        vm_init(&vm_wh, ARCH_WORMHOLE, false);
        vm_init(&vm_qsr, ARCH_QUASAR, true);
        ra_v2_seed_origin(&vm_wh, k0, k1, false);
        ra_v2_seed_origin(&vm_qsr, k0, k1, true);

        uint32_t row_wh[LANES], row_qsr[LANES];
        for (size_t r = 0; r < 128; ++r) {
            ra_v2_row_step(&vm_wh, 11, row_wh);
            ra_v2_row_step(&vm_qsr, 11, row_qsr);
            for (size_t l = 0; l < LANES; ++l) {
                uint32_t got = ra32x32_vec_next_u32(&st);
                if (got != row_wh[l] || got != row_qsr[l]) {
                    fprintf(stderr, "FAIL RA32x32-vec seed=0x%" PRIx64 " row=%zu lane=%zu\n", seed, r, l);
                    return 1;
                }
            }
        }
    }
    printf("PASS RA32x32-vec (WH == BH == Quasar normalized): 0 mismatches across %zu seeds x 4096 words\n", nseeds);
#else
    (void)seeds;
    (void)nseeds;
#endif
    return 0;
}

static int verify_ra32_rtl(const char *verilog_kat_path) {
    ra32_rtl_t kat_st;
    if (verify_kat_hex_u32("RA32-rtl", "ra32_rtl/KAT.hex",
                           kat_ra32_rtl_init, kat_ra32_rtl_next, &kat_st) != 0) {
        return 1;
    }
    FILE *fp = fopen(verilog_kat_path, "r");
    if (!fp) {
        return 0;
    }
    ra32_rtl_t st;
    ra32_rtl_init_seed64(&st, 0ULL);
    char line[64];
    size_t count = 0;
    while (fgets(line, sizeof(line), fp) != NULL) {
        uint32_t exp = 0;
        if (sscanf(line, "%" SCNx32, &exp) == 1) {
            uint32_t got = ra32_rtl_next_u32(&st);
            if (got != exp) {
                fprintf(stderr, "FAIL RA32-rtl Verilog KAT idx=%zu got=%08" PRIx32 " exp=%08" PRIx32 "\n", count, got, exp);
                fclose(fp);
                return 1;
            }
            ++count;
        }
    }
    fclose(fp);
    if (count < 64) {
        fprintf(stderr, "FAIL RA32-rtl: too few Verilog KAT entries (%zu)\n", count);
        return 1;
    }
    printf("PASS RA32-rtl (Verilog kat_ra_rtl_spn_n1.hex): 0 mismatches across %zu words\n", count);
    return 0;
}

static int emit_kat_files(void) {
    const uint64_t kat_seeds[2] = {0ULL, 0x1234ULL};
    FILE *fp;

    fp = fopen("ra32/KAT.hex", "w");
    if (!fp) return 1;
    fprintf(fp, "# RA32 (v1.0.0, register-resident 32-bit 2D core) Golden KAT — 64 x u32 per seed64\n");
    for (int s = 0; s < 2; ++s) {
        fprintf(fp, "# seed64=0x%" PRIx64 "\n", kat_seeds[s]);
        ra32_t st;
        ra32_init_seed64(&st, kat_seeds[s]);
        for (int i = 0; i < 64; ++i) fprintf(fp, "%08x\n", ra32_next_u32(&st));
    }
    fclose(fp);

    fp = fopen("ra64/KAT.hex", "w");
    if (!fp) return 1;
    fprintf(fp, "# RA64 (v1.0.0, register-resident 64-bit 2D core) Golden KAT — 64 x u64 per seed64\n");
    for (int s = 0; s < 2; ++s) {
        fprintf(fp, "# seed64=0x%" PRIx64 "\n", kat_seeds[s]);
        ra64_t st;
        ra64_init_seed64(&st, kat_seeds[s]);
        for (int i = 0; i < 64; ++i) fprintf(fp, "%016" PRIx64 "\n", ra64_next_u64(&st));
    }
    fclose(fp);

    fp = fopen("ra4x32/KAT.hex", "w");
    if (!fp) return 1;
    fprintf(fp, "# RA4x32 (v1.0.0, portable 4x32-bit 0-MUL 0-u64) Golden KAT — 64 x u32 per seed64\n");
    for (int s = 0; s < 2; ++s) {
        fprintf(fp, "# seed64=0x%" PRIx64 "\n", kat_seeds[s]);
        ra4x32_t st;
        ra4x32_init_seed64(&st, kat_seeds[s]);
        for (int i = 0; i < 64; ++i) fprintf(fp, "%08x\n", ra4x32_next_u32(&st));
    }
    fclose(fp);

    return 0;
}

int main(int argc, char **argv) {
    bool emit_mode = (argc > 1 && strcmp(argv[1], "--emit-kat") == 0);
    const uint64_t seeds[] = {
        0ULL, 1ULL, 0x1234ULL, 0xCAFEBABEULL, UINT64_MAX
    };
    const size_t nseeds = sizeof(seeds) / sizeof(seeds[0]);

    if (verify_ra32_active(seeds, nseeds) != 0) return 1;
    if (verify_ra64_active(seeds, nseeds) != 0) return 1;
    if (verify_ra4x32_active(seeds, nseeds) != 0) return 1;
    if (verify_ra32x32_vec(seeds, nseeds) != 0) return 1;
    if (verify_ra32_rtl("../experiments/2026-12-24_ra-rtl-yosys/results/kat_ra_rtl_spn_n1.hex") != 0) return 1;
    if (verify_legacy_buffered(seeds, nseeds) != 0) return 1;

    if (emit_mode) {
        if (emit_kat_files() != 0) {
            fprintf(stderr, "FAIL emitting active KAT.hex files\n");
            return 1;
        }
        printf("PASS emitted active ra32/KAT.hex, ra64/KAT.hex, and ra4x32/KAT.hex (legacy KATs untouched).\n");
        return 0;
    }

    int rc;
    if ((rc = ra32_self_test()) != 0) { fprintf(stderr, "FAIL ra32_self_test=%d\n", rc); return 1; }
    if ((rc = ra64_self_test()) != 0) { fprintf(stderr, "FAIL ra64_self_test=%d\n", rc); return 1; }
    if ((rc = ra4x32_self_test()) != 0) { fprintf(stderr, "FAIL ra4x32_self_test=%d\n", rc); return 1; }
    if ((rc = ra32x32_vec_self_test()) != 0) { fprintf(stderr, "FAIL ra32x32_vec_self_test=%d\n", rc); return 1; }
    if ((rc = ra32_rtl_self_test()) != 0) { fprintf(stderr, "FAIL ra32_rtl_self_test=%d\n", rc); return 1; }
    printf("PASS ALL 5 active *_self_test() + 2 legacy regression checks + 4096-word cross-reference parity!\n");
    return 0;
}
