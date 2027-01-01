# RA-PRNG: Stream-Speed Random-Access Generators Without Multipliers

**[Preprint (`DOI: 10.5281/zenodo.25732780`)](https://doi.org/10.5281/zenodo.25732780)** · **[Interactive Step-by-Step Visualizer](https://hamzy-hams.github.io/ra_prng/)** · **[Standalone C99 Headers (`family/`)](family/README.md)** · **[Full Benchmark & Terabyte Validation Hub](benchmarks/SUMMARY.md)**

`RA-PRNG` is a family of deterministic, non-cryptographic pseudorandom number
generators designed around a structural gap between counter-based ciphers and
small-state sequential engines: **getting $O(1)$ 2D `(key, addr)` random access
and exact algebraic period guarantees without paying per-word cryptographic round
costs or relying on hardware integer multipliers.**

Stateless counter-based generators (`Philox`, `Threefry`, `Squares`) re-run 6 to
20 mixing rounds on every coordinate, while small-state 1D sequential generators
(`xoshiro256++`, `sfc64`, `PCG`, `wyrand`) are fast in flat scalar loops but
lack native `(key, addr)` coordinate addressing or hit a wall on architectures
without wide integer multipliers (`AVX2` lacking fast `vpmullq`, WebGPU `WGSL`
lacking `u64`, multiplier-less AI vector units, and `0-DSP` FPGAs). RA separates
coordinate isolation from steady-state streaming:

1. **Pay full 2D avalanche once upstream (`seed_2d(key, addr)`):** Opening a
   coordinate runs a compact bijective mixer once into a register-resident state
   (`24`–`32 B`), isolating neighboring `(key, addr)` trajectories with zero
   lookup tables and zero local-memory spills.
2. **Stream multiply-free downstream (`next(state)`):** Subsequent draws advance
   through a formally bijective (`Z3 UNSAT`) carry-and-shift transition anchored
   by a **64-bit odd-Weyl counter** (`minimum period >= 2^64` per coordinate),
   emitting words with **zero integer multiplications (`0-MUL`)** and natural
   Poisson self-collision statistics.

<p align="center">
  <img src="docs/assets/fig1_architecture_collapse.png" alt="Two-Stage Random-Access Architecture and Register-Resident Footprint Reduction" width="92%">
</p>

> **Non-cryptographic notice:** RA-PRNG is built for simulations, Monte Carlo
> workloads, graphics/shaders, and hardware verification. Do **not** use it for
> cryptography or adversarial security (use `ChaCha20` or hardware AES-CTR).

---

## Core Step & Quick Start (Zero-Dependency C99)

Every active generator is a single standalone C99 header under [`family/`](family/README.md)
with a built-in Known-Answer Test (`*_self_test()`). On 64-bit CPUs, the entire
steady-state step of **`RA64`** ([`family/ra64/ra64.h`](family/ra64/ra64.h)) is
12 lines of branchless, multiply-free C99 inside four scalar registers (`32 B`):

```c
typedef struct { uint64_t w, a, b, c; } ra64_t;

static inline uint64_t ra64_next_u64(ra64_t *st) {
    uint64_t w = st->w, a = st->a, b = st->b, c = st->c;
    uint64_t ra = ra64_rotl64(a, 17);
    uint64_t out = ra64_rotl64(a ^ c, 29) + b;
    st->a = b + w;
    st->w = w + UINT64_C(0x9E3779B97F4A7C15);  /* odd-Weyl period anchor */
    st->b = c + b;
    st->c = c + ra;
    return out;
}
```

Drop any header from `family/` directly into C/C++ (or use [`ra4x32.wgsl`](family/ra4x32/backends/ra4x32.wgsl) / [`ra4x32.cuh`](family/ra4x32/backends/ra4x32.cuh) on WebGPU & CUDA):

```c
#include "family/ra64/ra64.h"

ra64_t rng;
ra64_init_2d(&rng, /*key=*/0x1234ULL, /*addr=*/42ULL);  /* 2D trajectory */
uint64_t x0 = ra64_next_u64(&rng);                      /* stream 0-MUL  */
double   u0 = ra64_next_double(&rng);                   /* [0.0, 1.0)    */

uint64_t single = ra64_eval_2d_k1(0x1234ULL, 42ULL);    /* O(1) K=1 draw (== x0) */
```

Verify all five standalone headers and 4,096-word cross-reference KATs in one command:

```bash
cc -O3 family/test_family_kat.c -lm -o /tmp/test_family_kat && (cd family && /tmp/test_family_kat)
```

---

## The Five Canonical Realizations (`v1.0.0`)

One canonical name defines **one frozen bit-exact output stream (`KAT.hex`)**
across scalar C, SIMD (`AVX2`), GPU (`CUDA`), shader (`WGSL`), and RTL backends.
Distinct silicon constraints use explicit family members:

| Realization | Output (`State`) | Arithmetic Profile | Primary Hardware Role | Header & KAT |
| --- | --- | --- | --- | --- |
| **[`RA64`](family/ra64/README.md)** | `1×64b` (`32 B`) | `0-MUL` step (`ADD/XOR/ROT`) | **64-bit CPUs & Multi-Core Servers** (scalar, `AVX2`, OpenMP) | [`ra64.h`](family/ra64/ra64.h) · [`KAT.hex`](family/ra64/KAT.hex) |
| **[`RA32`](family/ra32/README.md)** | `1×32b` (`24 B`) | `0-MUL` step (`32-bit ARX`) | **32-bit Scalar & Single-Sample SIMD** (`u32` scalar, `AVX2 x8`) | [`ra32.h`](family/ra32/ra32.h) · [`KAT.hex`](family/ra32/KAT.hex) |
| **[`RA4x32`](family/ra4x32/README.md)** | `4×32b` (`24 B`) | `100% 0-MUL & 0-u64` | **Universal GPU (`CUDA`) & WebGPU (`WGSL`)** (`CPU == GPU == WGSL` bit-exact) | [`ra4x32.h`](family/ra4x32/ra4x32.h) · [`backends/`](family/ra4x32/backends/) |
| **[`RA32x32-vec`](family/ra32x32_vec/README.md)** | `32×32b` (`12 B/lane`) | `100% 0-MUL & 0-ROT` | **AI Vector Units (VPUs/NPUs) & GPU 2D Bursts** (`3` vector regs, `12 cyc/row`) | [`ra32x32_vec.h`](family/ra32x32_vec/ra32x32_vec.h) · [`KAT.hex`](family/ra32x32_vec/KAT.hex) |
| **[`RA32-rtl`](family/ra32_rtl/README.md)** | `1×32b/clk` (`24 B` FF) | `100% 0-MUL`, `0-DSP`, `0-BRAM` | **FPGA & ASIC Dedicated Logic** (`272` / `824` LUT4 @ `124.4 MHz` on ECP5) | [`ra32_rtl.h`](family/ra32_rtl/ra32_rtl.h) · [`KAT.hex`](family/ra32_rtl/KAT.hex) |

---

## Performance Benchmarks Across Silicon

Full cross-machine `LFENCE + RDTSCP` stability tables (`RawCV%` / `IQRCV%`),
compiler-flag audits, OpenMP scaling, CUDA timing harnesses, and Yosys/nextpnr
reports are archived in [`benchmarks/SUMMARY.md`](benchmarks/SUMMARY.md) and
[`benchmarks/speed/cycle_stability_v3.md`](benchmarks/speed/cycle_stability_v3.md).

| Target & Regime | RA Realization | Measured Throughput / Latency | External Baselines (Same Harness) |
| --- | --- | --- | --- |
| **CPU 1D Strict Scalar** (`i3-1115G4`, `-fno-tree-vectorize -fno-unroll-loops`) | **`RA64`** (`32 B`, `0-MUL`) | **`2.41 cyc/u64`** (`0.30 C/B`, `9.25 GiB/s`) | **#1 among 256-bit-state PRNGs**: beats `sfc64` (`2.60c`), `xoshiro256++` (`3.04c`), `xoshiro256**` (`3.17c`), `SplitMix64` (`3.46c` strict). Only 64-bit-state `wyrand` (`8 B`, `2.10c`) is faster |
| **CPU 2D `(key, addr)` Bursts & `AVX2`** (`K = 1 -> 1024`, `-O3 -march=native`) | **`RA64`** (`32 B`, `0-MUL`) | **`2.55c` (`K=1`) → `0.69c` (`K=255`, `32.22 GiB/s`) → `0.63c` (`K=1024`, `35.53 GiB/s`)** | Beats `xoshiro256++` (`3.65c → 1.01c`, `20.97 GiB/s`) and `Squares64` (`4.36c → 4.08c`, `5.03 GiB/s`) without `vpmullq` |
| **Multi-Core CPU (`2C/4T` OpenMP)** | **`RA64`** & **`RA32`** | **`77.58 GiB/s`** (2D `K=256`); **`2.91x`** faster dynamic work-stealing tree (`BIT-EXACT`) | Beats `xoshiro256++` (`66.51 GiB/s`), `wyrand` (`21.86 GiB/s`), `Philox4x32-7` (`16.6 GiB/s`), `Squares64` (`12.18 GiB/s`) |
| **GPU CUDA 2D Bursts & Monte Carlo** (`NVIDIA Tesla T4` `sm_75`, `0` spills) | **`RA32x32-vec`**, **`RA64`**, **`RA4x32`** | **`1,870 GB/s`** (`RA32x32-vec` 2D) · **`1,815 GB/s`** (`RA64` 2D) · **`4,412 MPaths/s`** (`RA4x32` FP32 Asian GBM) | Ranks **#1/#2** in 2D bursts over `Philox4x32-7` (`1,763 GB/s`) & `Philox4x32-10` (`1,233 GB/s`). `RA4x32` (`0-MUL/0-u64`) beats `Philox-10` (`4,157 MPaths/s`) & matches `cuRAND_Philox` (`4,437`) without `4.52 ms` `curand_init` |
| **AI Vector Unit (`Tenstorrent SFPU`)** (`Wormhole B0`, `Blackhole`, `Quasar`) | **`RA32x32-vec`** (`0-MUL`, `0-ROT`) | **`12.00 cyc/row`** (`3` vector regs, `0` cross-chip bit mismatches) | **`2.14x–2.51x`** dropout tile speedup over 2-round Wang-hash (`35–37 cyc/row`); 24-bit float-multiply hashes fail `PractRand` at `16 MiB` |
| **FPGA / ASIC (`0-DSP`, `0-BRAM`)** (`Lattice ECP5-25K`, `Yosys + nextpnr`) | **`RA32-rtl`** | **`272 LUT4`** steady (`121.1 MHz`) · **`824 LUT4`** full 2D core (`124.4 MHz`) | **`18.2x–55.1x` smaller** and **`8.4x` faster** than `0-DSP` `Philox2x32-6` (`14,988 LUT4 @ 14.8 MHz`) |

<p align="center">
  <img src="docs/assets/fig2_amortization_curve.png" alt="2D Trajectory Amortization Curve Across Burst Length K" width="92%">
</p>

<p align="center">
  <img src="docs/assets/fig7_gpu_t4_shootout.png" alt="NVIDIA Tesla T4 GPU Parallel Performance" width="48%">
  <img src="docs/assets/fig4_cross_silicon_cost.png" alt="FPGA LUT4 and AI VPU Silicon Lowering" width="48%">
</p>

### Honest Trade-Offs: When NOT to Use vs. When to Use RA

- **Use dedicated `8 B` 1D generators (`wyrand`)** if you only run a single flat
  scalar stream on a 64-bit CPU, never index `(key, addr)` coordinates, and
  accept 64-bit state capacity (`2.10c` vs `RA64`'s `2.41c`). On 32-bit scalar
  1D loops where 64-bit multiplies are cheap, `PCG32` (`3.60c`) also beats
  scalar `RA32` (`4.22c`).
- **Use hardware-multiplied `Philox4x32`** for ultra-short `K = 1..4` GPU draws
  when native `IMAD.HI` throughput dominates (`48–55` vs `30–41 GCoords/s`) and
  WebGPU `0-u64` parity is not needed.
- **Use `RA-PRNG`** when you need reproducible 2D `(key, addr)` trajectories
  (`1 thread == N threads` under dynamic work-stealing), `AVX2`/`RVV`/`NEON`
  vectorization without 64-bit vector multiplies, bit-exact `CPU == CUDA == WebGPU (WGSL)`
  streams (`RA4x32`), multiplier-less AI vector kernels (`RA32x32-vec`), or
  `0-DSP / 0-BRAM` FPGA/ASIC cores (`RA32-rtl`).

---

## Terabyte-Scale Statistical Validation

Every `v1.0.0` realization passes formal bijectivity proofs (`Z3 UNSAT`) and
full-scale empirical batteries with **zero failures** (raw logs and p-value
distributions in [`benchmarks/SUMMARY.md`](benchmarks/SUMMARY.md)):

| Realization | Formal Proof | `PractRand` (1D + Adversarial 2D) | `TestU01 BigCrush` (`normal` / `bitrev` / `lsb`) | `SmokeRand full` (`1–2 TiB`) & `coll64dec` (`2 TiB`) | `Blackman–Vigna HWD` (`1 TiB`) | Algebraic & Birthday (`modlin` / `coll-birth` / `NIST` / `gjrand`) |
| --- | --- | --- | --- | --- | --- | --- |
| **`RA64`** | `Z3 UNSAT` | **`1 TiB × 2`** + `19/19` 2D (`66 GiB`) PASS | **`480 / 480`** PASS (`+` 3 slices) | **`65 / 65`** (`Q=4.00`) · `ncoll=3` (`p=0.433`) | **PASS** (`p=0.599`) | **All PASS** (`16/16` 48-bit Poisson `p=0.287`) |
| **`RA32`** | `Z3 UNSAT` | **`1 TiB × 2`** + `19/19` 2D (`66 GiB`) PASS | **`480 / 480`** PASS | **`64 / 65`** + 1 mild (`Q=4.00`) · `ncoll=1` (`p=0.092`) | **PASS** (`p=0.520`) | **All PASS** (`16/16` 48-bit Poisson `p=0.309`) |
| **`RA4x32`** | `Z3 UNSAT` | **`1 TiB × 2`** + `19/19` 2D (`62 GiB`) PASS | **`480 / 480`** PASS | **`65 / 65`** (`Q=4.00`) · `ncoll=1` (`p=0.092`) | **PASS** (`p=0.626`) | **All PASS** (`CPU == CUDA == WGSL` KAT `0` diff) |
| **`RA32x32-vec`** | `Z3 UNSAT` | **`128 GiB × 2`** + `20 GB` 5-regime PASS | **`480 / 480`** PASS | **`65 / 65`** (`Q=4.00`) · `ncoll=3` (`p=0.433`) | **PASS** (`p=0.309`) | **All PASS** (`WH == BH == Quasar` `0/4,096` diff) |
| **`RA32-rtl`** | `Z3 UNSAT` | **`128 GiB × 2`** PASS | **`479 / 480`** + 1 mild PASS | **`65 / 65`** (`Q=4.00`) · `ncoll=5` (`p=0.785`) | **PASS** (`p=0.887`) | **All PASS** (`C99 == Verilog` `568/568` KAT `0` diff) |

---

## Repository Layout & Earlier Generations

| Path | Contents |
| --- | --- |
| [`family/`](family/README.md) | **Canonical `v1.0.0` standalone C99 headers**, Golden `KAT.hex` vectors, CUDA/WGSL backends, and [`test_family_kat.c`](family/test_family_kat.c) |
| [`visualizer/`](visualizer/README.md) | Zero-build interactive step-by-step web visualizer ([live on GitHub Pages](https://hamzy-hams.github.io/ra_prng/)), verified bit-exact against `family/*/KAT.hex` |
| [`benchmarks/`](benchmarks/SUMMARY.md) | Terabyte statistical logs (`statistical/`), cross-machine cycle stability (`speed/`), Monte Carlo & work-stealing workloads (`workloads/`), and FPGA/VPU synthesis (`hardware/`) |
| [`pip-ra-core/`](pip-ra-core/README.md) & [`src/ra_core/`](src/ra_core/) | Earlier array-buffered 32-bit 2D engine (`RA-Core v2`, frozen for reproducibility) with Cython `numpy.random.BitGenerator` bindings (`pip install ./pip-ra-core`) |
| `src/ra_prng2/`, `bindings/cpython/` | First-generation dual-array 32-bit generator from the CSAI2025 manuscript (`make build-c && make test`) |
| `research/`, `experiments/`, [`docs/`](docs/STRUCTURE.md) | Archived manuscripts, `RA-Core v2` reproducibility artifacts ([`REPRODUCIBILITY.md`](research/2026-9_ra-core-paper/REPRODUCIBILITY.md)), testing SOP, and methodological [`ERRATA.md`](docs/ERRATA.md) |

---

## License & Citation

Dual-track open licensing preserves friction-free commercial/open-source adoption
alongside academic attribution:

- **Source code, headers, bindings, tests, benchmarks, and visualizer**
  (`family/`, `src/`, `bindings/`, `pip-ra-core/`, `tests/`, `tools/`,
  `benchmarks/`, `visualizer/`): **Apache License 2.0** ([`LICENSE`](LICENSE)
  and [`NOTICE`](NOTICE)).
- **Manuscripts, specifications, figures, and documentation** (`research/`,
  `docs/`): **Creative Commons Attribution 4.0 (CC BY 4.0)**
  ([`LICENSE-DOCS`](LICENSE-DOCS)).

Machine-readable metadata is provided in [`CITATION.cff`](CITATION.cff) (or use
GitHub's **"Cite this repository"** button):

- **Hamas A. Rahman** (Dec 2026), *"RA: Stream-Speed Random-Access Pseudorandom
  Number Generators Without Hardware Multipliers Across Architectures,"* Zenodo
  preprint, DOI: [`10.5281/zenodo.25732780`](https://doi.org/10.5281/zenodo.25732780).

Created and maintained by **Hamas A. Rahman** ([@hamzy-hams](https://github.com/hamzy-hams) · [Website](https://hamzy-hams.github.io) · [ORCID](https://orcid.org/0009-0002-6083-0295) · [nexthamas95@gmail.com](mailto:nexthamas95@gmail.com)).
