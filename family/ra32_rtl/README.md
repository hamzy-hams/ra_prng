# RA32-rtl (`RA32-rtl`)

- **Version:** `0.9.0-rc` (pre-release on `exp/v3-fundamental`)
- **Morphology:** `0-DSP`, `0-BRAM` FPGA/ASIC XAG core (`144` AND gates, `MD=2`, `210–213` LUT4 on ECP5; `1235.1 MiB/s` C reference harness)
- **Standalone C99 Header:** [`ra32_rtl.h`](ra32_rtl.h) (`ra32_rtl_t`, `ra32_rtl_init`, `ra32_rtl_init_seed64`, `ra32_rtl_next_u32`/`u64`, `ra32_rtl_self_test()`)
- **Golden KAT Vectors:** [`KAT.hex`](KAT.hex) (64 x `u32` for `seed64 = 0` and `0x1234`, parity-checked against Verilog simulation `kat_ra32_rtl_spn_n1.hex`)
- **Central Benchmarks:** [`../../benchmarks/statistical/ra32_rtl/`](../../benchmarks/statistical/ra32_rtl/) · [`../../benchmarks/SUMMARY.md`](../../benchmarks/SUMMARY.md)

## Quick Usage (C99)

```c
#include "ra32_rtl.h"

ra32_rtl_t rng;
ra32_rtl_init(&rng, 0xdeadbeefu, 0x01234567u);
uint32_t w = ra32_rtl_next_u32(&rng);
```

## Verified Gates (Summary)

- **Tier 0:** Zero-warning `-std=c99 -Wall -Wextra -Werror -pedantic`, ASan+UBSan clean, 100% bit-exact parity (`0` mismatches) with Verilog simulation KAT (`kat_ra32_rtl_spn_n1.hex`).
- **`PractRand` `128 GiB` (`2^37` B):** Seed `0x1234` **PASS (`0` anomalies / 355 tests)**; Seed `0xCAFEBABE` **PASS (`0` anomalies / 355 tests)**.
- **`gjrand --standard`:** Normal **PASS (`13/13`, `P = 0.888`)**; `bitrev32` **PASS (`13/13`, `P = 0.807`)**.
- **`NIST STS` (`100x1M` bits):** Normal **PASS (`188/188`, `0` starred lines)**; `bitrev32` **PASS** (1 border `NonOverlappingTemplate 95/100`, `p_T = 0.740`).
- **`TestU01 BigCrush` (3 modes):** Normal **PASS** (`159/160`, 1 mild `CollisionOver t=21 p=0.9998`); `bitrev` **PASS (`160/160`)**; `lsb` **PASS (`160/160`)**.
- **`SmokeRand` + `HWD 1 TiB`:** `brief` **PASS (`28/28`, `Quality 4.00`)**; `full` **PASS (`65/65`, `Quality 4.00`)**; `coll64dec 2 TiB` **PASS (`ncoll=5`, `p=0.785`)**; `HWD 1 TiB` **PASS (`p=0.887`, min cat `0.353`)**.
- **`vigna/modlin-rs`:** Rank `F_p` (`corank=0`, `p=1`), Linear-Complexity `F_p` (`5000`, `p=1`), Rank `F_2` (`corank=1`, `p=0.7112`).
- **`vigna/coll-birth-rs`:** 1D collision `64x1` (`0` collisions, `p=0.5`), 2D birthday-spacings `32x2` (`841` collisions, `p=0.8097`).
