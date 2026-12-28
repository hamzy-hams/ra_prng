# Cross-Machine `LFENCE+RDTSCP` Cycle-Timing Stability (`v3` Family, `2026-12-24..25`)

> **Benchmark Reading Guide & Compiler Profile Notes**
> - **Word-width normalization:** `RA64`, `xoshiro256++`, `xoshiro256**`, `sfc64`, `wyrand`, `SplitMix64`, and `Squares64` report **`cyc/u64`** (`8 B`/word), whereas `RA32`, `PCG32`, `Philox4x32`, `RA32x32-vec`, and `RA32-rtl` report **`cyc/u32`** (`4 B`/word). Always compare equal widths or normalize via **`C/B` (cycles/byte)** and **`GiB/s`**. On 64-bit CPUs, `ra64_next_u32()` delivers `~1.20 cyc/u32` (`0.30 C/B`), while `RA32(v1.0-rc)` (`24 B`, `0-MUL`) targets native 32-bit domains (`WGSL`/shaders without `u64`, AVX2 `epi32`, 32-bit MCUs, and short-`K` 2D OTF).
> - **`-O3` auto-vectorization/unroll artifact vs strict scalar:** Under `-O3 -march=native` (Sections 1–2.1), GCC auto-vectorizes or unrolls single-counter generators such as `SplitMix64` (`0.99 cyc/u64` here; `1.60 cyc/u64` with `INVALID` CV in isolated 1D runs), hiding its true single-stream scalar cost (**`3.46 cyc/u64`**). Always consult **Section 2.2 (`STRICT` scalar: `-fno-tree-vectorize -fno-unroll-loops`)** for apples-to-apples 1D scalar comparisons.
> - **State width & statistical constraints:** Raw cycles must be read alongside state capacity. 64-bit-state generators (`wyrand`, `SplitMix64`) have zero hidden state bits (multi-stream birthday collision ceiling at $\sim 2^{32}$ draws; `SplitMix64` fails `SmokeRand coll64`), and `xoshiro256++/**` have $\mathbb{F}_2$-linear state transitions.

Measured with [`experiments/2026-12-24_family-workloads-and-cycles/bench_family_suite.c`](../../experiments/2026-12-24_family-workloads-and-cycles/bench_family_suite.c) and [`experiments/2026-12-25_axiomatic-2d-ra32-ra64/bench_axiomatic_2d.c`](../../experiments/2026-12-25_axiomatic-2d-ra32-ra64/bench_axiomatic_2d.c) (`gcc -std=gnu17 -O3 -march=native -Wall -Wextra -Werror`, 6 warm-up + 64 timed epochs pinned via `taskset -c 1`). Both **untrimmed `RawCV%`** (`sorted[0..63]`, exposing OS timer/preemption spikes) and **interquartile `IQRCV%`** (`sorted[16..47]`, intrinsic pipeline jitter) are reported. Cross-machine `KAT_CHECK: PASS` verified on both hosts.

## 1. VPS 8-vCPU KVM (Idle vCPU 1, Steady Clock)

Raw log: [`raw_cycles_vps.txt`](../../experiments/2026-12-24_family-workloads-and-cycles/raw_cycles_vps.txt)

| Regime | Generator | Unit | Min | Med | Mean | Max | RawCV% | IQRCV% | Rating (IQR) | C/B | GiB/s |
| --- | --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | --- | ---: | ---: |
| `R1_1D_Stream` | `RA64` | u64 | 7.42 | 7.43 | 8.70 | 16.28 | 29.52% | 2.24% | `GOOD` | 0.93 | 1.71 |
| `R1_1D_Stream` | `RA32-N256` | u32 | 9.09 | 9.63 | 9.72 | 11.52 | 4.42% | 0.89% | `EXCELLENT` | 2.41 | 0.76 |
| `R1_1D_Stream` | `RA32-N4` | u32 | 11.04 | 12.31 | 13.10 | 18.26 | 15.18% | 7.28% | `POOR` | 3.08 | 0.57 |
| `R1_1D_Stream` | `RA32x32-vec(C)` | u32 | 3.48 | 3.51 | 3.61 | 4.15 | 4.95% | 2.14% | `GOOD` | 0.88 | 2.06 |
| `R1_1D_Stream` | `RA32-rtl(C)` | u32 | 7.57 | 7.81 | 7.84 | 8.78 | 3.41% | 1.09% | `GOOD` | 1.95 | 0.95 |
| `R1_1D_Stream` | `xoshiro256++` | u64 | 3.48 | 3.48 | 3.80 | 5.18 | 12.07% | 5.65% | `POOR` | 0.43 | 3.91 |
| `R1_1D_Stream` | `SplitMix64` | u64 | 1.18 | 1.23 | 1.25 | 1.84 | 9.01% | 2.08% | `GOOD` | 0.15 | 11.90 |
| `R1_1D_Stream` | `PCG32` | u32 | 3.08 | 3.26 | 3.30 | 3.75 | 4.84% | 2.06% | `GOOD` | 0.82 | 2.25 |
| `R1_1D_Stream` | `Philox4x32` | u32 | 7.92 | 8.27 | 8.60 | 13.01 | 11.59% | 1.69% | `GOOD` | 2.07 | 0.86 |
| `R1_1D_Stream` | `Squares64` | u64 | 3.79 | 3.82 | 3.98 | 4.63 | 6.03% | 2.88% | `GOOD` | 0.48 | 3.73 |
| `R2_2D_K1` | **`RA64(OTF)`** | u64 | 2.17 | **2.18** | 2.29 | 4.21 | 14.39% | **0.13%** | `EXCELLENT` | **0.27** | **6.47** |
| `R2_2D_K1` | **`RA32(OTF)`** | u32 | 2.50 | **2.50** | 2.58 | 3.46 | 7.44% | **0.05%** | `EXCELLENT` | **0.63** | 2.88 |
| `R2_2D_K1` | `xoshiro256++` | u64 | 3.16 | 3.17 | 3.35 | 4.91 | 10.11% | 1.48% | `GOOD` | 0.40 | 4.44 |
| `R2_2D_K1` | `SplitMix64` | u64 | 1.62 | 1.63 | 1.70 | 3.06 | 13.37% | 0.12% | `EXCELLENT` | 0.20 | 8.74 |
| `R2_2D_K1` | `PCG32` | u32 | 1.16 | 1.17 | 1.21 | 1.84 | 9.94% | 0.06% | `EXCELLENT` | 0.29 | 6.14 |
| `R2_2D_K1` | `Philox4x32` | u32 | 11.76 | 11.80 | 12.17 | 13.86 | 3.94% | 2.25% | `GOOD` | 2.95 | 0.61 |
| `R2_2D_K1` | `Squares64` | u64 | 3.99 | 4.01 | 4.07 | 5.24 | 5.17% | 0.19% | `EXCELLENT` | 0.50 | 3.65 |
| `R3_2D_K4` | **`RA64(lazy)`** | u64 | 2.58 | **2.61** | 2.66 | 3.39 | 5.64% | **0.15%** | `EXCELLENT` | **0.33** | **5.58** |
| `R3_2D_K4` | **`RA32-N256`** | u32 | 1.22 | **1.23** | 1.28 | 1.91 | 8.74% | **1.49%** | `GOOD` | **0.31** | **5.82** |
| `R3_2D_K4` | `xoshiro256++` | u64 | 1.75 | 1.78 | 1.94 | 2.83 | 14.05% | 4.45% | `FAIR` | 0.22 | 7.67 |
| `R3_2D_K4` | `PCG32` | u32 | 2.81 | 3.30 | 3.47 | 5.06 | 12.85% | 4.18% | `FAIR` | 0.82 | 2.14 |
| `R3_2D_K4` | `Philox4x32` | u32 | 10.63 | 11.11 | 11.31 | 15.18 | 7.80% | 1.93% | `GOOD` | 2.78 | 0.66 |
| `R3_2D_K4` | `Squares64` | u64 | 3.15 | 3.47 | 3.73 | 5.42 | 15.92% | 7.00% | `POOR` | 0.43 | 3.99 |
| `R4_2D_K255` | `RA64` | u64 | 4.76 | 4.77 | 5.03 | 6.90 | 9.40% | 2.66% | `GOOD` | 0.60 | 2.95 |
| `R4_2D_K255` | `RA32-N256` | u32 | 4.34 | 4.35 | 4.63 | 7.29 | 12.53% | 2.59% | `GOOD` | 1.09 | 1.60 |
| `R4_2D_K255` | `xoshiro256++` | u64 | 0.65 | 0.65 | 0.66 | 0.96 | 6.16% | 0.01% | `EXCELLENT` | 0.08 | 22.53 |
| `R4_2D_K255` | `Philox4x32` | u32 | 7.77 | 7.98 | 8.09 | 9.53 | 5.33% | 1.97% | `GOOD` | 1.99 | 0.92 |
| `R4_2D_K255` | `Squares64` | u64 | 3.81 | 3.82 | 3.90 | 4.83 | 4.71% | 0.20% | `EXCELLENT` | 0.48 | 3.81 |
| `R5_Batch2KB` | `RA64` | u64 | 4.71 | 4.71 | 4.97 | 6.57 | 8.20% | 2.69% | `GOOD` | 0.59 | 2.99 |
| `R5_Batch2KB` | `RA32-N256` | u32 | 7.67 | 8.06 | 8.70 | 14.07 | 18.32% | 4.28% | `FAIR` | 2.02 | 0.85 |
| `R5_Batch2KB` | **`RA32x32-vec(C)`** | u32 | 0.32 | **0.32** | 0.34 | 0.64 | 15.21% | **0.14%** | `EXCELLENT` | **0.08** | **22.00** |
| `R5_Batch2KB` | `xoshiro256++` | u64 | 3.04 | 3.07 | 3.15 | 3.79 | 5.53% | 0.22% | `EXCELLENT` | 0.38 | 4.72 |
| `R5_Batch2KB` | `Philox4x32` | u32 | 7.53 | 7.66 | 7.70 | 8.66 | 2.56% | 0.77% | `EXCELLENT` | 1.91 | 0.96 |
| `R5_Batch2KB` | `Squares64` | u64 | 3.87 | 3.87 | 3.92 | 4.27 | 2.70% | 0.02% | `EXCELLENT` | 0.48 | 3.79 |

## 2. Local Intel Core i3-1115G4 (Tiger Lake, `taskset -c 1`)

Raw logs:
- Archived baselines & buffered `v0.9`: [`raw_cycles_local.txt`](../../experiments/2026-12-24_family-workloads-and-cycles/raw_cycles_local.txt) (desktop `load ~2.5` causes high `RawCV%` outliers; `Med` and `IQRCV%` agree closely with VPS).
- Active register-resident `RA64(v1.0-rc)` & `RA32(v1.0-rc)`: [`raw_output.txt`](../../experiments/2026-12-25_axiomatic-2d-ra32-ra64/raw_output.txt) (measured on the same host with identical `6` warmup + `64` timed `LFENCE+RDTSCP` epochs; archived baselines were not re-measured).

| Regime | Generator | Unit | Min | Med | Max | RawCV% | IQRCV% | Rating (IQR) | C/B | GiB/s |
| --- | --- | --- | ---: | ---: | ---: | ---: | ---: | --- | ---: | ---: |
| `R1_1D_Stream` | **`RA64(v1.0-rc)`** | u64 | 2.40 | **2.41** | 2.45 | 0.43% | **0.02%** | `EXCELLENT` | **0.30** | **9.26** |
| `R1_1D_Stream` | **`RA32(v1.0-rc)`** | u32 | 4.21 | **4.22** | 4.58 | 1.08% | **0.00%** | `EXCELLENT` | **1.05** | **2.64** |
| `R1_1D_Stream` | `RA64-buf(v0.9)` | u64 | 5.75 | 5.79 | 15.33 | 20.14% | 1.84% | `GOOD` | 0.72 | 3.60 |
| `R1_1D_Stream` | `RA32-N256(buf)` | u32 | 9.54 | 9.81 | 21.86 | 23.30% | 0.67% | `EXCELLENT` | 2.45 | 1.06 |
| `R1_1D_Stream` | `RA32x32-vec(C)` | u32 | 2.48 | 2.48 | 11.10 | 40.74% | 0.34% | `EXCELLENT` | 0.62 | 4.22 |
| `R1_1D_Stream` | `RA32-rtl(C)` | u32 | 9.02 | 10.87 | 24.27 | 24.95% | 7.94% | `POOR` | 2.72 | 1.01 |
| `R1_1D_Stream` | `xoshiro256++` | u64 | 3.03 | 3.04 | 14.97 | 45.29% | 1.09% | `GOOD` | 0.38 | 6.79 |
| `R1_1D_Stream` | `SplitMix64` | u64 | 0.98 | 0.99 | 1.13 | 2.64% | 0.05% | `EXCELLENT` | 0.12 | 22.46 |
| `R1_1D_Stream` | `PCG32` | u32 | 3.59 | 3.60 | 19.29 | 50.07% | 0.41% | `EXCELLENT` | 0.90 | 2.85 |
| `R1_1D_Stream` | `Philox4x32` | u32 | 8.08 | 8.23 | 21.07 | 27.77% | 1.93% | `GOOD` | 2.06 | 1.21 |
| `R1_1D_Stream` | `Squares64` | u64 | 3.99 | 4.19 | 5.07 | 7.59% | 3.11% | `FAIR` | 0.52 | 5.17 |
| `R2_2D_K1` | **`RA64(v1.0-rc)`** | u64 | 2.55 | **2.55** | 4.44 | 11.74% | **0.01%** | `EXCELLENT` | **0.32** | **8.41** |
| `R2_2D_K1` | **`RA32(v1.0-rc)`** | u32 | 2.21 | **2.21** | 2.23 | 0.27% | **0.00%** | `EXCELLENT` | **0.55** | **5.04** |
| `R2_2D_K1` | `RA32(AVX2x8)` | u32 | 2.81 | 2.81 | 2.96 | 0.80% | 0.01% | `EXCELLENT` | 0.70 | 3.96 |
| `R2_2D_K1` | `RA64-buf(v0.9 OTF)` | u64 | 2.31 | 2.31 | 2.77 | 3.49% | 1.40% | `GOOD` | 0.29 | 9.45 |
| `R2_2D_K1` | `RA32-buf(OTF)` | u32 | 3.04 | 3.08 | 57.40 | 171.75% | 1.66% | `GOOD` | 0.77 | 2.82 |
| `R2_2D_K1` | `xoshiro256++` | u64 | 3.51 | 3.65 | 3.95 | 3.38% | 2.06% | `GOOD` | 0.46 | 6.13 |
| `R2_2D_K1` | `SplitMix64` | u64 | 1.69 | 1.70 | 2.12 | 5.83% | 4.03% | `FAIR` | 0.21 | 12.59 |
| `R2_2D_K1` | `PCG32` | u32 | 1.36 | 1.37 | 1.66 | 4.03% | 1.50% | `GOOD` | 0.34 | 7.98 |
| `R2_2D_K1` | `Philox4x32` | u32 | 10.10 | 10.22 | 63.26 | 58.03% | 3.25% | `FAIR` | 2.56 | 0.98 |
| `R2_2D_K1` | `Squares64` | u64 | 4.16 | 4.36 | 4.66 | 2.18% | 0.90% | `EXCELLENT` | 0.54 | 5.13 |
| `R3_2D_K4` | **`RA64(v1.0-rc)`** | u64 | 1.53 | **1.54** | 1.59 | 0.53% | **0.06%** | `EXCELLENT` | **0.19** | **14.51** |
| `R3_2D_K4` | **`RA32(v1.0-rc)`** | u32 | 1.67 | **1.67** | 1.76 | 0.69% | **0.01%** | `EXCELLENT` | **0.42** | **6.65** |
| `R3_2D_K4` | **`RA32(AVX2x8)`** | u32 | 1.57 | **1.57** | 1.63 | 0.72% | **0.02%** | `EXCELLENT` | **0.39** | **7.10** |
| `R3_2D_K4` | `RA64-buf(v0.9 lazy)` | u64 | 3.01 | 3.17 | 18.10 | 54.04% | 4.19% | `FAIR` | 0.40 | 6.39 |
| `R3_2D_K4` | `RA32-N256(buf)` | u32 | 1.56 | 1.56 | 2.04 | 4.07% | 0.04% | `EXCELLENT` | 0.39 | 7.08 |
| `R3_2D_K4` | `xoshiro256++` | u64 | 2.15 | 2.15 | 2.29 | 1.19% | 0.03% | `EXCELLENT` | 0.27 | 10.34 |
| `R3_2D_K4` | `PCG32` | u32 | 1.41 | 1.42 | 18.33 | 120.68% | 3.99% | `FAIR` | 0.35 | 6.38 |
| `R3_2D_K4` | `Philox4x32` | u32 | 9.77 | 10.15 | 28.36 | 21.93% | 1.78% | `GOOD` | 2.54 | 1.06 |
| `R3_2D_K4` | `Squares64` | u64 | 3.43 | 3.76 | 29.88 | 75.55% | 4.80% | `FAIR` | 0.47 | 5.16 |
| `R4_2D_K255` | **`RA64(v1.0-rc)`** | u64 | 0.69 | **0.69** | 0.73 | 0.80% | **0.09%** | `EXCELLENT` | **0.09** | **32.22** |
| `R4_2D_K255` | **`RA32(v1.0-rc)`** | u32 | 0.82 | **0.83** | 0.87 | 0.67% | **0.05%** | `EXCELLENT` | **0.21** | **13.49** |
| `R4_2D_K255` | `RA32(AVX2x8)` | u32 | 0.87 | 0.87 | 0.91 | 0.65% | 0.04% | `EXCELLENT` | 0.22 | 12.84 |
| `R4_2D_K255` | `RA64-buf(v0.9)` | u64 | 4.59 | 4.61 | 5.02 | 2.23% | 0.83% | `EXCELLENT` | 0.58 | 4.78 |
| `R4_2D_K255` | `RA32-N256(buf)` | u32 | 4.39 | 4.56 | 6.33 | 12.51% | 7.82% | `POOR` | 1.14 | 2.28 |
| `R4_2D_K255` | `xoshiro256++` | u64 | 1.00 | 1.01 | 2.45 | 17.74% | 0.52% | `EXCELLENT` | 0.13 | 20.97 |
| `R4_2D_K255` | `Philox4x32` | u32 | 8.75 | 8.77 | 27.19 | 25.12% | 0.61% | `EXCELLENT` | 2.19 | 1.22 |
| `R4_2D_K255` | `Squares64` | u64 | 3.98 | 4.08 | 24.36 | 57.17% | 0.53% | `EXCELLENT` | 0.51 | 5.03 |
| `R5_Batch2KB` | **`RA64(v1.0-rc)`** | u64 | 2.36 | **2.37** | 2.42 | 0.44% | **0.03%** | `EXCELLENT` | **0.30** | **9.39** |
| `R5_Batch2KB` | **`RA32(v1.0-rc)`** | u32 | 4.04 | **4.04** | 4.38 | 1.25% | **0.22%** | `EXCELLENT` | **1.01** | **2.75** |
| `R5_Batch2KB` | **`RA32(AVX2x8)`** | u32 | 0.85 | **0.85** | 1.23 | 6.13% | **0.19%** | `EXCELLENT` | **0.21** | **12.92** |
| `R5_Batch2KB` | `RA64-buf(v0.9)` | u64 | 4.47 | 4.48 | 26.38 | 55.70% | 0.84% | `EXCELLENT` | 0.56 | 4.54 |
| `R5_Batch2KB` | `RA32-N256(buf)` | u32 | 6.38 | 6.42 | 16.85 | 21.66% | 0.40% | `EXCELLENT` | 1.61 | 1.67 |
| `R5_Batch2KB` | **`RA32x32-vec(C)`** | u32 | 0.41 | **0.41** | 0.53 | 4.30% | **0.06%** | `EXCELLENT` | **0.10** | **27.13** |
| `R5_Batch2KB` | `xoshiro256++` | u64 | 2.84 | 2.85 | 3.06 | 1.67% | 0.10% | `EXCELLENT` | 0.36 | 7.77 |
| `R5_Batch2KB` | `Philox4x32` | u32 | 8.40 | 8.46 | 20.76 | 24.35% | 0.87% | `EXCELLENT` | 2.12 | 1.22 |
| `R5_Batch2KB` | `Squares64` | u64 | 4.02 | 4.02 | 4.67 | 2.61% | 0.94% | `EXCELLENT` | 0.50 | 5.46 |

### 2.1 Champion-vs-Challenger Extended `K` (`K=8`, `K=1024`, Local i3-1115G4)

| Regime | Generator | Unit | Min | Med | Max | IQRCV% | Rating (IQR) | C/B | GiB/s |
| --- | --- | --- | ---: | ---: | ---: | ---: | --- | ---: | ---: |
| `2D_K8` | **`RA64(v1.0-rc)`** | u64 | 1.18 | **1.18** | 1.23 | **0.02%** | `EXCELLENT` | **0.15** | **18.83** |
| `2D_K8` | **`RA32(v1.0-rc)`** | u32 | 1.37 | **1.37** | 1.48 | **0.04%** | `EXCELLENT` | **0.34** | **8.11** |
| `2D_K8` | **`RA32(AVX2x8)`** | u32 | 1.22 | **1.22** | 1.29 | **0.01%** | `EXCELLENT` | **0.31** | **9.11** |
| `2D_K1024` | **`RA64(v1.0-rc)`** | u64 | 0.62 | **0.63** | 0.71 | **0.06%** | `EXCELLENT` | **0.08** | **35.53** |
| `2D_K1024` | **`RA32(v1.0-rc)`** | u32 | 0.79 | **0.79** | 0.84 | **0.04%** | `EXCELLENT` | **0.20** | **14.16** |
| `2D_K1024` | `RA32(AVX2x8)` | u32 | 0.86 | 0.86 | 0.91 | 0.04% | `EXCELLENT` | 0.21 | 12.95 |

### 2.2 Strict Single-Instruction-Stream 1D Scalar Reference (`-O3 -march=native -fno-tree-vectorize -fno-unroll-loops`, Local i3-1115G4)

Measured on the same pinned Tiger Lake core (`taskset -c 1`, 64 `LFENCE+RDTSCP` epochs, identical loop sink) to eliminate compiler auto-vectorization and loop-unroll artifacts on single-counter generators:

| Generator | Unit | State | Core ISA Primitive | Med (`cyc/unit`) | C/B | GiB/s | Context & Structural Notes |
| --- | :---: | ---: | --- | ---: | ---: | ---: | --- |
| `wyrand` | u64 | `8 B` (`64b`) | `1x 128-bit mulx` | `2.10` | `0.26` | `10.38` | Fastest 1D scalar via `u64 x u64 -> u128`; **64-bit state ceiling** ($\sim 2^{32}$ multi-stream birthday limit; 1D-only) |
| **`RA64(v1.0-rc)`** | **u64** | **`32 B` (`256b`)** | **`0-MUL` ARX** | **`2.41`** | **`0.30`** | **`9.25`** | **Fastest 256-bit-state & fastest `0-MUL` PRNG**; non-linear core + native 2D `(key, addr)` + $O(1)$ Weyl seek |
| `sfc64` | u64 | `32 B` (`256b`) | `0-MUL` ARX | `2.60` | `0.33` | `8.45` | 1D-only chaotic generator (no 2D addressing or seek) |
| `xoshiro256++` | u64 | `32 B` (`256b`) | `0-MUL` $\mathbb{F}_2$-linear | `3.04` | `0.38` | `7.34` | $\mathbb{F}_2$-linear core; 1D-only |
| `xoshiro256**` | u64 | `32 B` (`256b`) | `2x imul64` | `3.17` | `0.40` | `7.01` | $\mathbb{F}_2$-linear core; 1D-only |
| `SplitMix64` | u64 | `8 B` (`64b`) | `2x imul64` | `3.46` | `0.43` | `6.42` | True scalar cost (vs `0.99–1.60c` `-O3` auto-vec illusion); 64-bit bijective state fails `SmokeRand coll64` |
| `PCG32` *(from §2)* | u32 | `16 B` (`64b+inc`) | `1x imul64` | `3.60` | `0.90` | `2.85` | 64-bit LCG state; producing `u64` via 2x calls takes `8.57 cyc/u64` `STRICT` |
| **`RA32(v1.0-rc)`** *(from §2)* | **u32** | **`24 B` (`192b`)** | **`0-MUL` 32b ARX** | **`4.22`** | **`1.05`** | **`2.64`** | Native 32-bit specialist (`2D K=1` `2.21c`, `AVX2x8 Batch2KB` `0.85c` = `12.92 GiB/s`, `WGSL`/shaders, 32-bit MCUs) |

## 3. Multi-Core CPU Parallel Scaling & SMT Contention (OpenMP `1T` / `2T_phys` / `4T_smt`, Local `i3-1115G4` `2C/4T`)

Measured on `Intel Core i3-1115G4` (`2` physical cores, `4` hardware threads; SMT sibling pairs `(0,2)` and `(1,3)`, `L1d 48 KiB/core`, `L2 1.25 MiB/core`, `L3 6 MiB` shared) with explicit `sched_setaffinity` pinning (`1T`: CPU `1`; `2T_phys`: CPUs `{1,0}`; `4T_smt`: CPUs `{1,0,3,2}`), isolated per-mode runs (`15` timed epochs after `5` warmup + `120 ms` active P-state spin, `powersave / balance_performance`, `4.10 GHz` active turbo), and verified KAT + live `1T == 2T_phys == 4T_smt` `BIT-EXACT` parity. Raw log: [`2026-12-26_multicore-cpu-scaling/RESULTS.md`](../../experiments/2026-12-26_multicore-cpu-scaling/RESULTS.md).

### 3.1 Aggregate Chip Throughput (`1T / 2T_phys / 4T_smt` GiB/s & `4T/1T` Scaling)

| Generator | Unit | `M1_STRICT_1D` (Scalar SMT) | `M2_O3_2D_K256` (In-Register 2D) | `M2b_O3_2D_K1` (Stateless OTF) | `M3_O3_DRAM_Write` (`64 MiB` > L3) |
| :--- | :---: | ---: | ---: | ---: | ---: |
| **`RA64(v1.0-rc)`** (`32 B`, `0-MUL`) | u64 | 9.47 / 14.38* / **21.49** (`2.27x`) | 32.25 / 64.41 / **77.58** (`2.41x`) | 8.23 / 15.91 / **15.11*** (`1.84x`) | 9.49 / 12.29 / **10.00** (`1.05x`) |
| `xoshiro256++` (`32 B`, $\mathbb{F}_2$-lin) | u64 | 7.13 / 14.66 / **17.60** (`2.47x`) | 27.00 / 54.44 / **66.51** (`2.46x`) | 4.89 / 11.86 / **11.48** (`2.35x`) | 7.10 / 12.40 / **9.96** (`1.40x`) |
| `wyrand` (`8 B`, 64-bit state, `mulx`) | u64 | 9.06 / 18.31 / **22.02** (`2.43x`) | 4.37* / 17.75 / **21.86** (`5.00x`) | — | 8.02 / 12.30 / **10.03** (`1.25x`) |
| `Squares64` (`16 B`, 5x `imul64`) | u64 | 4.02 / 9.22 / **9.61** (`2.39x`) | 4.21 / 11.09 / **12.18** (`2.90x`) | 3.44 / 9.79 / **11.16** (`3.25x`) | 4.23 / 10.99 / **10.72** (`2.54x`) |
| **`RA32(v1.0-rc)`** (`24 B`, `0-MUL`) | u32 | 2.61 / 5.28 / **5.66** (`2.17x`) | 16.46 / 33.80 / **37.51** (`2.28x`) | 4.85 / 11.52 / **12.62** (`2.60x`) | 2.50 / 5.09 / **5.37** (`2.15x`) |
| **`RA32(AVX2x8)`** (`0-MUL` 8-lane) | u32 | — | 12.16 / 25.65 / **26.39** (`2.17x`) | 3.89 / 8.05 / **9.61** (`2.47x`) | 8.60 / 12.07 / **14.70** (`1.71x`) |
| `RA32x32-vec(C)` (`32`-lane `0-MUL/0-ROT`) | u32 | — | 24.38 / 50.03 / **55.42** (`2.27x`) | — | 6.66 / 12.09 / **9.84** (`1.48x`) |
| `Philox4x32-7` (SC11 7-round CBRNG) | u32 | 2.21 / 4.72 / **5.07** (`2.29x`) | 6.02 / 11.25 / **9.21*** (`1.53x`) | 1.40 / 3.53 / **4.34** (`3.11x`) | 5.10 / 11.63 / **9.93** (`1.95x`) |
| `Philox4x32-10` (10-round CBRNG) | u32 | 1.39 / 2.95 / **3.34** (`2.40x`) | 3.48 / 7.86 / **8.77** (`2.52x`) | 0.96 / 2.07 / **2.77** (`2.89x`) | 3.33 / 7.34 / **9.79** (`2.94x`) |

*\*Single-cell laptop desktop/HWP blips recorded verbatim (`RA64 M1 2T_phys` IQR `24.4%`; `wyrand M2 1T` IQR `8.1%`; `RA64 M2b 4T_smt` thermal step-down `3.26 GHz` vs `17.63 GiB/s` at `4.10 GHz`; `Philox4x32-7 M2 4T_smt` IQR `25.8%` vs `16.62 GiB/s` steady).*

### 3.2 Live Multi-Thread OpenMP Work-Stealing (`M4A`) & Asian Option GBM (`M4B`)

| Generator | `M4A` Dynamic Trees (`1T / 2T / 4T` ms) | `1T == 2T == 4T` Checksum | `M4B` Asian GBM 200k (`1T / 2T / 4T` ms) | Price & Per-Path Parity |
| :--- | ---: | :---: | ---: | :---: |
| **`RA64(v1.0-rc)`** | 9.75 / 4.90 / **3.35** (`2.91x`) | `0x72e4e3bc0f37e7f5` (`BIT-EXACT`) | 79.66 / 33.53 / **25.92** (`3.07x`) | `6.03942` (`BIT-EXACT`) |
| **`RA32(v1.0-rc)`** | 18.88 / 8.96 / **6.91** (`2.73x`) | `0x5a7966e57600e00a` (`BIT-EXACT`) | 89.31 / 38.38 / **30.08** (`2.97x`) | `6.05220` (`BIT-EXACT`) |
| `xoshiro256++` | 16.95 / 8.25 / **5.85** (`2.90x`) | `0x43b0e5c1b53e1d9d` (`BIT-EXACT`) | 83.44 / 36.02 / **31.78** (`2.63x`) | `6.04363` (`BIT-EXACT`) |
| `Squares64` | 15.95 / 7.55 / **5.01** (`3.19x`) | `0xa6e46b7c7f768542` (`BIT-EXACT`) | 100.53 / 49.81 / **36.45** (`2.76x`) | `6.08577` (`BIT-EXACT`) |
| `Philox4x32-7` | 21.02 / 11.64 / **7.29** (`2.88x`) | `0x440a517a071dec11` (`BIT-EXACT`) | 111.73 / 55.74 / **38.76** (`2.88x`) | `6.04544` (`BIT-EXACT`) |
| `Philox4x32-10` | 27.38 / 12.80 / **9.43** (`2.90x`) | `0x44520efc3f0ef83a` (`BIT-EXACT`) | 115.08 / 58.12 / **41.80** (`2.75x`) | `6.05225` (`BIT-EXACT`) |

## 4. GPU CUDA Parallel Scaling & Memory-Wall Regimes (`NVIDIA Tesla T4` `sm_75`, `40` SMs, `CUDA 13.0`)

Measured on Google Colab `NVIDIA Tesla T4` (`sm_75`, Turing, `40` SMs, `14.563 GiB` GDDR6, max SM `1.59 GHz`, theoretical VRAM `320.06 GB/s`; `nvcc V13.0.88`, grid `1,280 x 256 = 327,680` threads, median of `7` timed reps). Gate: `HOST_CHECK_PASS` + `ALL_GPU_CHECKS_PASS` (`BIT-EXACT` Host==GPU parity across `4,096` coords; `0.0 ULP` `GPU <<<1,1>>> == GPU <<<16,256>>>` invariance on `G4`; **`0` register spills across all `98` compiled kernels**). Separate `curand_init` overhead excluded from steady-state `G2a`: `Philox=3.359 ms`, `XORWOW=5.112 ms`. Raw archive: [`2026-12-26_gpu-gen4-colab/RESULTS.md`](../../experiments/2026-12-26_gpu-gen4-colab/RESULTS.md).

### 4.1 Single-Thread Latency (`G1`), In-Register Stream SoL (`G2a`), Salmon 2D Burst (`G2b`), & `256 MiB` GDDR6 Write Wall (`G3b`)

| Generator | State & Contract | `ptxas` Regs (`G2a/G2b`) | `G1` 1T `clk/B` (`MB/s`) | `G2a` SoL `GB/s` (`GiB/s`) | `G2b` 2D `GB/s` (`GiB/s`) | `G3b` VRAM `GB/s` (`% Peak`) |
| :--- | :--- | :---: | ---: | ---: | ---: | ---: |
| **`RA32x32-vec`** | 12 B/lane (`0-MUL/0-ROT`, 2D) | `32/35` | 6.55 (`241.6`) | **1,945.40** (`1,811.8`) | **1,800.23** (`1,676.6`) | 229.39 (`99.8%`) |
| **`RA64_v1rc`** | 32 B (`0-MUL` 64b ARX, 2D) | `60/30` | 4.28 (`368.2`) | **1,837.07** (`1,710.9`) | **1,743.02** (`1,623.3`) | 227.56 (`99.0%`) |
| **`RA4x32` (`v1.0.0-rc` frozen, Stage-2C)** | 24 B (`4x32b`, 100% `0-MUL/0-u64`, 2D) | `0` spills | **4.48** (`351.9`) | 1,503.05 (`1,399.8`) | 1,392.61 (`1,297.0`) | 230.25 (`101.0%`) |
| `RA4x32_V2` *(Turing `SHF` ablation)* | 24 B (`4x32b`, `SHL+ADD` step, 2D) | `0` spills | 5.01 (`311.5`) | 1,368.99 (`1,275.0`) | 1,289.03 (`1,200.5`) | 229.55 (`100.7%`) |
| **`RA32_v1rc`** | 24 B (`0-MUL` 32b ARX, 2D) | `36/35` | 6.30 (`250.4`) | 977.44 (`910.3`) | 969.56 (`903.0`) | 226.91 (`98.7%`) |
| `Philox4x32_7` | 24 B (SC11 7R CBRNG, 2D) | `54/48` | 4.90 (`322.4`) | 1,702.82 (`1,585.9`) | 1,675.53 (`1,560.5`) | 228.43 (`99.4%`) |
| `Philox4x32_10` | 24 B (R123 10R CBRNG, 2D) | `43/43` | 7.56 (`209.1`) | 1,187.76 (`1,106.2`) | 1,197.75 (`1,115.5`) | 228.28 (`99.3%`) |
| `cuRAND_Philox4x32` | 64 B state (cuRAND 10R, 2D) | `38/46` | 7.27 (`217.4`) | 746.21 (`695.0`) | 1,061.60 (`988.7`) | 204.43 (`88.9%`) |
| `Threefry4x32_20` | 32 B (R123 20R ARX, 2D) | `22/25` | 16.08 (`98.6`) | 469.53 (`437.3`) | 459.17 (`427.6`) | 227.55 (`99.0%`) |
| `Squares64` | 16 B (5R, 5x 64b MUL, 2D) | `48/46` | 8.58 (`184.5`) | 822.09 (`765.6`) | 780.12 (`726.6`) | 228.83 (`99.6%`) |
| `xoshiro128pp` | 16 B ($\mathbb{F}_2$-lin; 1D seeded 2D) | `19/22` | 3.68 (`428.0`) | 1,712.83 (`1,595.2`) | 1,553.02 (`1,446.4`) | 229.52 (`99.9%`) |
| `xoshiro256pp` | 32 B ($\mathbb{F}_2$-lin; 1D seeded 2D) | `32/30` | 4.24 (`371.5`) | 1,463.97 (`1,363.4`) | 1,297.25 (`1,208.2`) | 230.70 (`100.4%`) |
| `cuRAND_XORWOW` | 48 B ($\mathbb{F}_2$-lin, fails BigCrush; 1D) | `29/—` | 3.96 (`397.2`) | **2,052.27** (`1,911.3`) | — *(1D only)* | 199.79 (`86.9%`) |
| `VRAM_PeakWrite_Ref` | Pure `uint4` GDDR6 ceiling | `—/—` | — | — | — | **229.85** (`100.0%`) |

### 4.2 Short 2D Coordinate Bursts (`G3a`: `16.78M` Coords, `K=1, 4, 8`) & Asian Option GBM (`G4`: `0.0 ULP` `1T == Grid`)

| Generator | `G3a K=1` `GCoords/s` (`eff GB/s`) | `G3a K=4` `GCoords/s` (`eff GB/s`) | `G3a K=8` `GCoords/s` (`eff GB/s`) | `G4 FP32` `1M` (`MPaths/s` / `ms`) | `G4 FP64` `256k` (`MPaths/s` / `ms`) |
| :--- | ---: | ---: | ---: | ---: | ---: |
| **`RA32x32-vec`** | 55.17 (`220.7`) | 42.84 (`685.5`) | **31.67** (`1,013.5`) | **3,908.4** (`0.268`) | — |
| **`RA64_v1rc`** | **55.97** (`223.9`) | 34.79 (`556.7`) | 27.00 (`863.9`) | 3,303.2 (`0.317`) | 108.3 (`2.421`) |
| **`RA4x32` (`v1.0.0-rc` frozen, Stage-2C)** | 37.29 (`149.2`) | 30.17 (`482.8`) | 21.53 (`689.0`) | **4,412.0** (`0.238`) | **112.1** (`2.339`) |
| `RA4x32_V2` *(Turing `SHF` ablation)* | 40.65 (`162.6`) | 38.95 (`623.2`) | 27.48 (`879.5`) | 4,196.7 (`0.250`) | 111.9 (`2.342`) |
| **`RA32_v1rc`** | 55.18 (`220.7`) | 35.02 (`560.4`) | 23.05 (`737.6`) | 3,615.2 (`0.290`) | 105.0 (`2.497`) |
| `Philox4x32_7` | 54.21 (`216.8`) | **54.08** (`865.3`) | **44.22** (`1,415.1`) | 4,091.4 (`0.256`) | 110.3 (`2.376`) |
| `Philox4x32_10` | 54.07 (`216.3`) | 49.72 (`795.5`) | 27.96 (`894.6`) | 3,812.4 (`0.275`) | 111.4 (`2.353`) |
| `cuRAND_Philox4x32` | 50.85 (`203.4`) | 47.72 (`763.5`) | 30.50 (`976.1`) | 4,131.6 (`0.254`) | 111.5 (`2.351`) |
| `Squares64` | 54.61 (`218.4`) | 42.97 (`687.5`) | 25.97 (`831.0`) | 3,205.0 (`0.327`) | 111.3 (`2.355`) |
| `xoshiro128pp` | 54.97 (`219.9`) | 36.19 (`579.1`) | 27.11 (`867.6`) | 4,129.0 (`0.254`) | — |
| `Threefry4x32_20` | 22.53 (`90.1`) | 20.23 (`323.7`) | 12.01 (`384.3`) | 3,464.9 (`0.303`) | — |

## 5. Scope Notes

- Because `RA64(v1.0-rc)` (`32 B`, `0-MUL` core) and `RA32(v1.0-rc)` (`24 B`, `0-MUL` core) have `0` array `M[]` and `0` hot-loop branches, GCC `-O3 -march=native` auto-vectorizes independent `2D` trajectories (`R3_2D_K4`, `2D_K8`, `R4_2D_K255`, `2D_K1024`) identically to `xoshiro256++`, pushing `RA64(v1.0-rc)` to `0.69 cyc/u64` (`32.22 GiB/s`) at `K=255` and `0.63 cyc/u64` (`35.53 GiB/s`) at `K=1024`.
- In `R5_Batch2KB`, `RA32(AVX2x8)` (`ra32_x8_next_u32`, `0-MUL`) delivers `0.85 cyc/u32` (`12.92 GiB/s`), while GCC auto-vectorizes `ra_sfpu_row_step`'s 32-lane loop directly to `22.0–27.1 GiB/s`.
- Direct Champion-vs-Challenger comparison against closed-loop `RA64-buf(v0.9.1-rc)` (`legacy/ra64_v3_buffered`) shows `RA64(v1.0-rc)` faster at every regime (`1D`: `2.41` vs `6.34`, `K=1`: `2.55` vs `3.51`, `K=4`: `1.54` vs `3.56`, `K=8`: `1.18` vs `8.44`, `K=255`: `0.69` vs `7.19`, `K=1024`: `0.63` vs `7.43` cyc/u64).
- **Stage-2C `RA4x32` Tesla T4 Ablation (`sm_75`, CUDA 13.0, same-run baseline `Philox-10`: `G2a=1,223.2`, `G2b=1,233.2`, `G4 FP32=4,156.8`; `cuRAND_Philox`: `G4=4,437.1`, `curand_init=4.522 ms`; `Philox-7`: `G4=4,196.7`):** Frozen `RA4x32` (`portable 4x32-bit 0-MUL 0-u64`) beats `RA4x32_V2` across CPU all-`K` and GPU `G1` (`4.48` vs `5.01 c/B`), `G2a` (`1,503.0` vs `1,369.0`), `G2b` (`1,392.6` vs `1,289.0`), and real workload `G4 FP32` (`4,412.0` vs `4,196.7 MPaths/s`). `RA4x32_V2` (`SHF=15` vs `23` in `K4_COORD` SASS) leads `RA4x32` specifically on Turing short-burst `G3a` (`38.95` vs `30.17 GCoords/s` at `K=4`) because Turing `sm_75` executes `SHF` at quarter rate; `RA4x32_V2` is archived as a compiler/microarchitecture ablation.
