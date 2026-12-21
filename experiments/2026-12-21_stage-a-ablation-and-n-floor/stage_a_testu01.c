// stage_a_testu01.c
// Orthogonal TestU01 battery harness (SmallCrush, Crush, BigCrush, and high-order F2
// LinearComp/MatrixRank) for Stage A Tier-2 validation.
//
// Usage:
//   ./stage_a_testu01 <smallcrush|crush|bigcrush|f2_linear> <SPEC> <N> <cont|corr_seq> <normal|bitrev32> [seed]
//
// Compile (local, linking static TestU01):
//   gcc -std=c11 -O3 -march=native -Wall -Wextra -Werror -I/usr/local/include stage_a_testu01.c
//       /usr/local/lib/libtestu01.a /usr/local/lib/libprobdist.a /usr/local/lib/libmylib.a -lm -o stage_a_testu01

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#include "stage_a_kernels.h"

#include <unif01.h>
#include <bbattery.h>
#include <scomp.h>
#include <smarsa.h>
#include <swrite.h>

typedef struct {
    sa_base_t  base;
    sa_li_t    li_var;
    sa_round_t rvar;
    char       name[32];
} sa_tu_spec_t;

static int parse_nid(const char *s, sa_nid_t *out) {
    for (int i = 0; i < SA_NUM_NIDS; ++i) {
        if (strcmp(s, SA_NID_NAMES[i]) == 0) {
            *out = (sa_nid_t)i;
            return 0;
        }
    }
    return -1;
}

static int parse_spec(const char *s, sa_tu_spec_t *out) {
    memset(out, 0, sizeof(*out));
    snprintf(out->name, sizeof(out->name), "%s", s);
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

static inline uint32_t bitrev32(uint32_t x) {
    x = ((x & 0x55555555u) << 1) | ((x >> 1) & 0x55555555u);
    x = ((x & 0x33333333u) << 2) | ((x >> 2) & 0x33333333u);
    x = ((x & 0x0f0f0f0fu) << 4) | ((x >> 4) & 0x0f0f0f0fu);
    x = ((x & 0x00ff00ffu) << 8) | ((x >> 8) & 0x00ff00ffu);
    return (x << 16) | (x >> 16);
}

// Buffered generator state for TestU01 external bits callback
static sa_state_t       g_st;
static sa_batch_sc_fn_t g_batch_fn = NULL;
static sa_tu_spec_t     g_spec;
static sa_nid_t         g_nid;
static uint32_t         g_seed = 42u;
static uint32_t         g_ctr = 0u;
static bool             g_is_corr_seq = false;
static bool             g_bitrev = false;
static uint32_t        *g_buf = NULL;
static size_t           g_buf_len = 0u;
static size_t           g_buf_pos = 0u;
static size_t           g_batches = 0u;
static size_t           g_corr_k = 0u;
static size_t           g_corr_streams = 0u;

static void refill_buf(void) {
    if (!g_is_corr_seq) {
        g_batch_fn(&g_st, g_batches, g_buf);
    } else {
        for (size_t s = 0; s < g_corr_streams; ++s) {
            sa_orbit_buf(g_spec.base, g_spec.li_var, g_spec.rvar, g_nid,
                         g_ctr++, g_seed, g_corr_k, g_buf + s * g_corr_k);
        }
    }
    if (g_bitrev) {
        for (size_t i = 0; i < g_buf_len; ++i) {
            g_buf[i] = bitrev32(g_buf[i]);
        }
    }
    g_buf_pos = 0u;
}

static unsigned int gen_bits_u32(void) {
    if (g_buf_pos >= g_buf_len) {
        refill_buf();
    }
    return (unsigned int)g_buf[g_buf_pos++];
}

static void run_f2_linear(unif01_Gen *gen) {
    printf("=== Stage A F2 Algebraic Torture (LinearComp 120k + MatrixRank 1200^2/5000^2) ===\n");
    fflush(stdout);

    scomp_Res *lres1 = scomp_CreateRes();
    printf("\n--- [1/4] scomp_LinearComp(N=1, n=120000, r=0, s=1) [MSB bit 31] ---\n");
    scomp_LinearComp(gen, lres1, 1, 120000, 0, 1);
    scomp_DeleteRes(lres1);

    scomp_Res *lres2 = scomp_CreateRes();
    printf("\n--- [2/4] scomp_LinearComp(N=1, n=120000, r=29, s=1) [low bit 2] ---\n");
    scomp_LinearComp(gen, lres2, 1, 120000, 29, 1);
    scomp_DeleteRes(lres2);

    sres_Chi2 *mres1 = sres_CreateChi2();
    printf("\n--- [3/4] smarsa_MatrixRank(N=1, n=2000, r=0, s=32, L=1200, k=1200) ---\n");
    smarsa_MatrixRank(gen, mres1, 1, 2000, 0, 32, 1200, 1200);
    sres_DeleteChi2(mres1);

    sres_Chi2 *mres2 = sres_CreateChi2();
    printf("\n--- [4/4] smarsa_MatrixRank(N=1, n=80, r=24, s=8, L=5000, k=5000) [low byte] ---\n");
    smarsa_MatrixRank(gen, mres2, 1, 80, 24, 8, 5000, 5000);
    sres_DeleteChi2(mres2);
    fflush(stdout);
}

int main(int argc, char **argv) {
    (void)sa_orbit_x8_buf;
    if (argc < 6) {
        fprintf(stderr,
            "Usage: %s <smallcrush|crush|bigcrush|f2_linear> <SPEC> <N> <cont|corr_seq> <normal|bitrev32> [seed]\n",
            argv[0]);
        return 1;
    }

    const char *battery = argv[1];
    if (parse_spec(argv[2], &g_spec) != 0) {
        fprintf(stderr, "Invalid spec: %s\n", argv[2]);
        return 1;
    }
    if (parse_nid(argv[3], &g_nid) != 0) {
        fprintf(stderr, "Invalid N: %s\n", argv[3]);
        return 1;
    }
    if (strcmp(argv[4], "cont") == 0) {
        g_is_corr_seq = false;
    } else if (strcmp(argv[4], "corr_seq") == 0) {
        g_is_corr_seq = true;
    } else {
        fprintf(stderr, "Invalid mode: %s (expected cont or corr_seq)\n", argv[4]);
        return 1;
    }
    if (strcmp(argv[5], "normal") == 0) {
        g_bitrev = false;
    } else if (strcmp(argv[5], "bitrev32") == 0) {
        g_bitrev = true;
    } else {
        fprintf(stderr, "Invalid bitorder: %s (expected normal or bitrev32)\n", argv[5]);
        return 1;
    }
    g_seed = (argc >= 7) ? (uint32_t)strtoul(argv[6], NULL, 0) : 42u;
    g_ctr = 0u;

    if (!g_is_corr_seq) {
        sa_init(&g_st, g_spec.base, g_spec.li_var, g_spec.rvar, g_nid, g_seed, 0u);
        g_batch_fn = sa_resolve_batch_sc(&g_st);
        size_t cyc = SA_NID_CYC[g_nid];
        g_batches = (16384u / cyc) ? (16384u / cyc) : 1u;
        g_buf_len = g_batches * cyc;
    } else {
        uint32_t eff_n = SA_NID_N[g_nid];
        if (eff_n < 2u) eff_n = 2u;
        g_corr_k = (size_t)(4u * eff_n);
        g_corr_streams = (16384u / g_corr_k) ? (16384u / g_corr_k) : 1u;
        g_buf_len = g_corr_streams * g_corr_k;
    }

    g_buf = (uint32_t *)malloc(g_buf_len * sizeof(uint32_t));
    if (!g_buf) {
        fprintf(stderr, "OOM\n");
        return 1;
    }
    g_buf_pos = g_buf_len;

    char gen_name[128];
    snprintf(gen_name, sizeof(gen_name), "%s_N%s_%s_%s_s%x",
             g_spec.name, SA_NID_NAMES[g_nid], argv[4], argv[5], g_seed);

    unif01_Gen *gen = unif01_CreateExternGenBits(gen_name, gen_bits_u32);

    if (strcmp(battery, "smallcrush") == 0) {
        swrite_Basic = FALSE;
        bbattery_SmallCrush(gen);
    } else if (strcmp(battery, "crush") == 0) {
        swrite_Basic = FALSE;
        bbattery_Crush(gen);
    } else if (strcmp(battery, "bigcrush") == 0) {
        swrite_Basic = FALSE;
        bbattery_BigCrush(gen);
    } else if (strcmp(battery, "f2_linear") == 0) {
        swrite_Basic = TRUE;
        run_f2_linear(gen);
    } else {
        fprintf(stderr, "Unknown battery: %s\n", battery);
        unif01_DeleteExternGenBits(gen);
        free(g_buf);
        return 1;
    }

    unif01_DeleteExternGenBits(gen);
    free(g_buf);
    return 0;
}
