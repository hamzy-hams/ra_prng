# `family/` — RA-PRNG Parameterized Family

Each member of the `RA-PRNG` family lives under `family/<variant>/` with its
own **independent version, standalone zero-dependency C99 reference header,
and frozen Golden KAT contract (`KAT.hex` + `*_self_test()`)**, while all
cross-family benchmarks live centrally under
[`../benchmarks/`](../benchmarks/SUMMARY.md).

## Active Family Members (Pre-Release, `exp/v3-fundamental`)

| Directory | Canonical Name | Standalone Header & KAT | Target Morphology | Status |
| --- | --- | --- | --- | --- |
| [`ra32/`](ra32/README.md) | `RA32` *(register-resident 2D)* | [`ra32.h`](ra32/ra32.h) · [`KAT.hex`](ra32/KAT.hex) | 32-bit CPU / SIMD / GPU (`0`-buffer, branch-free `2D = I32_PAR4M + Core32_ARX_TURBO`, `24 B`) | Active `v1.0.0-rc` (Z3 `UNSAT` + Axiom 2/3 + Walsh Hull + `x86-64==riscv64==AVX2 x8` + local/VPS 2D `PractRand` `66 GiB` + `gjrand` + `NIST STS` + Vigna + `16/16` Poisson PASS; Terabyte VPS suite running) |
| [`ra64/`](ra64/README.md) | `RA64` *(register-resident 2D)* | [`ra64.h`](ra64/ra64.h) · [`KAT.hex`](ra64/KAT.hex) | 64-bit native CPU / GPU (`0`-buffer, branch-free `2D = I64_3M + Core64_ARX8`, `32 B`) | Active `v1.0.0-rc` (Z3 `UNSAT` + Axiom 2/3 + Walsh Hull + `x86-64==riscv64` + local/VPS 2D `PractRand` `66 GiB` + `gjrand` + `NIST STS` + Vigna + `16/16` Poisson PASS; Terabyte VPS suite running) |
| [`ra_sfpu/`](ra_sfpu/README.md) | `RA_SFPU_v2_12c` | [`ra_sfpu.h`](ra_sfpu/ra_sfpu.h) · [`KAT.hex`](ra_sfpu/KAT.hex) | AI VPU / NPU (`0-mul`, `0-rot`, 3-register 12-cycle SFPU) | Active `v0.9.0-rc` (`BigCrush` 3/3 + `SmokeRand full` 65/65 + `coll64dec 2 TiB` + `HWD 1 TiB` + `gjrand` + `NIST STS` + Vigna PASS) |
| [`ra_rtl/`](ra_rtl/README.md) | `RA_RTL_SPN64_N1` | [`ra_rtl.h`](ra_rtl/ra_rtl.h) · [`KAT.hex`](ra_rtl/KAT.hex) | FPGA / ASIC (`0-DSP`, `0-BRAM`, 144-AND XAG) | Active `v0.9.0-rc` (`BigCrush` 3/3 + `SmokeRand full` 65/65 + `coll64dec 2 TiB` + `PractRand 128 GiB x2` + `HWD 1 TiB` + `gjrand` + `NIST STS` + Vigna + Verilog KAT PASS) |

## Family Taxonomy & Repository Layout Rules

To prevent header proliferation as new hardware targets and ISA backends are
added, `family/` enforces a strict two-layer rule anchored by each member's
Golden KAT contract (`KAT.hex`):

1. **Execution Backends (identical `KAT.hex`) stay inside the parent member:**
   - Any SIMD, GPU, shader, or ISA port that executes the exact same
     mathematical `(I, T, O)` specification and reproduces the parent
     `KAT.hex` bit-for-bit **must not** create a new top-level `family/`
     directory.
   - Inline C intrinsics (`#ifdef __AVX2__`, `__AVX512F__`, `__ARM_NEON`,
     `__riscv_vector`) live inside `family/<member>/<member>.h`.
   - Non-C language ports live under `family/<member>/backends/` (e.g.
     `ra32/backends/ra32.wgsl` for WebGPU, `ra32/backends/ra32.cuh` for
     CUDA/HIP, `ra32/backends/ra32_triton.py` for Triton, or bit-exact RTL
     files) and are verified against the parent `KAT.hex`.
2. **Morphological Siblings (distinct `KAT.hex`) get explicit directories:**
   - A new top-level `family/<variant>/` directory is created **only** when
     target silicon constraints or dedicated hardware primitives require a
     distinct mathematical `(I, T, O)` specification with its own frozen
     `KAT.hex` and `*_self_test()`.
   - **Never** hide a non-bit-exact formula behind `#ifdef` under an existing
     member name.
3. **Standard Naming Convention:**
   - **Universal `0-MUL`-core defaults:** `ra32/`, `ra64/` (default choices
     across scalar CPUs, wide SIMD, and WebGPU/GPU backends).
   - **Distinct silicon morphologies:** `ra_<morphology>/` — `ra_sfpu/`
     (0-mul/0-rot AI VPU), `ra_rtl/` (0-DSP/0-BRAM FPGA/ASIC), `ra_mcu/`
     (narrow or bit-reversal embedded MCUs).
   - **Dedicated-ALU specialists:** `ra<W>_<primitive>/` — created only after
     passing full validation and demonstrating a measurable hardware win over
     the universal default on its target (e.g. `ra64_mul128/` for scalar
     128-bit widening-multiply CPUs, `ra32_simt/` if using GPU-specific
     `LOP3`, or `ra128_aes/` for dedicated AES hardware).
4. **Staging Discipline:** Experimental candidates remain outside `family/`
   until they pass the full statistical, workload, and cross-platform KAT gates
   in [`../docs/TESTING_SOP.md`](../docs/TESTING_SOP.md).

## Cross-Reference Parity Harness

Run [`test_family_kat.c`](test_family_kat.c) to verify `0` mismatches across
`4,096` words x `5` seeds against all internal reference implementations
(`legacy/ra32_v3_buffered` vs `ra_engine_v3_instances.h`,
`legacy/ra64_v3_buffered` vs eager closed-loop reference,
`ra_sfpu` vs `sfpu_stream_bench.c` Wormhole/Quasar VM, and
`ra_rtl` vs Verilog `kat_ra_rtl_spn_n1.hex`), plus all four `*_self_test()`
Golden KATs under `-std=c99 -Wall -Wextra -Werror -pedantic` and ASan/UBSan.

## Legacy & Block-Buffered Generations ([`legacy/`](legacy/README.md))

| Directory | Canonical Location | Notes |
| --- | --- | --- |
| [`legacy/ra_prng2/`](legacy/ra_prng2/README.md) | [`../src/ra_prng2/`](../src/ra_prng2/) | Gen 1: CSAI 2025 32-bit dual-array swap baseline |
| [`legacy/ra_prng3/`](legacy/ra_prng3/README.md) | [`../src/ra_prng3/`](../src/ra_prng3/) | Experimental `ZepFold` 64-bit prototype (do not use) |
| [`legacy/ra_core_v2/`](legacy/ra_core_v2/README.md) | [`../src/ra_core/`](../src/ra_core/) | Gen 2: Current production `main` (`ra_core v2`, frozen until formal promotion) |
| [`legacy/ra32_v3_buffered/`](legacy/ra32_v3_buffered/README.md) | [`legacy/ra32_v3_buffered/ra32.h`](legacy/ra32_v3_buffered/ra32.h) | Gen 3: Block-buffered `RA32_C6_L2_R9` (`M[256]` / `N in {256, 32, 4, 1}`, `v0.9.0-rc` ablation baseline) |
| [`legacy/ra64_v3_buffered/`](legacy/ra64_v3_buffered/README.md) | [`legacy/ra64_v3_buffered/ra64.h`](legacy/ra64_v3_buffered/ra64.h) | Gen 3: 4-slot buffered `RA64_C6_L2_R9_64` (`M[4]+L[4]`, `v0.9.1-rc` closed-loop forensic baseline) |

> **Migration note:** During `exp/v3-fundamental`, existing build paths under
> `src/ra_core/`, `src/ra_prng2/`, and `src/ra_prng3/` remain untouched so
> `Makefile`, `pip-ra-core/`, CI, and
> `research/2026-9_ra-core-paper/MANIFEST.sha256` stay 100% green until formal
> promotion to `main`.
