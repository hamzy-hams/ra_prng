# Cross-Machine `LFENCE+RDTSCP` Cycle-Timing Stability (`v3` Family, `2026-12-24`)

Measured with [`experiments/2026-12-24_family-workloads-and-cycles/bench_family_suite.c`](../../experiments/2026-12-24_family-workloads-and-cycles/bench_family_suite.c) (`gcc -std=gnu17 -O3 -march=native -Wall -Wextra -Werror`, 6 warm-up + 64 timed epochs pinned via `taskset -c 1`). Both **untrimmed `RawCV%`** (`sorted[0..63]`, exposing OS timer/preemption spikes) and **interquartile `IQRCV%`** (`sorted[16..47]`, intrinsic pipeline jitter) are reported. Cross-machine `KAT_CHECK: PASS` verified on both hosts.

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

Raw log: [`raw_cycles_local.txt`](../../experiments/2026-12-24_family-workloads-and-cycles/raw_cycles_local.txt) (active desktop environment `load ~2.5` causes high `RawCV%` outliers; `Med` and `IQRCV%` agree closely with VPS).

| Regime | Generator | Unit | Min | Med | Max | RawCV% | IQRCV% | Rating (IQR) | C/B | GiB/s |
| --- | --- | --- | ---: | ---: | ---: | ---: | ---: | --- | ---: | ---: |
| `R1_1D_Stream` | `RA64` | u64 | 5.75 | 5.79 | 15.33 | 20.14% | 1.84% | `GOOD` | 0.72 | 3.60 |
| `R1_1D_Stream` | `RA32-N256` | u32 | 9.54 | 9.81 | 21.86 | 23.30% | 0.67% | `EXCELLENT` | 2.45 | 1.06 |
| `R1_1D_Stream` | `RA-SFPU(C)` | u32 | 2.48 | 2.48 | 11.10 | 40.74% | 0.34% | `EXCELLENT` | 0.62 | 4.22 |
| `R1_1D_Stream` | `RA-RTL(C)` | u32 | 9.02 | 10.87 | 24.27 | 24.95% | 7.94% | `POOR` | 2.72 | 1.01 |
| `R1_1D_Stream` | `xoshiro256++` | u64 | 3.03 | 3.04 | 14.97 | 45.29% | 1.09% | `GOOD` | 0.38 | 6.79 |
| `R1_1D_Stream` | `SplitMix64` | u64 | 0.98 | 0.99 | 1.13 | 2.64% | 0.05% | `EXCELLENT` | 0.12 | 22.46 |
| `R2_2D_K1` | **`RA64(OTF)`** | u64 | 2.31 | **2.31** | 2.77 | 3.49% | **1.40%** | `GOOD` | **0.29** | **9.45** |
| `R2_2D_K1` | **`RA32(OTF)`** | u32 | 3.04 | **3.08** | 57.40 | 171.75% | **1.66%** | `GOOD` | **0.77** | 2.82 |
| `R2_2D_K1` | `xoshiro256++` | u64 | 3.51 | 3.65 | 3.95 | 3.38% | 2.06% | `GOOD` | 0.46 | 6.13 |
| `R2_2D_K1` | `Philox4x32` | u32 | 10.10 | 10.22 | 63.26 | 58.03% | 3.25% | `FAIR` | 2.56 | 0.98 |
| `R2_2D_K1` | `Squares64` | u64 | 4.16 | 4.36 | 4.66 | 2.18% | 0.90% | `EXCELLENT` | 0.54 | 5.13 |
| `R3_2D_K4` | **`RA64(lazy)`** | u64 | 3.01 | **3.17** | 18.10 | 54.04% | 4.19% | `FAIR` | **0.40** | **6.39** |
| `R3_2D_K4` | **`RA32-N256`** | u32 | 1.56 | **1.56** | 2.04 | 4.07% | **0.04%** | `EXCELLENT` | **0.39** | **7.08** |
| `R3_2D_K4` | `xoshiro256++` | u64 | 2.15 | 2.15 | 2.29 | 1.19% | 0.03% | `EXCELLENT` | 0.27 | 10.34 |
| `R3_2D_K4` | `Philox4x32` | u32 | 9.77 | 10.15 | 28.36 | 21.93% | 1.78% | `GOOD` | 2.54 | 1.06 |
| `R4_2D_K255` | `RA64` | u64 | 4.59 | 4.61 | 5.02 | 2.23% | 0.83% | `EXCELLENT` | 0.58 | 4.78 |
| `R4_2D_K255` | `RA32-N256` | u32 | 4.39 | 4.56 | 6.33 | 12.51% | 7.82% | `POOR` | 1.14 | 2.28 |
| `R4_2D_K255` | `xoshiro256++` | u64 | 1.00 | 1.01 | 2.45 | 17.74% | 0.52% | `EXCELLENT` | 0.13 | 20.97 |
| `R5_Batch2KB` | `RA64` | u64 | 4.47 | 4.48 | 26.38 | 55.70% | 0.84% | `EXCELLENT` | 0.56 | 4.54 |
| `R5_Batch2KB` | `RA32-N256` | u32 | 6.38 | 6.42 | 16.85 | 21.66% | 0.40% | `EXCELLENT` | 1.61 | 1.67 |
| `R5_Batch2KB` | **`RA-SFPU(C)`** | u32 | 0.41 | **0.41** | 0.53 | 4.30% | **0.06%** | `EXCELLENT` | **0.10** | **27.13** |
| `R5_Batch2KB` | `xoshiro256++` | u64 | 2.84 | 2.85 | 3.06 | 1.67% | 0.10% | `EXCELLENT` | 0.36 | 7.77 |
| `R5_Batch2KB` | `Philox4x32` | u32 | 8.40 | 8.46 | 20.76 | 24.35% | 0.87% | `EXCELLENT` | 2.12 | 1.22 |
| `R5_Batch2KB` | `Squares64` | u64 | 4.02 | 4.02 | 4.67 | 2.61% | 0.94% | `EXCELLENT` | 0.50 | 5.46 |

## 3. Scope Notes

- Standalone C99 headers in `family/` are portable scalar references (`RA32` AVX2 `x8` throughput `~17.8 GiB/s` is measured separately in `experiments/2026-12-22_stage-b-k-pareto/`).
- In `R5_Batch2KB`, GCC `-O3 -march=native` auto-vectorizes `ra_sfpu_row_step`'s 32-lane loop directly to `22.0–27.1 GiB/s` with zero intrinsics.
- In `R4_2D_K255`, GCC auto-vectorizes independent `xoshiro256++` trajectories across the outer loop (`0.65–1.01` cyc/u64).
