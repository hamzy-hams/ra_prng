# RA-RTL (`RA_RTL_SPN64_N1`)

- **Version:** `0.9.0-rc` (pre-release on `exp/v3-fundamental`)
- **Morphology:** `0-DSP`, `0-BRAM` FPGA/ASIC XAG core (`144` AND gates, `MD=2`, `210–213` LUT4 on ECP5; `1235.1 MiB/s` C reference harness)
- **Central Benchmarks:** [`../../benchmarks/statistical/ra_rtl/`](../../benchmarks/statistical/ra_rtl/) · [`../../benchmarks/SUMMARY.md`](../../benchmarks/SUMMARY.md)

## Verified Gates (Summary)

- `PractRand` `128 GiB` (`2^37` B, seed `0x1234`): **PASS (`0 anomalies` in 355 tests)**
- `PractRand` `128 GiB` (`2^37` B, seed `0xCAFEBABE`): **PASS (`0 anomalies` in 355 tests)**
- `vigna/modlin-rs`: Rank `F_p` (`corank=0`, `p=1`), Linear-Complexity `F_p` (`5000`, `p=1`), Rank `F_2` (`corank=1`, `p=0.7112`)
- `vigna/coll-birth-rs`: 1D collision `64x1` (`0` collisions, `p=0.5`), 2D birthday-spacings `32x2` (`841` collisions, `p=0.8097`)
