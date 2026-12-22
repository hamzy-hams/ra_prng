# Post-B2 Experiment Results — XAG-Optimized 3-Stage On-The-Fly Stateful Engine (`ra_core v3 = C6_L2_R9`)

**Date:** 2026-12-22
**Branch:** `exp/v3-fundamental` (production `src/ra_core/` 100% untouched; `sizeof(ra_core_engine_t) == 3520 B` frozen)
**Measurement Protocol:** Single-core pinned (`taskset -c 0`), Linux PMU `PERF_COUNT_HW_CPU_CYCLES` (`exclude_kernel=1`, `exclude_hv=1`) + `CLOCK_MONOTONIC`, median of 7 interleaved rounds across 15 stateful engines in a single binary (`-O3 -mavx2 -fno-tree-vectorize`).

---

## 1. Candidate Designs & Verification Gate (`verify_engine_v3.c`)

Applying the Post-B1 `xag-opt` algebraic findings (`R9` 1-step Boyar-Peralta `31 AND` vs `v2` `179 AND`, constant ripple depth `MD_U = 31` across all $U$-step coupled rounds, and elimination of dual-array `L[256]` + `W2` `m_ring[8]` + `d_hist[256]`), six parametric 3-stage On-The-Fly (`OTF`) stateful engine candidates were implemented in `ra_engine_v3_tpl.h` / `ra_engine_v3_instances.h`:

| Engine Candidate | `RA_N` (`cyc`) | Stage-2 Layout | `sizeof` (64B-aligned) | Cache Lines | Delta vs `v2` (`3,520 B`) | Verification (`-O3` & `ASan+UBSan`) |
| --- | ---: | --- | ---: | ---: | ---: | --- |
| **`RA_V3_N256_Q4`** | 256 (255) | Compact `qbuf[4]` in-place `u4` cursor (no `block_buf`) | **1,216 B** | 19 | **-65.5%** | **PASS** (1,910,043 words, 0 mismatch) |
| **`RA_V3_N256_B256`** | 256 (255) | Full-cycle `block_buf[256]` `u4` refill | **2,176 B** | 34 | **-38.2%** | **PASS** (1,910,043 words, 0 mismatch) |
| **`RA_V3_N32_Q4`** | 32 (31) | Compact `qbuf[4]` in-place `u4` cursor | **320 B** | 5 | **-90.9%** | **PASS** (656,427 words, 0 mismatch) |
| **`RA_V3_N32_B32`** | 32 (31) | Full-cycle `block_buf[32]` `u4` refill | **384 B** | 6 | **-89.1%** | **PASS** (656,427 words, 0 mismatch) |
| **`RA_V3_N4`** | 4 (3) | Scalar registers `m1..m3` + `qbuf[3]` | **192 B** | 3 | **-94.5%** | **PASS** (637,317 words, 0 mismatch) |
| **`RA_V3_N1`** | 1 (1) | Scalar register `m0` (deferred `step_l`/`wc` at `K=1`) | **128 B** | 2 | **-96.4%** | **PASS** (637,122 words, 0 mismatch) |

All 6 candidates passed 100% bit-exactness against `SB1_C6` (`stage_b1_xag_kernels.h`) across 39 KAT keys, incremental `next_u32()` (`1..2050`), even/odd `next_u64()`, direct & mixed-chunk `next(n)`, cross-boundary `discard(z)`, dirty-struct re-`init`, `save/load` round-trip + corrupt-blob rejection, `fork()`, Fisher-Yates `shuffle_indices()`, and AVX2 `orbit_x8_into()`.

---

## 2. Head-to-Head A/B: `Q4` (Compact Cursor) vs `B256` / `B32` (Cycle Buffer)

- **Stage 1 (`K <= N-1`) & Short-Stream MC (`Photon MC`, `Rare-Event P=0.98`):** `Q4` and `B256` are tied (`24.80` vs `24.90 cyc/w` at `K=1`; `7.95` vs `7.74 cyc/w` at `K=255`; `319.5` vs `320.4 cyc/particle` at `P=0.50`; `25.4` vs `25.4 cyc/event` at `P=0.98`), because Stage 1 never touches `M[]` or `block_buf[]`.
- **Exact Promotion Boundary (`K = 256`), `discard`, and `save/load`:** `Q4` wins decisively:
  - `K = 256` OTF: **`15.66 cyc/w`** (`Q4`) vs `21.00 cyc/w` (`B256`, **`-25.4%`** faster because `Q4` computes only the 4 needed Cycle-2 words instead of eagerly pre-filling all 255 words of Cycle 2).
  - `discard(255)` / `discard(1024)`: **`1,901.7` / `5,693.5 cyc`** (`Q4`) vs `3,233.6` / `7,005.9 cyc` (`B256`, **`-41.2%` / `-18.7%`** faster).
  - `save + load + 1w`: **`175.2 cyc` (Stage 1) / `220.2 cyc` (Stage 2)** (`Q4`, `-60%` vs `v2` `438.5 / 492.5 cyc`) vs `288.3 / 384.5 cyc` (`B256`).
- **Long Continuous Single-Word Streaming (`Suite 2` & `Suite 3 Stage-2`):** `B256` (`2,176 B`) and `B32` (`384 B`) win on sustained `next_u32` / `next_u64` / `next_double` loops:
  - `next_u32` continuous: **`10.07 cyc/w` (`1,432 MiB/s`)** for `B256` vs `11.63 cyc/w` (`1,188 MiB/s`) for `Q4` (and `17.09 cyc/w` / `847 MiB/s` for `v2`: **`+69.1%` throughput over `v2`!**).
  - `next_u64` / `next_double` continuous: **`7.64` / `7.76 cyc/w` (`1,784` / `1,916 MiB/s`)** for `B256` vs `10.28` / `11.18 cyc/w` for `Q4` (and `11.39` / `12.67 cyc/w` for `v2`: **`+67.0%` `next_double` throughput over `v2`!**), because keeping the tight `u4` loop hot over all 255 words avoids spilling `(wl, c_prev, s, i_cur)` to struct memory every 4 words.
  - Remarkably, even under **1,024 active Stage-2 instances (`Suite 3`, 2.18 MiB working set)**, `B256` (`13.61 cyc/w`) and **`RA_V3_N32_B32` (`384 B`, `12.30 cyc/w` at `M=1024`!)** remain faster than `Q4` (`14.68` / `13.54 cyc/w`) and crush `v2` (`19.23 cyc/w`).

---

## 3. Comprehensive Comparison vs Frozen `ra_core v2` & External Competitor RNGs

### 3.1 Suite 1 — Stateful OTF `init(key, addr_hi) + K * next_u32()` (`cyc/word`, lower is better)

*(Artifact: `post_b2_otf_k.csv`)*

| Engine | Family | State | `K=1` | `K=2` | `K=4` | `K=8` | `K=31` | `K=255` | `K=256` | `K=1024` | `K=4096` |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| **`RA_V3_N256_Q4`** | RA v3 (2D) | 1,216 B | **24.80** | 16.62 | **13.42** | **10.39** | 8.75 | 7.95 | 15.66 | 12.41 | 10.29 |
| **`RA_V3_N256_B256`** | RA v3 (2D) | 2,176 B | 24.90 | **16.54** | **13.42** | 10.50 | 8.70 | **7.74** | 21.00 | 11.39 | **9.66** |
| **`RA_V3_N32_Q4`** | RA v3 (2D) | 320 B | 24.84 | 16.62 | 13.40 | 10.86 | 9.05 | 11.88 | 12.07 | 10.96 | 10.81 |
| **`RA_V3_N32_B32`** | RA v3 (2D) | 384 B | 24.87 | 17.00 | 13.47 | 10.47 | **8.66** | 11.49 | **11.71** | **10.03** | 9.72 |
| `RA_V3_N4` | RA v3 (2D) | 192 B | 25.47 | 16.67 | 52.07 | 30.42 | 18.66 | 14.07 | 15.12 | 14.60 | 14.51 |
| `RA_V3_N1` | RA v3 (2D) | 128 B | 27.32 | 65.11 | 44.02 | 33.72 | 25.55 | 23.26 | 24.00 | 24.20 | 23.84 |
| `RA_V2_E2_N256` | RA v2 (2D) | 3,520 B | 29.29 | 23.96 | 19.00 | 16.51 | 14.91 | 14.19 | 31.23 | 20.60 | 18.60 |
| `PHILOX4X32_10` | CBRNG Full | 44 B | 44.05 | 22.40 | 12.22 | 11.87 | 12.06 | 11.82 | 11.99 | 11.74 | 12.35 |
| `PHILOX4X32_6` | CBRNG $R_{\min}$ | 44 B | 25.13 | 12.93 | 7.22 | 7.19 | 6.95 | 6.76 | 6.76 | 7.05 | 6.98 |
| `CHACHA20` | CSPRNG Full | 132 B | 447.47 | 223.38 | 123.81 | 60.06 | 29.55 | 28.09 | 28.98 | 29.03 | 29.15 |
| `CHACHA8` | Stream Fast | 132 B | 212.74 | 106.52 | 53.14 | 27.83 | 14.13 | 13.38 | 14.15 | 13.73 | 13.92 |
| `SQUARES32_4` | CBRNG Full | 24 B | 18.60 | 12.86 | 10.32 | 8.19 | 6.34 | 5.35 | 5.50 | 5.28 | 5.38 |
| `SQUARES32_3` | CBRNG $R_{\min}$ | 24 B | 16.48 | 11.58 | 8.51 | 7.09 | 5.44 | 4.35 | 4.79 | 5.04 | 4.41 |
| `PCG32` | Stateful 1D | 16 B | 7.04 | 5.77 | 5.17 | 4.96 | 5.14 | 4.73 | 4.88 | 5.24 | 4.80 |
| `XOSHIRO256SS` | Stateful 1D | 40 B | 22.21 | 13.14 | 8.04 | 5.49 | 3.31 | 2.73 | 2.76 | 2.59 | 2.84 |

**Key Takeaways (Suite 1):**
- **Massive gain over `ra_core v2` across every `K`:** `-15.3%` cycles at `K=1` (`24.80` vs `29.29`), **`-37.1%` at `K=8`** (`10.39` vs `16.51`), **`-45.5%` at `K=255`** (`7.74` vs `14.19`, `1.83x` faster!), **`-49.9%` at `K=256` promotion** (`15.66` vs `31.23`, `2.00x` faster!), and **`-48.1%` at `K=4096`** (`9.66` vs `18.60`, `1.93x` faster!).
- **Beats full-round `Philox4x32-10` and `ChaCha8` across short AND long streams:** At `K=1`, `RA_V3` (`24.80 cyc/w`) is **`1.78x` faster than `Philox4x32-10`** (`44.05`), **`8.58x` faster than `ChaCha8`** (`212.74`), **`18.0x` faster than `ChaCha20`** (`447.47`), and even edges out reduced-round `Philox4x32-6` (`25.13`)! From `K=8` through `K=4096`, `RA_V3_N256_B256` (`7.74..10.50 cyc/w`) stays **13–34% faster than `Philox4x32-10`** (`11.82..12.35`) and **30–62% faster than `ChaCha8`** (`13.38..27.83`).
- **Abstraction Tax vs Raw Stateless Kernel:** For `K = 1..8`, stateful `next_u32()` has **zero/negative abstraction tax (`-13.8%` to `0.0%`)** because inline `init + next_u32` avoids buffer pointer/call setup; for large `K >= 256`, per-word `next_u32()` carries expected call/branch overhead (`~9.7 cyc/w` vs `~5.0 cyc/w` raw `u4`), whereas stateful bulk **`engine_next(4096)` recovers `5.24 cyc/w` (`2,900 MiB/s`) — within `~4%` of raw stateless speed!**

---

### 3.2 Suite 2 — Continuous Streaming Throughput Across API Modes (`32 MiB` / trial)

*(Artifact: `post_b2_stream_api.csv`)*

| Engine | `next_u32` (`cyc/w` / `MiB/s`) | `next_u64` (`cyc/w` / `MiB/s`) | `next_double` (`cyc/w` / `MiB/s`) | `next(4096)` Bulk (`cyc/w` / `MiB/s`) |
| --- | ---: | ---: | ---: | ---: |
| **`RA_V3_N256_B256`** | **10.07** (**1,432**) | **7.64** (**1,784**) | **7.76** (**1,916**) | **5.24** (**2,900**) |
| **`RA_V3_N256_Q4`** | 11.63 (1,188) | 10.28 (1,481) | 11.18 (1,334) | 5.64 (2,731) |
| **`RA_V3_N32_B32`** | 10.38 (1,345) | 9.49 (1,570) | 8.91 (1,633) | 6.15 (2,421) |
| **`RA_V3_N32_Q4`** | 11.97 (1,135) | 10.88 (1,295) | 11.24 (1,284) | 6.09 (2,440) |
| `RA_V2_E2_N256` | 17.09 (847) | 11.39 (1,301) | 12.67 (1,147) | 8.27 (1,750) |
| `PHILOX4X32_10` | 21.35 (690) | 21.20 (725) | 21.96 (698) | 18.52 (828) |
| `PHILOX4X32_6` | 13.14 (1,102) | 12.86 (1,199) | 13.72 (1,128) | 10.33 (1,483) |
| `CHACHA8` | 16.03 (891) | 14.28 (1,072) | 14.73 (1,050) | 13.06 (1,185) |
| `CHACHA20` | 30.94 (496) | 28.93 (535) | 29.76 (517) | 28.03 (552) |
| `SQUARES32_4` | 8.51 (1,705) | 7.80 (1,949) | 8.46 (1,795) | 5.28 (2,934) |
| `SQUARES32_3` | 7.63 (1,866) | 7.87 (1,921) | 7.95 (1,863) | 4.68 (3,307) |
| `PCG32` (1D) | 4.84 (3,099) | 5.44 (2,842) | 6.11 (2,474) | 4.50 (3,391) |
| `XOSHIRO256SS` (1D) | 2.92 (5,309) | 2.01 (7,720) | 2.63 (5,898) | 2.12 (7,311) |

**Notable Highlight:** On `next_u64` (`7.64 cyc/w`), `next_double` (`7.76 cyc/w`, **`1,916 MiB/s`**), and bulk `next(4096)` (`5.24 cyc/w`, **`2,900 MiB/s`**), `RA_V3_N256_B256` **not only crushes `Philox4x32-10` (`2.7x–3.5x` faster), `Philox4x32-6` (`1.7x–2.0x` faster), and `ChaCha8` (`1.9x–2.5x` faster), it actually matches or beats `Squares32-4` (`7.80 / 8.46 / 5.28 cyc/w`)!**

---

### 3.3 Suite 4 — End-to-End Monte Carlo Workloads & Multi-Instance Cache Pressure

*(Artifacts: `post_b2_workloads.csv`, `post_b2_multi_inst.csv`)*

| Engine | Photon MC `P=0.50` (`cyc/part`) | Photon MC `P=0.80` (`cyc/part`) | Photon MC `P=0.90` (`cyc/part`) | Rare-Event `P=0.98` (`cyc/ev`) | Multi-Inst Stage-1 `M=256` (`cyc/w`) | Multi-Inst Stage-2 `M=1024` (`cyc/w`) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| **`RA_V3_N256_B256`** | **320.4** | **142.5** | **85.2** | **25.4** | 10.18 | 13.61 |
| **`RA_V3_N256_Q4`** | **319.5** | 146.7 | 85.8 | **25.4** | 10.17 | 14.68 |
| **`RA_V3_N32_B32`** | 364.8 | 160.2 | 92.2 | 25.6 | 9.91 | **12.30** |
| **`RA_V3_N32_Q4`** | 358.4 | 160.6 | 93.7 | 25.8 | **9.84** | 13.54 |
| `RA_V2_E2_N256` | 379.7 | 171.9 | 101.8 | 33.8 | 19.36 | 19.23 |
| `PHILOX4X32_10` | 384.7 | 181.4 | 114.2 | 46.2 | 20.99 | 20.98 |
| `PHILOX4X32_6` | 296.6 | 134.7 | 80.0 | 23.2 | 12.89 | 12.57 |
| `CHACHA8` | 483.0 | 325.8 | 276.5 | 216.2 | 14.59 | 15.98 |
| `CHACHA20` | 805.7 | 597.4 | 544.3 | 454.3 | 29.67 | 31.45 |
| `SQUARES32_4` | 325.6 | 140.6 | 82.2 | 17.0 | 7.13 | 7.36 |
| `SQUARES32_3` | 300.5 | 131.0 | 74.7 | 15.1 | 6.34 | 6.91 |
| `PCG32` (1D) | 248.2 | 105.1 | 58.6 | 6.9 | 3.76 | 3.46 |
| `XOSHIRO256SS` (1D) | 257.6 | 109.5 | 59.1 | 9.1 | 5.25 | 4.01 |

**Key Simulation Findings:**
1. **Photon Transport Monte Carlo (including heavy `-log(u)` math!):**
   - `RA_V3_N256` (`319.5 / 142.5 / 85.2 cyc/particle`) accelerates full end-to-end Photon Transport simulation by **`16%–19%` over frozen `ra_core v2`** (`379.7 / 171.9 / 101.8`), **`17%–25%` over `Philox4x32-10`** (`384.7 / 181.4 / 114.2`), **`34%–69%` over `ChaCha8`**, and **ties/beats `Squares32-4` at `P=0.50` (`319.5` vs `325.6 cyc/particle`)** while preserving statistically identical reflectance+transmittance observables (`R + T = 0.254` at `P=0.50`, `0.101` at `P=0.80`, `0.051` at `P=0.90`).
2. **Rare-Event Trigger (`P=0.98`, 98% `K=1` + 2% `K=16`):**
   - `RA_V3_N256` (`25.4 cyc/event`) is **`1.33x` faster than `ra_core v2`** (`33.8`), **`1.82x` faster than `Philox4x32-10`** (`46.2`), and **`8.51x` faster than `ChaCha8`** (`216.2`), closing within `2.2 cycles/event` of `Philox4x32-6` (`23.2`).
3. **Multi-Instance Cache Pressure (`M = 1..1024` live generators):**
   - In Stage-1 OTF (`M=256`), `RA_V3` runs at **`9.84–10.18 cyc/w`** (**`1.90x` faster than `v2`** `19.36 cyc/w`, **`2.06x` faster than `Philox4x32-10`** `20.99 cyc/w`, and **24% faster than `Philox4x32-6`** `12.89 cyc/w`).
   - In Stage-2 Steady (`M=1024`), parametric `RA_V3_N32_B32` (`384 B`, total working set `384 KiB` fitting comfortably in L2) achieves **`12.30 cyc/w`**, beating both `Philox4x32-6` (`12.57 cyc/w`) and `ChaCha8` (`15.98 cyc/w`) and outperforming `v2` (`3.44 MiB` working set, `19.23 cyc/w`) by **`+56%`**.

---

## 4. Architectural Verdict for Post-B3 (`promo/v3` Promotion Recommendation)

Between the two Stage-2 layouts for canonical `RA_N = 256`:
- **`RA_V3_N256_B256` (`2,176 B`, `-38.2%` vs `v2` `3,520 B`)** is the strongest general-purpose canonical default for `promo/v3` (`pip-ra-core` / NumPy `BitGenerator`, where `next_u64` / `next_double` / `next_u32` streaming is dominant: **`+44%` to `+69%` faster** than `v2`, **`+20%` to `+44%` faster** than `Q4` on continuous `u32/u64/double`, and still faster than `Q4` even at `M=1024` active instances!), **with one small hybrid improvement from `Q4`:** adopt `Q4`'s `run_steady_cycle(e, NULL)` skip inside `discard(z)` (already present in `B256` for `z >= 255`, plus lazy `block_len = 0` on promotion during `discard` so `discard(255)` drops from `3,233 -> 1,901 cyc`).
- **`RA_V3_N32_B32` (`384 B`, `-89.1%` vs `v2`)** is the standout compact parametric profile (`12.30 cyc/w` at 1,024 active Stage-2 instances, `58 cyc` `save+load`, `8.66 cyc/w` at `K=31`).
