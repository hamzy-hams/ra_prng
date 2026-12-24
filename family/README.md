# `family/` — RA-PRNG Parameterized Family

Each member of the `RA-PRNG` family lives under `family/<variant>/` with its
own **independent version, specification, and frozen Golden KAT contract**,
while all cross-family benchmarks live centrally under
[`../benchmarks/`](../benchmarks/SUMMARY.md).

## Active v3 Family Members (Pre-Release, `exp/v3-fundamental`)

| Directory | Canonical Name | Target Morphology | Status |
| --- | --- | --- | --- |
| [`ra32/`](ra32/README.md) | `RA32_C6_L2_R9` | 32-bit CPU / parametric `N in {256, 32, 4, 1}` | `v0.9.0-rc` (Tier 2–3 in progress) |
| [`ra64/`](ra64/README.md) | `RA64_C6_L2_R9_64` | 64-bit native CPU flagship | `v0.9.0-rc` (PractRand `1 TiB x2` + Vigna PASS) |
| [`ra_sfpu/`](ra_sfpu/README.md) | `RA_SFPU_v2_12c` | AI VPU / NPU (`0-mul`, `0-rot`, 12-cycle SFPU) | `v0.9.0-rc` (PractRand `128 GiB x2` + Vigna PASS) |
| [`ra_rtl/`](ra_rtl/README.md) | `RA_RTL_SPN64_N1` | FPGA / ASIC (`0-DSP`, `0-BRAM`, 144-AND XAG) | `v0.9.0-rc` (PractRand `128 GiB x2` + Vigna PASS) |

## Legacy Generations (Frozen)

| Directory | Canonical Location | Notes |
| --- | --- | --- |
| `legacy/ra_prng2/` | [`../src/ra_prng2/`](../src/ra_prng2/) | CSAI 2025 32-bit baseline |
| `legacy/ra_prng3/` | [`../src/ra_prng3/`](../src/ra_prng3/) | Experimental `ZepFold` 64-bit (do not use) |
| `legacy/ra_core_v2/` | [`../src/ra_core/`](../src/ra_core/) | Current production `main` (`ra_core v2`, frozen until `#153`) |

> **Migration note:** During `exp/v3-fundamental`, existing build paths under
> `src/ra_core/` and `src/ra_prng2/` remain untouched so `Makefile`,
> `pip-ra-core/`, CI, and `research/2026-9_ra-core-paper/MANIFEST.sha256` stay
> 100% green until formal promotion (`promo/v3 -> main`).
