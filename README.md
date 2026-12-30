# RA-PRNG: The RA Family of Pseudorandom Number Generators

> **Authorship:** Created and maintained by **Hamas A. Rahman** ([`@hamzy-hams`](https://github.com/hamzy-hams)) at [`hamzy-hams/ra_prng`](https://github.com/hamzy-hams/ra_prng).

`RA-PRNG` is a family of deterministic, non-cryptographic pseudorandom number
generators built to solve a specific architectural gap: **getting $O(1)$ 2D
`(key, addr)` random access and exact algebraic period guarantees without paying
per-word cryptographic round costs or relying on hardware integer multipliers.**

Most fast generators force a choice between two extremes: stateless
counter-based ciphers that re-run 10 to 20 expensive mixing rounds on every
coordinate, or small-state 1D sequential engines that are fast in a single loop
but expensive to seed per trajectory and tied to 64-bit multipliers or strict
F2-linearity. RA splits the work into two stages:

1. **Pay full avalanche once upstream:** Opening a `(key, addr)` coordinate runs
   a compact bijective mixer once to separate neighboring streams cleanly across
   all bit planes.
2. **Stream multiply-free downstream:** Subsequent words advance through a
   locally bijective (`Z3 UNSAT`) state transition that mixes integer addition
   carry and bitwise shifts/rotations directly inside a register-resident state,
   anchored by a **64-bit odd-Weyl counter** for an exact minimum period
   (`>= 2^64` per stream in `RA64`/`RA32`/`RA4x32`/`RA32-rtl`). Projecting a
   wider internal state (`24`–`32 B`) to 32-bit or 64-bit output yields natural
   Poisson collision statistics without zero-state stalls or inter-seed
   differential leaks.

Because the steady-state loop uses **zero integer multiplications (`0-imul`)**,
the architecture adapts cleanly across hardware targets where multiplier-heavy
or stateful designs hit a wall:

- **Multiple CPU architectures & wide SIMD (`RA64` & `RA32` on `x86-64 AVX2/AVX-512`, `ARM NEON/SVE`, `RISC-V RVV`):**
  Runs at `2.41 cyc/u64` (`9.25 GiB/s`) in strict scalar 1D loops (`#1` among
  256-bit-state PRNGs) and scales natively to `32.2`–`35.5 GiB/s` on `AVX2`
  without requiring 64-bit vector multiply instructions (`vpmullq`).
- **Cross-platform GPUs & `0-u64` WebGPU shaders (`RA4x32`):**
  Produces `4×32-bit` (`16 B`) per step in `24 B` of state using `100% 0-MUL`
  and `0-u64` operations with bit-exact parity across C99, CUDA, and WebGPU
  (`WGSL`), outperforming `Philox4x32-10` on FP32 Monte Carlo GPU workloads.
- **Multiplier-less AI vector engines (`RA32x32-vec` on Tenstorrent Wormhole / Blackhole / Quasar):**
  Runs in `12.00` cycles/row (`32` lanes) in `3` vector registers using zero
  multipliers and zero barrel rotators (`2.14x`–`2.51x` tile speedup).
- **0-DSP / 0-BRAM FPGA & ASIC logic (`RA32-rtl`):**
  Synthesizes a 1-word/clock steady datapath in `272` LUT4 (`121.1 MHz`) and a
  standalone 2D-addressable core in `824` LUT4 (`124.4 MHz`) on Lattice ECP5
  (`18.2x`–`55.1x` smaller LUT footprint than `0-DSP` `Philox2x32-6`).
- **End-to-end parallel workloads:**
  Delivers scheduler-invariant deterministic trees (`DFS == BFS == OpenMP`
  work-stealing) and `1.9x` to `2.9x` speedups on short-to-medium `(key, addr)`
  Monte Carlo trajectories via zero-table register-only startup.

> **Note:** Some code comments/identifiers are still in Indonesian and have not
> yet been translated to English.
> This PRNG is **not designed or intended for cryptographic use!!!**

### Pareto Frontier: When NOT to Use vs. When to Use RA

**When NOT to use RA (where existing designs already sit at the ceiling):**
- **Minimal-state (`8 B`) 1D scalar loops that tolerate 64-bit state:** `RA64`
  (`32 B` state, `2.41 cyc/u64` strict scalar) is faster than `256`-bit-state
  1D peers (`sfc64` `2.60c`, `xoshiro256++` `3.04c`), whereas 1-word `8 B`
  generators (`wyrand` `2.10c`) shave ~0.3 cycles by keeping zero hidden state
  bits (trading off full-range 64-bit collision indistinguishability and native
  2D `(key, addr)` addressing). Likewise, scalar 32-bit `RA32` (`4.22 cyc/u32`
  in 1D) trails `PCG32` (`3.60c`) when 64-bit arithmetic is available and SIMD
  or `0-MUL` portability is unnecessary.
- **Single-draw (`K = 1`–`4`) compute on GPUs with dedicated `IMAD.HI` units:**
  On GPU architectures where 32-bit integer high-multiply is hardware-native and
  per-thread trajectory length is only 1 to 4 draws, stateless `Philox4x32`
  remains faster (`48`–`55` vs `30`–`41 GCoords/s`).
- **Cryptographic or adversarial security contexts:** RA is strictly
  non-cryptographic; use `ChaCha20` or hardware AES-CTR when unpredictability
  against an active adversary is required.

**When to use RA (where RA wins structurally):**
- **Parallel 2D `(key, addr)` simulations & variable-length Monte Carlo bursts:**
  Pay full avalanche mixing once per coordinate with zero-table register startup,
  then stream subsequent words cheaply (`2.55c` at `K=1` down to `0.63 cyc/u64`
  at `K=1024`, `1.9x` to `2.9x` end-to-end Monte Carlo speedup, and bit-exact
  results across dynamic work-stealing trees).
- **Wide SIMD & strict `32 B`-state scalar loops (`RA64` & `RA32`):**
  Runs at `2.41 cyc/u64` (`0.30 C/B`) in strict scalar 1D and sustains `32.2` to
  `35.5 GiB/s` single-core (`77.6 GiB/s` OpenMP `2C/4T`) on `AVX2` with zero
  integer multiplications (`0-imul`), avoiding the `vpmullq` bottleneck.
- **Universal GPU & `0-u64` WebGPU (`WGSL`) shaders (`RA4x32`):**
  Delivers bit-exact `CPU == CUDA == WebGPU` `4×32-bit` streams (`100% 0-MUL &
  0-u64`, `0` register spills) and `4,412 MPaths/s` on Tesla T4 FP32 Asian GBM
  without `curand_init` state-allocation overhead.
- **Multiplier-less AI accelerators & vector NPUs (`RA32x32-vec`):**
  Runs in `12.00` cycles/row in `3` vector registers with zero multipliers and
  zero barrel rotators across Tenstorrent Wormhole, Blackhole, and Quasar SFPUs.
- **0-DSP / 0-BRAM FPGA & custom digital logic (`RA32-rtl`):**
  Synthesizes 1-word/clock steady datapaths in `272` LUT4 and standalone
  2D-addressable cores in `824` LUT4 at `>120 MHz` (`18.2x`–`55.1x` smaller
  logic footprint than `0-DSP` `Philox2x32-6`, freeing DSP slices for compute).

### Verification & Benchmark Presentation (`family/` `v1.0.0`)

Every production member is gated by formal round bijectivity proofs (`Z3`),
reduced-round ablation failure boundaries, multi-seed/multi-orientation
`PractRand` (up to 1 TiB + 57 adversarial 2D regimes), 3-mode/3-slice
`TestU01 BigCrush` with decade p-value residual histograms, `Blackman-Vigna HWD`,
`modlin`, exact Poisson collision checks (`coll-birth` / `Colsampler`), and
pinned-core `LFENCE + RDTSCP` cycle tables with `CV%` stability ratings.

### Preprint & Canonical Family (`family/`)

- **Preprint (Zenodo DOI):** Hamas A. Rahman, *"RA: Stream-Speed Random-Access Pseudorandom Number Generators Without Hardware Multipliers Across Architectures"* (Dec 2026), [`10.5281/zenodo.25732780`](https://doi.org/10.5281/zenodo.25732780).
- **Standalone C99 Headers & Golden KATs (`v1.0.0`):** [`family/`](family/README.md) (`RA64`, `RA32`, `RA4x32` with CUDA/WGSL backends, `RA32x32-vec`, `RA32-rtl`).
- **Interactive Multi-Family Web Visualizer:** [`visualizer/`](visualizer/README.md) (zero-build bit-exact step-by-step inspector for all five `v1.0.0` members; GitHub Pages target: [`https://hamzy-hams.github.io/ra_prng/`](https://hamzy-hams.github.io/ra_prng/)).
- **Benchmark & Terabyte Validation Archive:** [`benchmarks/SUMMARY.md`](benchmarks/SUMMARY.md).

### Background & Lineage

Rooted in first-principles permutation and statistical-battery experiments
dating back to 2023-2024 and formalized in mid-2025 with the CSAI2025 paper
covering 32-bit `RA-PRNG2` and 64-bit `RA-PRNG3` (*ZepFold*), the architecture
evolved through `RA-Core v1` and `RA-Core v2` (`src/ra_core/`) into the
register-resident `v1.0.0` parameterized family under [`family/`](family/README.md)
(`RA64`, `RA32`, `RA4x32`, `RA32x32-vec`, `RA32-rtl`).

## What's in this repository

| Path | What it is | Status |
|---|---|---|
| `src/ra_prng2/c/`, `src/ra_prng2/python/` | The 32-bit generator described in the CSAI2025 paper — canonical (`ra_prng2.c`), OpenMP-parallel (`ra_prng2_thread.c`), struct-refactored (`ra_prng2_struct.c`, backs the Python binding), and a pure-Python reference port (`ra_prng2.py`) | Stable |
| `src/ra_prng3/c/` | 64-bit experimental successor (`ZepFold` core), larger internal state, theoretical period up to 2^32832 | Experimental — **do not use** |
| `src/ra_core/c/` | Current production `ra_core v2` addressable/orbit-addressing generator (`ra_core.c`, `ra_core.h`, `ra_core_engine.c`, `ra_core_engine.h`) — see the `ra_core v2` section below | Stable |
| `pip-ra-core/` | Installable Python package (`ra-core`) wrapping `src/ra_core/c/` via `ctypes` and a Cython `numpy.random.BitGenerator` extension (see [`pip-ra-core/README.md`](pip-ra-core/README.md)) | Stable |
| `bindings/cpython/` | Installable `pip install .` package — a `ctypes` wrapper calling straight into `ra_prng2_struct.c`, no logic reimplemented in Python | Stable |
| `tests/` | Cross-language equivalence and unit tests for `ra_prng2` (paired with `pip-ra-core/tests/` for `ra_core`) | Active |
| `tools/battery/` | Shared statistical test drivers (avalanche and PractRand gate helpers) | Research tooling |
| `visualizer/` | Zero-build interactive step-by-step web visualizer for all five `v1.0.0` family members (`RA64`, `RA32`, `RA4x32`, `RA32x32-vec`, `RA32-rtl`), verified bit-exact against `family/*/KAT.hex` | Active (`v1.0.0`) |
| `benchmarks/comparisons/source/` | A *derived* file-shuffling CLI tool (`--input`/`--output`/`--seed`/...) built on the same mixing ideas but with its own permutation/index math — not the paper algorithm itself | Separate tool |
| `benchmarks/results/`, `benchmarks/comparisons/` | Precomputed statistical-test output and throughput/entropy comparisons vs xoshiro256\*\*, PCG32, Philox4x32, ChaCha20, `/dev/urandom` | Reference data |
| `experiments/` | Preserved `ra_core v2` statistical validation, shootout, Monte Carlo, cross-machine, and exploratory GPU evidence folders (earlier pre-v2 investigations remain in git history) | Paper evidence |
| `sub-projects/` | Downstream applications (`image_encrypting`, `fingerprinting_tools`) | Placeholders, not yet implemented |
| `research/` | Conference paper manuscripts — CSAI2025 (accepted by reviewers for oral presentation & publication, but never actually presented or published due to lack of funding), ICCS2026, and the current `ra_core v2` manuscript in [`research/2026-9_ra-core-paper/`](research/2026-9_ra-core-paper/REPRODUCIBILITY.md) | See Citation |

See [`docs/STRUCTURE.md`](docs/STRUCTURE.md) for the full directory map and
exactly how `ra_prng2`, `ra_prng3`, `ra_core`, and the CLI shuffle variants
under `benchmarks/comparisons/source/` relate to each other.

## RA Family Architecture Taxonomy

All generators developed under the **RA-PRNG** umbrella follow a unified naming
rule: **one canonical algorithm name defines one bit-exact output stream
(Golden KAT)**. Execution backends (scalar C, AVX2 `x8`, AVX-512 `x16`, NEON, or
CUDA/ROCm) must emit identical bits for the same family member and are never
assigned separate algorithm names. Conversely, variants tailored to distinct
silicon morphologies with modified arithmetic primitives carry explicit member
names:

| Family Member | API / Code Prefix | Generation & Silicon Role | Status |
|---|---|---|---|
| **`RA64`** | `ra64` (`family/ra64/`) | Native 64-bit register-resident (`32 B`) 2D addressable & `0-MUL` streaming flagship for 64-bit CPUs, AVX2, and multi-core servers | **Active (`v1.0.0`)** |
| **`RA32`** | `ra32` (`family/ra32/`) | Compact 32-bit register-resident (`24 B`) 2D addressable & `0-MUL` streaming companion for 32-bit scalar and AVX2 workloads | **Active (`v1.0.0`)** |
| **`RA4x32`** | `ra4x32` (`family/ra4x32/`) | Universal `4×32b` (`24 B`), `100% 0-MUL & 0-u64` engine with bit-exact parity across CPUs, CUDA GPUs, and WebGPU (`WGSL`) shaders | **Active (`v1.0.0`)** |
| **`RA32x32-vec`** | `ra32x32_vec` (`family/ra32x32_vec/`) | `32×32b` (`12 B/lane`), `100% 0-MUL & 0-ROT` 3-register engine for AI vector units and high-throughput GPU 2D bursts | **Active (`v1.0.0`)** |
| **`RA32-rtl`** | `ra32_rtl` (`family/ra32_rtl/`) | Gate-optimized `31-AND` XAG hardware variant (`100% 0-MUL`) targeting `0-DSP / 0-BRAM` FPGA and ASIC synthesis | **Active (`v1.0.0`)** |
| **`RA-Core v2`** | `ra_core` (`src/ra_core/`) | Frozen array-buffered 32-bit 2D addressable/streaming generation (`Opsi_A3 + W2_D2_xag_opt + eng_v2_E2`) | **Stable (frozen `v2`)** |
| **`RA-PRNG2`** | `ra_prng2` | First-generation dual-array (2x256) 32-bit generator (CSAI2025 / ICCS2026 manuscripts) | Stable (historical) |
| **`RA-PRNG3` (*ZepFold*)** | `ra_prng3` | Early experimental 64-bit large-state prototype (superseded by the `RA64` track) | Legacy / experimental |
| **`RA-Shuffle CLI`** | `benchmarks/comparisons/source/` | Derived file-shuffling CLI utility built on RA mixing concepts (distinct from canonical stream kernels) | Separate utility |

## Research boundary

This repository owns the RA generator design, production implementation,
statistical evaluation, reproducibility checks, and manuscripts. Its application
benchmarks characterize RA's behavior and suitable workloads; they do not by
themselves establish a reason for an existing simulation project to replace its
PRNG. End-to-end audits of external scientific simulation workflows (sampling,
kernels, and build tuning independent of PRNG choice) are conducted separately
outside this repository.

## Build & install

```bash
make build-c          # -> build/bin/{ra_prng2, ra_prng2_thread, ra_prng3, ra_core}
make build-ext        # -> build/lib/libra_prng2.so (used by bindings/cpython/_ra_prng2.py)
make build-ext-core   # -> build/lib/libra_core_engine.so (used by pip-ra-core ctypes dev loop)
make install          # editable install of ra_prng2 (pip install -e .)
make test             # run tests/ (ra_prng2 Python/C equivalence tests)
make clean            # remove build/ and pip-ra-core build artifacts
```

To verify `ra_core` directly and run the full test suite (both `ra_prng2` and
`ra_core`, including frozen Golden KAT vectors):

```bash
make build-c build-ext build-ext-core
./build/bin/ra_core validate
pip install ./pip-ra-core
pytest tests/ pip-ra-core/tests/
```

Or compile the standalone C binaries manually:

```bash
# Standard ra_prng2
gcc -O3 -march=native -std=gnu17 -include stdalign.h src/ra_prng2/c/ra_prng2.c -o ra_prng2

# OpenMP-enabled ra_prng2
gcc -O3 -march=native -std=gnu17 -include stdalign.h -fopenmp src/ra_prng2/c/ra_prng2_thread.c -o ra_prng2_thread

# Production ra_core v2 CLI
gcc -O3 -march=native -std=gnu17 -include stdalign.h src/ra_core/c/ra_core.c -o ra_core
```

The default output is either the raw random stream or the result of the
folding process, depending on the binary.

### Python

```bash
pip install .              # ra_prng2 package (compiles libra_prng2.so with gcc)
pip install ./pip-ra-core  # ra_core package (compiles libra_core_engine.so + Cython BitGenerator)
```

Because compilation uses `-march=native`, install **on the machine it will
run on** — do not copy a wheel built on one machine to another with a
different CPU.

```python
from bindings.cpython._ra_prng2 import RaPrng2

r = RaPrng2(seed=42)
r.next()        # one output
r.advance(10)   # advance 10 outputs, return the last
```

For the `ra_core` Python API (`eval_k1`, `generate`, `generate_x8`,
`RaCoreEngine`, `RaCoreBitGenerator`), see [`pip-ra-core/README.md`](pip-ra-core/README.md).
See [`CONTRIBUTING.md`](CONTRIBUTING.md) for the build workflow and coding conventions.

## Statistical validation

Results below are for `ra_prng2` (`benchmarks/results/ra_prng2_original/`):

* **Dieharder**: 113 PASSED, 2 WEAK, 0 FAILED — WEAK flags are expected and
  also appear in Xoshiro, PCG, and ChaCha20
* **NIST STS**: full battery passed, all sub-tests within the expected
  pass-rate range
* **TestU01 BigCrush** (v1.2.3): all 160 statistics passed, no failures
* **PractRand**: no anomalies through 128 GB of output

For `ra_core v2` validation (57/57 PractRand regimes, 8 GiB canonical orbit,
114-subtest Dieharder, 2D SAC/BIC, and frozen Golden KATs), see the
[final battery report](experiments/2026-11-04_v2-final-battery/RESULTS.md).

## Performance

Historical `ra_prng2`/`ra_prng3` throughput comparisons on Intel Core i3-1115G4
/ Arch Linux 6.8.7 / GCC 13.2.0 are archived under `benchmarks/comparisons/`:

* `ra_prng2` outperforms ChaCha20 and `/dev/urandom` in raw throughput
* `ra_prng3` (experimental) surpasses Philox4x32 in raw RNG throughput

> **Note:** An earlier pre-2026-09 throughput claim (30,303 MB/s) turned out to
> be non-reproducible (~7,019 MB/s replaying the same formula on this machine),
> and a September 2026 `ra_core v1` `singleblock K=255` figure (20,018 MB/s)
> was later invalidated by a Dead-Code Elimination audit (see
> [`docs/ERRATA.md`](docs/ERRATA.md)). Use only the re-verified `ra_core v2`
> reports linked below for current performance claims.

### `ra_core v2` (C core and Python binding)

The current production formula is `Opsi_A3` + `W2_D2_xag_opt` with the
`eng_v2_E2` stateful engine (`src/ra_core/c/`, wrapped in `pip-ra-core/`). It
was promoted on 2026-11-04 after passing the final statistical battery and
bit-exactness gates; cross-machine validation on a second host was completed on
2026-11-05. The current manuscript is
[`research/2026-9_ra-core-paper/DRAFT_v2.md`](research/2026-9_ra-core-paper/DRAFT_v2.md)
with [`ieee/main.tex`](research/2026-9_ra-core-paper/ieee/main.tex), its
compiled PDF, and the frozen checksum index in
[`REPRODUCIBILITY.md`](research/2026-9_ra-core-paper/REPRODUCIBILITY.md).

For current measurements and their exact scope, see:

* [Final battery, KAT freeze, and production microbenchmark](experiments/2026-11-04_v2-final-battery/RESULTS.md)
* [Stateful OTF engine optimization (`eng_v2_E2`)](experiments/2026-11-04_v2-engine-opt/RESULTS.md)
* [Fairness-audited PRNG shootout and Monte Carlo baselines](experiments/2026-11-04_v2-prng-shootout-and-mc/RESULTS.md) ([fairness audit](experiments/2026-11-04_v2-prng-shootout-and-mc/FAIRNESS_AUDIT.md))
* [Clean same-work Monte Carlo shootout](experiments/2026-11-04_v2-clean-mc-harness/RESULTS.md)
* [Second-machine cross-compiler validation](experiments/2026-11-05_v2-vps-final-benchmark/RESULTS.md)
* [Exploratory GPU parity and timing study](experiments/2026-11-05_gpu-batch1/RESULTS.md) (and [initial K1 Colab probe](experiments/2026-11-05_gpu-colab-k1/RESULTS.md))

The GPU study establishes bit-exact CPU/GPU parity on one Blackwell device; it
is not a general GPU performance claim.

#### Historical development and benchmark notes

The RA lineage grew out of first-principles random-sampling experiments started
before this repository existed (2022-2024): early Python prototypes built to
sample large integer search spaces (originally for reverse-Collatz exploration)
were iteratively stripped of slow bit-by-bit state steps, reworked into
whole-word array permutations to pass the NIST Statistical Test Suite, and
ported to low-level C in 2024-2025. That effort crystallized in mid-2025 (June
2025) as `ra_prng2` (32-bit dual-array in-place permutation) and `ra_prng3`
(*ZepFold*, an early 64-bit large-state prototype), both presented in the
CSAI2025 paper (*"ra_prng2 and Beyond..."*) and expanded in the ICCS2026
manuscript. While those first-generation stateful engines passed standard
batteries (BigCrush, PractRand 128 GB, NIST STS, Dieharder) with competitive
sequential throughput, parallel simulation and reproducible replay workloads
demanded direct `(key, addr)` random access without copying kilobyte-scale state
tables.

That requirement led to `ra_core`, beginning with the September 2026 `v1`
dual-mode addressable design (`ra_core_orbit` for continuous multi-cycle streams
and `ra_core_singleblock` for bounded `K <= 255` bursts), which introduced
64-bit `(key, addr_hi)` addressing to eliminate birthday-paradox collisions
under repeated 32-bit keys.
Subsequent diagnostics showed that `v1` still suffered from 1D affine
key-mixing coupling under constant-coordinate seeding, an `O(N)` end-of-cycle
reseed scan, and a serial lag-1 feedback dependency; these motivated the
`v2` redesign (`Opsi_A3`, `W2_D2_xag_opt`, and `eng_v2_E2`).

A disassembly audit on 2026-11-02 also found that the earlier September 2026
`20,018 MB/s` (`0.191 ns/word`) throughput claim for `v1` `singleblock K=255`
was a GCC `-O3` Dead-Code Elimination artifact caused by benchmarking with
`raw_stream = NULL`. That correction and earlier methodological errata are
documented in [`docs/ERRATA.md`](docs/ERRATA.md), and the pre-v2 experiment
artifacts remain preserved in pre-v2 git history.

## Validation Archives (`benchmarks/` & `experiments/`)

- **[`benchmarks/SUMMARY.md`](benchmarks/SUMMARY.md):** Unified Terabyte
  statistical validation (`PractRand`, `TestU01 BigCrush` 3-mode, `SmokeRand`
  `full` + `coll64dec 2 TiB`, `HWD 1 TiB`, `modlin`, `coll-birth`), cross-machine
  `LFENCE + RDTSCP` speed tables, OpenMP scaling, Tesla T4 CUDA SIMT benchmarks,
  and Yosys/ECP5 + Tensix SFPU hardware synthesis for the `v1.0.0` `family/`
  realizations.
- **`experiments/`:** Seven preserved `ra_core v2` validation directories
  backing `src/ra_core/c/`, `pip-ra-core/`, and `research/2026-9_ra-core-paper/`.

## Released Milestones & Ongoing Tracks (`v1.0.0`)

* **Register-resident 2D CPU & GPU/WebGPU family (`RA64`, `RA32`, `RA4x32` — `v1.0.0` released):**
  standalone zero-dependency C99 headers ([`family/`](family/README.md)) with
  frozen Golden KATs, `AVX2` SIMD paths, and bit-exact CUDA/WebGPU (`WGSL`)
  backends.
* **Specialized AI vector & `0-DSP` hardware cores (`RA32x32-vec`, `RA32-rtl` — `v1.0.0` released):**
  `12`-cycle rotate-free/multiply-free 32-lane vector kernel (`0/4,096`
  cross-chip mismatch across Wormhole, Blackhole, and Quasar) and `0-DSP/0-BRAM`
  XAG hardware core verified against Verilog simulation and ECP5 place-and-route.
* **Preprint DOI & interactive bit-exact visualizer (`v1.0.0` live):**
  published on Zenodo ([`10.5281/zenodo.25732780`](https://doi.org/10.5281/zenodo.25732780))
  alongside the live zero-build step-by-step web visualizer at
  [`https://hamzy-hams.github.io/ra_prng/`](https://hamzy-hams.github.io/ra_prng/).
* **Ongoing ecosystem integrations:** upstream community benchmark evaluations
  and native SIMD (`AVX-512`, `ARM NEON/SVE`, `RISC-V RVV 1.0`) / shader ports
  governed by the bit-exact backend contract in [`family/README.md`](family/README.md).

## License

This repository uses dual-track open licensing so the code can be freely adopted
and benchmarked across open-source and commercial systems while preserving clear
authorship attribution:

* **Source code, bindings, test suites, benchmarks, visualizer, and tooling** (`src/`,
  `family/`, `bindings/`, `pip-ra-core/`, `tests/`, `tools/`, `benchmarks/`, `visualizer/`): licensed
  under the **Apache License, Version 2.0** ([`LICENSE`](LICENSE)) with
  mandatory attribution notices in [`NOTICE`](NOTICE).
* **Research manuscripts, specifications, and written documentation**
  (`research/`, `docs/`): licensed under the **Creative Commons Attribution 4.0
  International License (CC BY 4.0)** ([`LICENSE-DOCS`](LICENSE-DOCS)).

## Citation

Machine-readable citation metadata is provided in [`CITATION.cff`](CITATION.cff)
(use GitHub's **"Cite this repository"** button for BibTeX or APA). When citing
or redistributing any member of the RA-PRNG family, please attribute **Hamas A.
Rahman** and link to [`https://github.com/hamzy-hams/ra_prng`](https://github.com/hamzy-hams/ra_prng).

Manuscripts and Preprint DOI:

* **RA Family Preprint (Dec 2026, Zenodo DOI [`10.5281/zenodo.25732780`](https://doi.org/10.5281/zenodo.25732780)):**
  Hamas A. Rahman, *"RA: Stream-Speed Random-Access Pseudorandom Number
  Generators Without Hardware Multipliers Across Architectures"* — covers the
  five canonical `v1.0.0` realizations (`RA64`, `RA32`, `RA4x32`, `RA32x32-vec`,
  `RA32-rtl`).
* **CSAI2025** (mid-2025 manuscript covering `ra_prng2` and `ra_prng3` /
  *ZepFold*; accepted by reviewers for oral presentation & publication, but not
  presented due to funding constraints): *"ra_prng2 and Beyond: An Array-Based
  PRNG Architecture for Efficient Random Generation"*
  (`research/csai2025_ra_prng/`)
* **ICCS2026** (prepared manuscript): *"Array-Native Randomness: An Efficient
  Unified Permutation-Generation Architecture with Deterministic and High
  Sensitivity Properties"* (`research/iccs2026_ra_prng/`)
* **`RA-Core v2` manuscript**: *"`ra_core v2`: Deferred Prefix Computation and
  2D Cross-Pre-Mixed Seeding for Addressable Permutation-Stream Pseudorandom
  Number Generation"*
  ([`research/2026-9_ra-core-paper/DRAFT_v2.md`](research/2026-9_ra-core-paper/DRAFT_v2.md))

## Contribution

External code contributions are gated by the 4-tier statistical and bit-exactness
promotion policy in [`docs/TESTING_SOP.md`](docs/TESTING_SOP.md) and
[`CONTRIBUTING.md`](CONTRIBUTING.md). Technical feedback, benchmark reports, and
discussions are welcome via GitHub Issues and Discussions.

## Author

Created and maintained by **Hamas A. Rahman** (**[@hamzy-hams](https://github.com/hamzy-hams)**),
independent researcher in pseudorandom number generation, low-level systems,
and algorithmic optimization.

- **Author**: Hamas A. Rahman
- **GitHub**: [github.com/hamzy-hams](https://github.com/hamzy-hams)
- **Repository**: [github.com/hamzy-hams/ra_prng](https://github.com/hamzy-hams/ra_prng)
- **Discord**: `hamzyhams`
- **Contact Email**: nexthamas95@gmail.com
