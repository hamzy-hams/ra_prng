// ra_engine_v3_instances.h
// Instantiates all Post-B2 ra_core v3 (C6_L2_R9) stateful OTF engine candidates:
//   1. ra_v3_n256_q4   : Canonical N=256, compact qbuf[4] Stage-2 (no block_buf[256])
//   2. ra_v3_n256_b256 : Canonical N=256, buffered block_buf[256] Stage-2 (A/B comparison)
//   3. ra_v3_n32_q4    : Parametric N=32, compact qbuf[4] Stage-2
//   4. ra_v3_n32_b32   : Parametric N=32, buffered block_buf[32] Stage-2 (A/B comparison)
//   5. ra_v3_n4        : Parametric N=4, scalar register M[1..3] + qbuf[3]
//   6. ra_v3_n1        : Parametric N=1, scalar register m0 (ultra-compact 2-cache-line engine)

#ifndef RA_ENGINE_V3_INSTANCES_H
#define RA_ENGINE_V3_INSTANCES_H

#define RA_V3_PFX ra_v3_n256_q4
#define RA_V3_N   256
#define RA_V3_BUF 0
#include "ra_engine_v3_tpl.h"
#undef RA_V3_PFX
#undef RA_V3_N
#undef RA_V3_BUF

#define RA_V3_PFX ra_v3_n256_b256
#define RA_V3_N   256
#define RA_V3_BUF 1
#include "ra_engine_v3_tpl.h"
#undef RA_V3_PFX
#undef RA_V3_N
#undef RA_V3_BUF

#define RA_V3_PFX ra_v3_n32_q4
#define RA_V3_N   32
#define RA_V3_BUF 0
#include "ra_engine_v3_tpl.h"
#undef RA_V3_PFX
#undef RA_V3_N
#undef RA_V3_BUF

#define RA_V3_PFX ra_v3_n32_b32
#define RA_V3_N   32
#define RA_V3_BUF 1
#include "ra_engine_v3_tpl.h"
#undef RA_V3_PFX
#undef RA_V3_N
#undef RA_V3_BUF

#define RA_V3_PFX ra_v3_n4
#define RA_V3_N   4
#define RA_V3_BUF 0
#include "ra_engine_v3_tpl.h"
#undef RA_V3_PFX
#undef RA_V3_N
#undef RA_V3_BUF

#define RA_V3_PFX ra_v3_n1
#define RA_V3_N   1
#define RA_V3_BUF 0
#include "ra_engine_v3_tpl.h"
#undef RA_V3_PFX
#undef RA_V3_N
#undef RA_V3_BUF

#endif // RA_ENGINE_V3_INSTANCES_H
