# RA-SFPU (`RA_SFPU_v2_12c`)

- **Version:** `0.9.0-rc` (pre-release on `exp/v3-fundamental`)
- **Morphology:** `0-mul`, `0-rot` 12-cycle AI VPU/NPU stream generator (`2256.0 MiB/s` scalar C FFI harness)
- **Central Benchmarks:** [`../../benchmarks/statistical/ra_sfpu/`](../../benchmarks/statistical/ra_sfpu/) · [`../../benchmarks/SUMMARY.md`](../../benchmarks/SUMMARY.md)

## Verified Gates (Summary)

- `PractRand` `128 GiB` (`2^37` B, seed `0x1234`): **PASS (`0 anomalies` in 355 tests)**
- `PractRand` `128 GiB` (`2^37` B, seed `0xCAFEBABE`): **PASS (`0 anomalies` in 355 tests)**
- `vigna/modlin-rs`: Rank `F_p` (`corank=0`, `p=1`), Linear-Complexity `F_p` (`5000`, `p=1`), Rank `F_2` (`corank=1`, `p=0.7112`)
- `vigna/coll-birth-rs`: 1D collision `64x1` (`0` collisions, `p=0.5`), 2D birthday-spacings `32x2` (`840` collisions, `p=0.8189`)
