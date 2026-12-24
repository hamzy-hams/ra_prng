# RA64 (`RA64_C6_L2_R9_64`)

- **Version:** `0.9.0-rc` (pre-release on `exp/v3-fundamental`)
- **Morphology:** 64-bit native flagship CPU PRNG (`3848.1 MiB/s` single-thread C FFI harness)
- **Central Benchmarks:** [`../../benchmarks/statistical/ra64/`](../../benchmarks/statistical/ra64/) · [`../../benchmarks/SUMMARY.md`](../../benchmarks/SUMMARY.md)

## Verified Gates (Summary)

- `PractRand` `1 TiB` (`2^40` B, seed `0x1234`): **PASS (`0 anomalies` in 397 tests)**
- `PractRand` `1 TiB` (`2^40` B, seed `0xCAFEBABE`): **PASS (`0 anomalies` in 397 tests)**
- `vigna/modlin-rs`: Rank `F_p` (`corank=0`, `p=1`), Linear-Complexity `F_p` (`5000`, `p=1`), Rank `F_2` (`corank=1`, `p=0.7112`)
- `vigna/coll-birth-rs`: 1D collision `64x1` (`0` collisions, `p=0.5`), 2D birthday-spacings `32x2` (`887` collisions, `p=0.2568`)
