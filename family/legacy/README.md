# `family/legacy/` — Historical & Block-Buffered Archive

This directory preserves the complete multi-generation lineage of the `RA-PRNG`
project so earlier architectures, Known-Answer Tests (KATs), and ablation
baselines remain accessible and verifiable without cluttering the active
register-resident family under [`../`](../README.md).

## Archived Generations

| Directory | Generation / Canonical Name | Source Location | Architectural Role | Status |
| --- | --- | --- | --- | --- |
| [`ra_prng2/`](ra_prng2/README.md) | `RA-PRNG2` (Gen 1) | [`../../src/ra_prng2/`](../../src/ra_prng2/) | Dual-array (`2 x 256` word) 32-bit swap generator (CSAI 2025 / ICCS 2026 baseline) | Frozen in `src/` (keeps `Makefile` & `bindings/cpython/` green) |
| [`ra_prng3/`](ra_prng3/README.md) | `RA-PRNG3` (*ZepFold*) | [`../../src/ra_prng3/`](../../src/ra_prng3/) | Early experimental 64-bit wide-state prototype | Frozen in `src/` (historical reference; do not use in production) |
| [`ra_core_v2/`](ra_core_v2/README.md) | `RA-Core v2` (Gen 2) | [`../../src/ra_core/`](../../src/ra_core/) | Swap-free lag-2 buffered 32-bit 2D engine (`Opsi_A3 + W2_D2 + eng_v2_E2`, `3,520 B` state) | Frozen production `main` baseline (`MANIFEST.sha256` locked) |
| [`ra32_v3_buffered/`](ra32_v3_buffered/README.md) | `RA32_C6_L2_R9` (`v0.9.0-rc`) | [`ra32_v3_buffered/ra32.h`](ra32_v3_buffered/ra32.h) · [`KAT.hex`](ra32_v3_buffered/KAT.hex) | Block-buffered (`M[256]` / `N in {256, 32, 4, 1}`) 32-bit 2D engine (`2,176 B` state, `31 AND/word` `R9`) | Archived as block-buffered ablation baseline (`BigCrush` 3/3 + `SmokeRand coll64dec 2 TiB` + Vigna PASS) |
| [`ra64_v3_buffered/`](ra64_v3_buffered/README.md) | `RA64_C6_L2_R9_64` (`v0.9.1-rc`) | [`ra64_v3_buffered/ra64.h`](ra64_v3_buffered/ra64.h) · [`KAT.hex`](ra64_v3_buffered/KAT.hex) | 4-slot buffered (`M[4] + L[4]`, `104 B` state) closed-loop 64-bit 2D engine | Archived forensic reference (`v0.9.0 -> v0.9.1` closed-loop `gjrand slicerda` fix); superseded by register-resident `family/ra64/` |

## Why `ra32_v3_buffered` and `ra64_v3_buffered` Were Archived

Both `ra32_v3_buffered` (`M[256]`) and `ra64_v3_buffered` (`M[4] + L[4]`) are
valid block-buffered engines, and `ra32_v3_buffered` passes full-suite HPC
statistical testing. However, under the projected dynamical system formalism
`(S, I, T, O)`:

1. **Equiregular Projection Hiding** requires only `|S| >> H_stat^2`
   (e.g., `192–256` bits resident in scalar registers) rather than a `2,176 B`
   L1-cache array `M[256]` or a `Stage-1 / Stage-2` branch boundary.
2. **Spatio-Temporal Cost Decoupling** minimizes the loop-carried recurrence
   critical path by separating the output scrambler (`O \ T`) from state
   feedback (`T`), eliminating register spills on SIMT GPUs and branch overhead
   in short `K=1..8` 2D bursts.

These buffered v3 engines are retained here with full Golden KAT verification
in [`../test_family_kat.c`](../test_family_kat.c) as controlled evolutionary
ablation baselines (`3,520 B -> 2,176 B -> 104 B -> register-resident`).
