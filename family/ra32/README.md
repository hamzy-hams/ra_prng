# `family/ra32/` — Register-Resident 32-bit 2D Addressable `RA32` (Placeholder)

**Status:** Reserved placeholder — pending final axiomatic synthesis and
full-suite statistical promotion.

## Target Design Contract

This directory will hold the canonical standalone C99 reference header
(`ra32.h`), frozen Golden Known-Answer Test vectors (`KAT.hex`), and
self-test contract (`ra32_self_test()`) for the register-resident 32-bit
2D addressable generator derived directly from the 4-Axiom `(S, I, T, O)`
formulation:

- **Unified Decomposition:** `2D = I_2D(key, addr) + Core32(T, O)` — separating
  bijective 2D coordinate mixing (`I_2D`) from a scalar register-resident
  transition core (`T`) and decoupled off-path output projection (`O \ T`).
- **Zero State Array / Zero Hot-Loop Branch:** `0` RAM/stack array `M[N]`,
  `0` `Stage-1 / Stage-2` transition branches, exact `O(1)` Weyl counter seek,
  and `|S| >= 192–256` bits resident purely in scalar/SIMD/GPU registers.
- **Promotion Gate:** Must pass formal bijectivity (`Z3 UNSAT`), multi-step
  bit-graph irreducibility, Champion-vs-Challenger `K=1..1024` throughput
  benchmarks, and the full Gold-Standard statistical suite
  ([`../../docs/TESTING_SOP.md`](../../docs/TESTING_SOP.md)) before headers and
  KATs are committed here.

## Archived Predecessor

The superseded block-buffered `RA32_C6_L2_R9` (`M[256]` / `N in {256, 32, 4, 1}`,
`v0.9.0-rc`) header, Golden KAT, and full-suite evidence are preserved intact
under [`../legacy/ra32_v3_buffered/`](../legacy/ra32_v3_buffered/) as the
controlled block-buffered ablation baseline.
