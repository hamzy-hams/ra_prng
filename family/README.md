# `family/` — RA-PRNG Parameterized Family

Each member of the `RA-PRNG` family lives under `family/<variant>/` with its
own **independent version, standalone zero-dependency C99 reference header,
and frozen Golden KAT contract (`KAT.hex` + `*_self_test()`)**, while all
cross-family benchmarks live centrally under
[`../benchmarks/`](../benchmarks/SUMMARY.md).

## Active v3 Family Members (Pre-Release, `exp/v3-fundamental`)

| Directory | Canonical Name | Standalone Header & KAT | Target Morphology | Status |
| --- | --- | --- | --- | --- |
| [`ra32/`](ra32/README.md) | `RA32_C6_L2_R9` | [`ra32.h`](ra32/ra32.h) · [`KAT.hex`](ra32/KAT.hex) | 32-bit CPU / parametric `N in {256, 32, 4, 1}` | `v0.9.0-rc` (`BigCrush` 3-mode + `NIST STS` + `gjrand` + Vigna PASS) |
| [`ra64/`](ra64/README.md) | `RA64_C6_L2_R9_64` | [`ra64.h`](ra64/ra64.h) · [`KAT.hex`](ra64/KAT.hex) | 64-bit native CPU flagship | `v0.9.0-rc` (`PractRand 1 TiB x2` + `12/12` 2D + `NIST STS` + Vigna PASS; open `gjrand slicerda` defect deferred to `v0.9.1-rc`) |
| [`ra_sfpu/`](ra_sfpu/README.md) | `RA_SFPU_v2_12c` | [`ra_sfpu.h`](ra_sfpu/ra_sfpu.h) · [`KAT.hex`](ra_sfpu/KAT.hex) | AI VPU / NPU (`0-mul`, `0-rot`, 12-cycle SFPU) | `v0.9.0-rc` (`PractRand 128 GiB x2` + `gjrand` + `NIST STS` + Vigna PASS) |
| [`ra_rtl/`](ra_rtl/README.md) | `RA_RTL_SPN64_N1` | [`ra_rtl.h`](ra_rtl/ra_rtl.h) · [`KAT.hex`](ra_rtl/KAT.hex) | FPGA / ASIC (`0-DSP`, `0-BRAM`, 144-AND XAG) | `v0.9.0-rc` (`PractRand 128 GiB x2` + `gjrand` + Vigna + Verilog KAT PASS) |

## Cross-Reference Parity Harness

Run [`test_family_kat.c`](test_family_kat.c) to verify `0` mismatches across
`4,096` words x `5` seeds against all internal reference implementations
(`ra_engine_v3_instances.h`, `sfpu_stream_bench.c` Wormhole/Quasar VM,
Verilog `kat_ra_rtl_spn_n1.hex`, and eager `RA64` FFI), plus all four
`*_self_test()` Golden KATs under `-std=c99 -Wall -Wextra -Werror -pedantic`
and ASan/UBSan.

## Legacy Generations (Frozen)

| Directory | Canonical Location | Notes |
| --- | --- | --- |
| `legacy/ra_prng2/` | [`../src/ra_prng2/`](../src/ra_prng2/) | CSAI 2025 32-bit baseline |
| `legacy/ra_prng3/` | [`../src/ra_prng3/`](../src/ra_prng3/) | Experimental `ZepFold` 64-bit (do not use) |
| `legacy/ra_core_v2/` | [`../src/ra_core/`](../src/ra_core/) | Current production `main` (`ra_core v2`, frozen until formal promotion) |

> **Migration note:** During `exp/v3-fundamental`, existing build paths under
> `src/ra_core/` and `src/ra_prng2/` remain untouched so `Makefile`,
> `pip-ra-core/`, CI, and `research/2026-9_ra-core-paper/MANIFEST.sha256` stay
> 100% green until formal promotion (`promo/v3 -> main`).
