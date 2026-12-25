# RA32 (`RA32_C6_L2_R9`)

- **Version:** `0.9.0-rc` (pre-release on `exp/v3-fundamental`)
- **Morphology:** 32-bit addressable 2D `(key, addr_hi)` permutation-stream PRNG, parametric state `N in {256, 32, 4, 1}` with 256-bit Cycle-Weyl
- **Standalone C99 Header:** [`ra32.h`](ra32.h) (`ra32_t` canonical `N=256`, `ra32_n4_t`, `ra32_n1_t`, zero-stack `ra32_eval_k1` / `ra32_singleblock`, `ra32_self_test()`)
- **Golden KAT Vectors:** [`KAT.hex`](KAT.hex) (64 x `u32` for `seed64 = 0` and `0x1234`, parity-checked 4,096 words x 5 seeds against `ra_engine_v3_instances.h`)
- **Central Benchmarks:** [`../../../benchmarks/statistical/ra32/`](../../../benchmarks/statistical/ra32/) · [`../../../benchmarks/SUMMARY.md`](../../../benchmarks/SUMMARY.md)

## Quick Usage (C99)

```c
#include "ra32.h"

ra32_t rng;
ra32_init(&rng, 0x12345678u, 0x00000001u); /* 2D (key, addr_hi) */
uint32_t w = ra32_next_u32(&rng);
uint32_t k1 = ra32_eval_k1(0x12345678u, 0x00000001u); /* zero-stack K=1 */
```

## Verified Gates (Summary)

- **Tier 0:** Zero-warning `-std=c99 -Wall -Wextra -Werror -pedantic`, ASan+UBSan clean, 4,096-word bit-exact parity (`N=256`, `N=4`, `N=1`, `eval_k1`, `singleblock`) with `0` mismatches.
- **`vigna/modlin-rs`:** Rank `F_p` (`corank=0`, `p=1`), Linear-Complexity `F_p` (`5000`, `p=1`), Rank `F_2` (`corank=2`, `p=0.1336`).
- **`vigna/coll-birth-rs`:** 1D collision `64x1` (`0` collisions, `p=0.5`), 2D birthday-spacings `32x2` (`893` collisions, `p=0.1962`).
- **Tier 2–3 Archive:** `TestU01 BigCrush` (3 orientations: normal, bit-reversed, LSB) + `SmokeRand brief` (`28/28`) + `SmokeRand full` (`65/65`, `Quality 4.00`) + `SmokeRand coll64dec 2 TiB` (`ncoll=6`, `p=0.889`) + `HWD 1 TiB` (`p=0.907`) + `NIST STS` (normal, bit-reversed) + `gjrand --standard` (normal, bit-reversed) archived under `benchmarks/statistical/ra32/`.
