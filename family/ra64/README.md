# `family/ra64/` — Register-Resident 64-bit 2D Addressable `RA64` (Placeholder)

**Status:** Reserved placeholder — pending final axiomatic synthesis and
full-suite statistical promotion.

## Target Design Contract

This directory will hold the canonical standalone C99 reference header
(`ra64.h`), frozen Golden Known-Answer Test vectors (`KAT.hex`), and
self-test contract (`ra64_self_test()`) for the register-resident 64-bit
2D addressable generator derived directly from the 4-Axiom `(S, I, T, O)`
formulation:

- **Unified 2D / 1D DNA:** `2D = I_2D(key, addr) + Core64(T, O)` — aligning the
  register-resident transition and off-path scrambler (`T, O`) directly with
  the 1D sequential non-linear stream core so 2D addressable and 1D sequential
  modes share a single mathematical engine with or without the upstream
  coordinate injector `I_2D`.
- **Zero State Array / Zero Hot-Loop Branch:** Eliminates `M[4] + L[4]` slot
  arrays and `if (t < 4)` / `if (i == 3)` hot-loop branches in favor of a pure
  `4`-register (`256`-bit) state with `O(1)` Weyl seek and minimal loop-carried
  recurrence latency.
- **Promotion Gate:** Must pass formal bijectivity (`Z3 UNSAT`), multi-step
  bit-graph irreducibility, Champion-vs-Challenger `K=1..1024` throughput
  benchmarks, and the full Gold-Standard statistical suite
  ([`../../docs/TESTING_SOP.md`](../../docs/TESTING_SOP.md)) before headers and
  KATs are committed here.

## Archived Predecessor

The superseded 4-slot buffered `RA64_C6_L2_R9_64` (`v0.9.1-rc`, closed-loop
`gjrand slicerda` fix) header and Golden KAT are preserved intact under
[`../legacy/ra64_v3_buffered/`](../legacy/ra64_v3_buffered/) as a historical
forensic and ablation baseline.
