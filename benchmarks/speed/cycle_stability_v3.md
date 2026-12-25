# Cross-Machine `LFENCE+RDTSCP` Cycle-Timing Stability (`v3` Family, `2026-12-24..25`)

> **Benchmark Reading Guide & Compiler Profile Notes**
> - **Word-width normalization:** `RA64`, `xoshiro256++`, `xoshiro256**`, `sfc64`, `wyrand`, `SplitMix64`, and `Squares64` report **`cyc/u64`** (`8 B`/word), whereas `RA32`, `PCG32`, `Philox4x32`, `RA-SFPU`, and `RA-RTL` report **`cyc/u32`** (`4 B`/word). Always compare equal widths or normalize via **`C/B` (cycles/byte)** and **`GiB/s`**. On 64-bit CPUs, `ra64_next_u32()` delivers `~1.20 cyc/u32` (`0.30 C/B`), while `RA32(v1.0-rc)` (`24 B`, `0-MUL`) targets native 32-bit domains (`WGSL`/shaders without `u64`, AVX2 `epi32`, 32-bit MCUs, and short-`K` 2D OTF).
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
| `R1_1D_Stream` | `RA-SFPU(C)` | u32 | 3.48 | 3.51 | 3.61 | 4.15 | 4.95% | 2.14% | `GOOD` | 0.88 | 2.06 |
| `R1_1D_Stream` | `RA-RTL(C)` | u32 | 7.57 | 7.81 | 7.84 | 8.78 | 3.41% | 1.09% | `GOOD` | 1.95 | 0.95 |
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
| `R5_Batch2KB` | **`RA-SFPU(C)`** | u32 | 0.32 | **0.32** | 0.34 | 0.64 | 15.21% | **0.14%** | `EXCELLENT` | **0.08** | **22.00** |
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
| `R1_1D_Stream` | `RA-SFPU(C)` | u32 | 2.48 | 2.48 | 11.10 | 40.74% | 0.34% | `EXCELLENT` | 0.62 | 4.22 |
| `R1_1D_Stream` | `RA-RTL(C)` | u32 | 9.02 | 10.87 | 24.27 | 24.95% | 7.94% | `POOR` | 2.72 | 1.01 |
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
| `R5_Batch2KB` | **`RA-SFPU(C)`** | u32 | 0.41 | **0.41** | 0.53 | 4.30% | **0.06%** | `EXCELLENT` | **0.10** | **27.13** |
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

## 3. Scope Notes

- Because `RA64(v1.0-rc)` (`32 B`, `0-MUL` core) and `RA32(v1.0-rc)` (`24 B`, `0-MUL` core) have `0` array `M[]` and `0` hot-loop branches, GCC `-O3 -march=native` auto-vectorizes independent `2D` trajectories (`R3_2D_K4`, `2D_K8`, `R4_2D_K255`, `2D_K1024`) identically to `xoshiro256++`, pushing `RA64(v1.0-rc)` to `0.69 cyc/u64` (`32.22 GiB/s`) at `K=255` and `0.63 cyc/u64` (`35.53 GiB/s`) at `K=1024`.
- In `R5_Batch2KB`, `RA32(AVX2x8)` (`ra32_x8_next_u32`, `0-MUL`) delivers `0.85 cyc/u32` (`12.92 GiB/s`), while GCC auto-vectorizes `ra_sfpu_row_step`'s 32-lane loop directly to `22.0–27.1 GiB/s`.
- Direct Champion-vs-Challenger comparison against closed-loop `RA64-buf(v0.9.1-rc)` (`legacy/ra64_v3_buffered`) shows `RA64(v1.0-rc)` faster at every regime (`1D`: `2.41` vs `6.34`, `K=1`: `2.55` vs `3.51`, `K=4`: `1.54` vs `3.56`, `K=8`: `1.18` vs `8.44`, `K=255`: `0.69` vs `7.19`, `K=1024`: `0.63` vs `7.43` cyc/u64).
