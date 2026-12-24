# RA32 (`RA32_C6_L2_R9`)

- **Version:** `0.9.0-rc` (pre-release on `exp/v3-fundamental`)
- **Morphology:** 32-bit addressable permutation-stream PRNG, parametric state `N in {256, 32, 4, 1}`
- **Reference Implementation:** [`../../experiments/2026-12-22_stage-b-post-engine-v3/`](../../experiments/2026-12-22_stage-b-post-engine-v3/)
- **Central Benchmarks:** [`../../benchmarks/statistical/ra32/`](../../benchmarks/statistical/ra32/) · [`../../benchmarks/SUMMARY.md`](../../benchmarks/SUMMARY.md)

## Verified Gates (Summary)

- `vigna/modlin-rs`: Rank `F_p` (`corank=0`, `p=1`), Linear-Complexity `F_p` (`5000`, `p=1`), Rank `F_2` (`corank=2`, `p=0.1336`)
- `vigna/coll-birth-rs`: 1D collision `64x1` (`0` collisions, `p=0.5`), 2D birthday-spacings `32x2` (`893` collisions, `p=0.1962`)
- `TestU01 BigCrush` (3 orientations: normal, bit-reversed, LSB) + `NIST STS` (normal, bit-reversed) + `gjrand --standard` (normal, bit-reversed) archived under `benchmarks/statistical/ra32/`
