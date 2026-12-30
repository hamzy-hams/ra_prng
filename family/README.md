# `family/` — RA-PRNG Parameterized Family

Each member of the `RA-PRNG` family lives under `family/<variant>/` with its
own **independent version, standalone zero-dependency C99 reference header,
and frozen Golden KAT contract (`KAT.hex` + `*_self_test()`)**, while all
cross-family benchmarks live centrally under
[`../benchmarks/`](../benchmarks/SUMMARY.md).

## Active Family Members (`v1.0.0`)

Canonical preprint specification: [`10.5281/zenodo.25732780`](https://doi.org/10.5281/zenodo.25732780).

Naming convention: **`RA[lanes]x[bits](-[api])`** (width/output geometry first,
followed by target API/hardware suffix only when specialized).

| Directory | Canonical Name | Output / State | Standalone Header & KAT | Target Hardware Role | Status |
| --- | --- | --- | --- | --- | --- |
| [`ra64/`](ra64/README.md) | **`RA64`** | `1×64b` (`32 B`) | [`ra64.h`](ra64/ra64.h) · [`KAT.hex`](ra64/KAT.hex) | **64-bit CPUs & Multi-Core Servers** (scalar, `AVX2` SIMD, OpenMP; `0-MUL` step loop) | Active `v1.0.0` (Z3 `UNSAT`, Full Tier-3 Terabyte Suite PASS) |
| [`ra32/`](ra32/README.md) | **`RA32`** | `1×32b` (`24 B`) | [`ra32.h`](ra32/ra32.h) · [`KAT.hex`](ra32/KAT.hex) | **32-bit Scalar / Single-Sample CPUs** (`u32` scalar, `AVX2 x8`; `0-MUL` step loop) | Active `v1.0.0` (Z3 `UNSAT`, Full Tier-3 Terabyte Suite PASS) |
| [`ra4x32/`](ra4x32/README.md) | **`RA4x32`** | `4×32b` (`24 B`) | [`ra4x32.h`](ra4x32/ra4x32.h) · [`KAT.hex`](ra4x32/KAT.hex) · [`backends/`](ra4x32/backends/ra4x32.wgsl) | **Universal GPU, WebGPU (`WGSL`), & CPU-SIMD** (`100% 0-MUL & 0-u64`; bit-exact `CPU == CUDA == WebGPU`) | Active `v1.0.0` (Z3 `UNSAT`, `CPU==CUDA==WGSL` bit-exact, Full Tier-3 Terabyte Suite PASS) |
| [`ra32x32_vec/`](ra32x32_vec/README.md) | **`RA32x32-vec`** | `32×32b` (`12 B/lane`) | [`ra32x32_vec.h`](ra32x32_vec/ra32x32_vec.h) · [`KAT.hex`](ra32x32_vec/KAT.hex) | **Rotate-Free AI Vector Units & GPU Bursts** (`100% 0-MUL & 0-ROT`, 3 vector regs, 12 cyc/32 lanes) | Active `v1.0.0` (Z3 `UNSAT`, Full Tier-3 Terabyte Suite PASS) |
| [`ra32_rtl/`](ra32_rtl/README.md) | **`RA32-rtl`** | `1×32b/clk` | [`ra32_rtl.h`](ra32_rtl/ra32_rtl.h) · [`KAT.hex`](ra32_rtl/KAT.hex) | **FPGA & ASIC Dedicated Logic** (`100% 0-MUL`, `0-DSP`, `0-BRAM`, 824 LUT4 @ 124 MHz) | Active `v1.0.0` (Z3 `UNSAT`, Full Tier-3 Terabyte Suite + Verilog KAT PASS) |

## Family Taxonomy & Repository Layout Rules

To prevent header proliferation as new hardware targets and ISA backends are
added, `family/` enforces a strict two-layer rule anchored by each member's
Golden KAT contract (`KAT.hex`):

1. **Execution Backends (identical `KAT.hex`) stay inside the parent member:**
   - Any SIMD, GPU, shader, or ISA port that executes the exact same
     mathematical specification and reproduces the parent `KAT.hex` bit-for-bit
     **must not** create a new top-level `family/` directory.
   - Inline C intrinsics (`#ifdef __AVX2__`, `__AVX512F__`, `__ARM_NEON`,
     `__riscv_vector`) live inside `family/<member>/<member>.h`.
   - Non-C language ports live under `family/<member>/backends/` (e.g.
     `ra4x32/backends/ra4x32.wgsl` for WebGPU, `ra4x32/backends/ra4x32.cuh` for
     CUDA/HIP, or bit-exact RTL files) and are verified against the parent
     `KAT.hex`.
2. **Distinct Hardware Realizations (distinct `KAT.hex`) get explicit directories:**
   - A new top-level `family/<variant>/` directory is created **only** when
     target hardware constraints or output geometry require a distinct
     mathematical specification with its own frozen `KAT.hex` and
     `*_self_test()`.
   - **Never** hide a non-bit-exact formula behind `#ifdef` under an existing
     member name.
3. **Standard Naming Convention (`RA[lanes]x[bits](-[api])`):**
   - **General-purpose 2D engines:** `ra64/` (`1×64b` CPU), `ra32/` (`1×32b`
     scalar companion), `ra4x32/` (`4×32b` universal `0-MUL 0-u64` GPU/WebGPU/CPU).
   - **Specialized hardware engines:** width first, target suffix second —
     `ra32x32_vec/` (`RA32x32-vec`, 32-lane rotate-free vector), `ra32_rtl/`
     (`RA32-rtl`, zero-DSP FPGA/ASIC).
   - **Future 1D sequential engines:** `ra64_1d/` (`RA64-1d`), `ra32_mcu/`
     (`RA32-mcu`), `ra32_bist/` (`RA32-bist`).
4. **Staging Discipline:** Experimental candidates remain outside `family/`
   until they pass the full statistical, formal, and cross-ISA promotion gates
   documented in [`../docs/TESTING_SOP.md`](../docs/TESTING_SOP.md).

## Running the Cross-Reference KAT Suite

```bash
gcc -O2 -mavx2 family/test_family_kat.c -lm -o /tmp/test_family_kat && (cd family && /tmp/test_family_kat)
```

## Archived Predecessors (`family/legacy/`)

Earlier array-buffered and historical generations (`ra_prng2`, `ra_prng3`,
`ra_core_v2`, `ra32_v3_buffered`, and `ra64_v3_buffered`) are preserved read-only
under [`legacy/`](legacy/README.md) with their original frozen `KAT.hex` vectors.
