# RA64 (`RA64_C6_L2_R9_64`)

- **Version:** `0.9.0-rc` (pre-release on `exp/v3-fundamental`)
- **Morphology:** 64-bit native addressable 2D `(key, addr)` PRNG with lazy OTF `N=4` slot materialization (`3848.1 MiB/s` single-thread C FFI harness)
- **Standalone C99 Header:** [`ra64.h`](ra64.h) (`ra64_t`, `ra64_init_2d`, `ra64_init_seed64`, `ra64_eval_2d_k1`, `ra64_next_u64`, `ra64_self_test()`)
- **Golden KAT Vectors:** [`KAT.hex`](KAT.hex) (64 x `u64` for `seed64 = 0` and `0x1234`, parity-checked 4,096 words x 5 seeds against eager FFI reference)
- **Central Benchmarks:** [`../../benchmarks/statistical/ra64/`](../../benchmarks/statistical/ra64/) · [`../../benchmarks/SUMMARY.md`](../../benchmarks/SUMMARY.md)

## Quick Usage (C99)

```c
#include "ra64.h"

ra64_t rng;
ra64_init_2d(&rng, 0xCAFEBABEULL, 0x00000001ULL);
uint64_t x = ra64_next_u64(&rng);
uint64_t k1 = ra64_eval_2d_k1(0xCAFEBABEULL, 0x00000001ULL);
```

## Verified Gates & Active Tier-3 Finding (v0.9.0-rc)

- **Tier 0:** Zero-warning `-std=c99 -Wall -Wextra -Werror -pedantic`, ASan+UBSan clean, 4,096-word bit-exact parity (`seed64`, 2D lazy OTF, `eval_2d_k1`) with `0` mismatches.
- **`PractRand` `1 TiB` (`2^40` B):** Seed `0x1234` **PASS (`0` anomalies / 397 tests)**; Seed `0xCAFEBABE` **PASS (`0` anomalies / 397 tests)**; 2D adversarial regimes (`4 GiB`) in progress on VPS (`seq_addr_k1..64`, `seq_key_k1..4` `0` FAIL).
- **`vigna/modlin-rs`:** Rank `F_p` (`corank=0`, `p=1`), Linear-Complexity `F_p` (`5000`, `p=1`), Rank `F_2` (`corank=1`, `p=0.7112`).
- **`vigna/coll-birth-rs`:** 1D collision `64x1` (`0` collisions, `p=0.5`), 2D birthday-spacings `32x2` (`887` collisions, `p=0.2568`).
- **`gjrand --standard` (`slicerda` — OPEN DEFECT IN `v0.9.0-rc`, BLOCKS PROMOTION):**
  - **FAIL (`P = 2.56e-16`, Grade 16)** on `slicerda` (slice bit `8`, lag `128 = 32 x 4`), reproducible on seeds `0`, `1`, `0xCAFEBABE`, `0xCAFEBABF` despite passing `PractRand 1 TiB x2`, `modlin`, and `coll-birth`.
  - **Root cause:** Open-loop second-order polynomial update across `N=4` slots sharing one constant `step_l` (`M[i] = rotl64(mv, 37) + L[i]; L[i] += step_l`) without nonlinear feedback from `s` / `c` into `M[i]`.
  - **Status:** `ra64.h` preserves exact `v0.9.0-rc` behavior for full reproducibility against archived `1 TiB` logs. Closed-loop feedback candidate (`M[i] = mv + rotl64(L[i] ^ s_next, 29)` + cycle `cons` feedback, which cleared `slicerda` across all failing seeds with `P = 0.022..0.978`) is staged for `v0.9.1-rc` re-validation before any promotion.
