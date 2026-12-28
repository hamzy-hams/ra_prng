# RA32x32-vec (`RA32x32-vec`)

- **Version:** `0.9.0-rc` (pre-release on `exp/v3-fundamental`)
- **Morphology:** `0-mul`, `0-rot` 12-cycle AI VPU/NPU 32-lane SIMD stream generator (`2256.0 MiB/s` scalar C FFI harness; bit-identical across Wormhole B0, Blackhole, and normalized Quasar lane mappings)
- **Standalone C99 Header:** [`ra32x32_vec.h`](ra32x32_vec.h) (`ra32x32_vec_t`, `ra32x32_vec_init_2d`, `ra32x32_vec_init_seed64`, `ra32x32_vec_row_step`, `ra32x32_vec_next_u32`/`u64`, `ra32x32_vec_self_test()`)
- **Golden KAT Vectors:** [`KAT.hex`](KAT.hex) (64 x `u32` for `seed64 = 0` and `0x1234`, parity-checked 4,096 words x 5 seeds against both Wormhole and Quasar VM references)
- **Central Benchmarks:** [`../../benchmarks/statistical/ra32x32_vec/`](../../benchmarks/statistical/ra32x32_vec/) · [`../../benchmarks/SUMMARY.md`](../../benchmarks/SUMMARY.md)

## Quick Usage (C99)

```c
#include "ra32x32_vec.h"

ra32x32_vec_t rng;
ra32x32_vec_init_2d(&rng, 0x12345678u, 0x9E3779B9u);
uint32_t row[RA_SFPU_LANES];
ra32x32_vec_row_step(&rng, row); /* 32 parallel lane outputs */
```

## Verified Gates (Summary)

- **Tier 0:** Zero-warning `-std=c99 -Wall -Wextra -Werror -pedantic`, ASan+UBSan clean, 4,096-word bit-exact parity (`WH == BH == Quasar normalized`) with `0` mismatches.
- **`PractRand` `128 GiB` (`2^37` B):** Seed `0x1234` **PASS (`0` anomalies / 355 tests)**; Seed `0xCAFEBABE` **PASS (`0` anomalies / 355 tests)**.
- **`gjrand --standard`:** Normal **PASS (`P = 0.104`)**; `bitrev32` **PASS (`P = 0.0384`)**.
- **`NIST STS` (`100x1M` bits):** Normal **PASS** (1 border `95/100`, `p_T = 0.494`); `bitrev32` **PASS** (1 border `59/64`, `p_T = 0.276`).
- **`TestU01 BigCrush` (3 modes):** **3/3 PASS (`All tests were passed`, `160/160` each for `normal`, `bitrev`, `lsb`)**.
- **`SmokeRand` + `HWD 1 TiB`:** `brief` **PASS (`28/28`, `Quality 4.00`)**; `full` **PASS (`65/65`, `Quality 4.00`)**; `coll64dec 2 TiB` **PASS (`ncoll=3`, `p=0.433`)**; `HWD 1 TiB` **PASS (`p=0.512`, min cat `0.134`)**.
- **`vigna/modlin-rs`:** Rank `F_p` (`corank=0`, `p=1`), Linear-Complexity `F_p` (`5000`, `p=1`), Rank `F_2` (`corank=1`, `p=0.7112`).
- **`vigna/coll-birth-rs`:** 1D collision `64x1` (`0` collisions, `p=0.5`), 2D birthday-spacings `32x2` (`840` collisions, `p=0.8189`).
