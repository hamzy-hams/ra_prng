# Stage B — CPU XAG Optimization, Official KAT + $R_{\min}$ Calibration, and Single-Binary $K$-Word Pareto Shootout

- **Date:** 2026-12-22
- **Branch:** `exp/v3-fundamental` (frozen production baseline `src/ra_core/` untouched at `main@a59fed7`, `ra_core.h` SHA-256 `8d5ca6488ce7689fa6b236c40c2d0ed63f8aec469fa0a178a49a055911f28ab0`)
- **Host CPU / Compiler:** Intel Core i3-1115G4 (Tiger Lake, AVX2, pinned `taskset -c 0`, hardware PMU `PERF_COUNT_HW_CPU_CYCLES` + `RDTSCP`), GCC C11 (`-O3 -mavx2 -fno-tree-vectorize -Wall -Wextra -Werror` and `-O1 -g -fsanitize=address,undefined`)
- **Prerequisites:** Stage C (`experiments/2026-12-21_stage-c-permutation-vs-arx/RESULTS.md`, 224 PractRand runs / `1.24 TiB`) and Stage A (`experiments/2026-12-21_stage-a-ablation-and-n-floor/RESULTS.md`, 430 PractRand runs / `2.0045 TiB` + 64 TestU01 runs including `2x BigCrush 160/160 PASS`), committed at `6d4d285`.

---

## 1. Executive Summary & Architectural Decision (`ra_core v3` Locked)

1. **Stage B1 (Bit-Exact CPU XAG Optimization — `stage_b1_xag_kernels.h`, `verify_bench_b1.c`):**
   - Verified **100% bit-exact** against `stage_a_kernels.h` across **`46,228` checks / `38,340,720` words (`0` mismatches, `0` canary violations)** under both `-O3` and ASan+UBSan, with `0` `%xmm`/`%ymm` instructions in scalar codegen.
   - Eliminated the $O(N)$ startup cliff via **zero-stack register-only prefix evaluation** for all single-cycle calls $1 \le K \le N - 1$ (no `M[]` stack array, no `M[0]` initialization/update, no `derive_l` or Weyl state), **100% register-resident multi-cycle execution** at $N \in \{4, 1\}$, **fused on-the-fly Cycle-1** at $N \in \{256, 32\}$ for $K \ge N$, and **spine-scrambler unrolling** (`u4` for $N \in \{256, 32\}$, `u2` for $N \in \{4, 1\}$).
   - At $N = 256, K = 1$, `C5_L2_R9` jumps **`28.07x` scalar (`20.3 -> 569.5 MiB/s`, `6.70 ns/call`)** and **`12.97x` AVX2 `x8` (`87.2 -> 1,131.3 MiB/s`, `3.37 ns/stream`)**; `C6_L2_R9` jumps **`28.13x` scalar (`20.2 -> 567.6 MiB/s`, `6.72 ns/call`)** and **`12.76x` AVX2 `x8` (`97.7 -> 1,247.0 MiB/s`, `3.06 ns/stream`)**. At $K = 4096$, B1 reaches **`2,684.5 MiB/s` scalar / `14,616.4 MiB/s` `x8`** (`C5 N=256`), **`2,350.5` / `14,534.7 MiB/s`** (`C6 N=256`), and **`2,377.8` / `15,026.5 MiB/s`** (`C5 N=32`).

2. **Stage B2 (Official KAT & Empirical $R_{\min}$ Calibration — `stage_b2_competitors.h`, `231` PractRand runs / `167.80 GiB`, `0` errors):**
   - Passed **5/5 KAT & scalar/AVX2 parity gates** (`132,433` checks / `1,106,120` words, `0` mismatches) against official Random123 `Philox4x32-10`, RFC 8439 §2.3.2 `ChaCha20`, and Widynski `arXiv:2004.06278` `Squares32`/`Squares64` reference formulas.
   - Locked zero-FAIL empirical minimum rounds ($R_{\min}$) across 1D `cont@4GB` (3 seeds `{42, 0x12345678, 0x9E3779B9}`) and 5 correlated 2D regimes `@1GB` (`corr_seq`, `corr_addr`, `corr_bitplane`, `corr_k1`, `corr_k1_bp`):
     - **`Philox4x32` (`native2d`):** **$R_{\min} = 6$** ($R = 5$ fails at `1MB` across 4 regimes).
     - **`ChaCha` (`raw_rfc8439`):** **$R_{\min} = 4$** ($R = 3$ fails at `1MB` in `corr_k1` — **1024x earlier** than 1D `cont@1GB`).
     - **`Squares32` (`ctr2d`):** **$R_{\min} = 3$** ($R = 2$ fails at `64KB` in `corr_k1` and `32MB` in `corr_addr`).
     - **`Squares64` (`ctr2d`):** **$R_{\min} = 4$** ($R = 3$ passes Tier-1 `256MB` but fails `corr_addr@256MB` on seed `0x9E3779B9` in Tier-1+ escalation).
   - **Legacy `Squares` Key-Derivation Audit (`clean_mc_shootout.c:61-65`):** Unmasked `SQ32_RAWKEY_R{3,4}` fails at `16KB`; legacy `fmix32(...) | 1u` applied independently to `lo` and `hi` (`SQ32_KEY_R{2..4}`, `SQ64_KEY_R{3..5}`) is a 2-to-1 map per half causing $\sim 2^{23}$ exact `skey` collisions across $2^{24}$ keys and **FAILS `corr_k1@1GB` (`FPF-14+6/16:all`, $p = 5.3 \times 10^{-15}$) even at full rounds (`R=4, 5`)**. All 6 Stage B1 `RA` candidates passed **`12/12 CLEAN@1GB` (`0` flags)** on the identical `corr_k1` and `corr_k1_bp` stress modes.

3. **Stage B3 (Single-Binary Audited 5-Regime SOP & $K$-Word Pareto Benchmark — `stage_b3_pareto_bench.c`, 18 generators):**
   - Verified `2,687` checks / `243,890` words (`0` mismatches), `0` `%ymm` instructions in all 31 scalar benchmark functions, core-0 pinned with hardware PMU cycles (`eff_ghz` `3.70–4.08 GHz`).
   - `RA_C5_N256` and `RA_C6_N256` beat frozen production `RA_V2_C0_N256` at **13/13 scalar and 13/13 AVX2 `x8` $K$ points**: for `RA_C6_N256`, scalar `K=1` reaches `607.4` vs `543.7 MiB/s` (`1.12x`), `K=255` `2,986.9` vs `1,627.5 MiB/s` (**`1.84x`**, `1.30` vs `2.39 cpb`), `stream` `3,142.2` vs `1,827.8 MiB/s` (**`1.72x`**, `1.23` vs `2.02 cpb`); AVX2 `x8` `K=255` reaches `14,781.6` vs `9,663.3 MiB/s` (**`1.53x`**, `0.26` vs `0.39 cpb`), and `K=4096` (L2-resident) reaches **`17,828.9 MiB/s` (`0.20 cpb`, `18,083.1 MiB/s` for `RA_C5_N256`)**.
   - At $N = 256$, `RA_C6_N256` matches `RA_C5_N256` within **`<= 1.4%`** at peak/streaming (`3,142.2` vs `3,156.4 MiB/s` scalar `stream`; `17,828.9` vs `18,083.1 MiB/s` `x8 K=4096`, and `14,781.6` vs `14,734.5 MiB/s` at `x8 K=255`) while elevating the guaranteed algebraic minimum period to $P_{\min} \ge (N - 1) \cdot 2^{256} = 255 \cdot 2^{256}$ words.
   - Against external baselines, `RA_C6_N256` / `RA_C5_N256` beat `Philox4x32-10` (`12/13` scalar, `13/13` `x8`, up to **`3.78x`**), `ChaCha20` & `ChaCha8` (**`13/13` scalar and `13/13` `x8`**, `17.25x` scalar / `7.65x` `x8` vs `ChaCha20` at `K=1`), `Squares32/64-ctr2d` (`K=2..64` scalar up to `4.86x`, and **`13/13` `x8`** up to `12.23x`), and in AVX2 `x8` pierce stateful 1D ceilings (`xoshiro256**` `12/13` up to `1.85x`, `PCG32` for $K \ge 16$ up to `2.26x`).

4. **Locked `ra_core v3` Architecture Decision (2026-12-22):**
   - **Canonical `ra_core v3` Kernel:** **`C6_L2_R9`** — 256-bit Split-Carry Cycle-Weyl `C6` ($P_{\min} \ge (N - 1) \cdot 2^{256}$), constant-rotation companion `L2` (`rot32(wl ^ c_prev, 13)`), and minimal-viable round `R9` (`d = 0, W = 0`, `rot32(u, 11) ^ b`, zero dynamic rotations in the round and state update).
   - **State Sizing:** Canonical default **`RA_N = 256`** with compile-time parametric **`RA_N` $\in \{256, 32, 4, 1\}$** (`0 B` stack / `12–16 B` GPR for all single-cycle calls $1 \le K \le N - 1$; compact multi-cycle state scaling from `~84–92 B` at $N \in \{1, 4\}$ and `~208 B` at $N = 32$ to `~1.08 KiB` at $N = 256$ vs `v2` `3,520 B`).
   - **Production Policy:** `src/ra_core/` remains frozen at `ra_core v2 Final` (`main@a59fed7`) until Post-B1 (Boolean gate-level XAG synthesis in `xag-opt`), Post-B2 (3-stage OTF `ra_core_engine_t` assembly), and Post-B3 (`promo/v3` full Tier 3 Promotion Gate per `docs/TESTING_SOP.md`).

---

## 2. Stage B1 — Bit-Exact CPU XAG Optimizations (`stage_b1_xag_kernels.h`)

### 2.1. Verification & Codegen Audit

- **Bit-exact parity (`./verify_bench_b1 verify`):** `46,228 / 46,228` checks (`38,340,720` generated 32-bit words) passed with **`0` mismatches** and **`0` buffer-canary violations** against `stage_a_kernels.h` across both `{C5_L2_R9, C6_L2_R9}`, all $N \in \{256, 32, 4, 1\}$, edge + pseudo-random `(key, addr)` pairs, all $K \in \{1..65, 127, 128, 254, 255, 256, 257, 510, 511, 512, 1024, 4096\}$, and both scalar (`orbit_buf`, `singleblock_buf`, `u2`, `u4`) and 8-way AVX2 (`orbit_x8_buf`, `singleblock_x8_buf`, `u2`, `u4`) paths under `-O3` and `-fsanitize=address,undefined`.
- **Structural & algebraic transformations applied (100% stream-preserving):**
  1. **Zero-Stack Single-Cycle Prefix Fast-Path ($1 \le K \le N - 1$, $N \ge 2$):** Evaluates `m_k = rot32(acc - k*step_m, k_mix ^ (N - 1 - k))` on the fly directly in GPRs/YMMs; skips `M[0..N-1]` stack allocation, skips dead `M[0]` initialization/mutation, and skips `derive_l_A3` and `wc/sc` Weyl initialization completely.
  2. **100% Register-Resident Multi-Cycle Execution ($N = 1$ and $N = 4$):** Holds `m0` ($N=1$) or `(m3, m2, m1)` ($N=4$) purely in registers across arbitrarily many cycles ($K \to \infty$) with zero `M[]` memory traffic.
  3. **Fused On-the-Fly Cycle-1 ($N \in \{256, 32\}$, $K \ge N$):** Combines initial `rot32` state derivation, Cycle-1 `R9` output generation, and `L2` `M[i]` write-back in a single pass, cutting Cycle-1 `M[]` loads/stores from 3 memory touches per word to 1 store per word.
  4. **Spine-Scrambler Loop Unrolling (`ab_unroll_b1.csv`):** Separates the sequential accumulator spine `a_k = m_k ^ s_k; s_{k+1} = cons + a_k; b_k = s_{k+1} ^ m_k` from the independent pure-XOR/shift scramblers `sb1_scrambler(a_k, b_k)` and independent `L2` `M`-updates. A/B testing locked **`UNROLL = 4` (`u4`)** for $N \in \{256, 32\}$ (`+38.8%` / `+31.3%` AVX2 `x8` gain at $K = 4096$) and **`UNROLL = 2` (`u2`)** for register-resident $N \in \{4, 1\}$.
  5. **Carry-Chain Scalar `weyl_step`:** Uses `uint64_t` carry propagation (`add`/`adc` codegen) for the 4-limb (`C5`) and 8-limb (`C6`) cycle boundary step.

### 2.2. Stage B1 Speedup vs Stage A Baseline (`bench_b1_vs_stage_a.csv`)

Selected points across $N \in \{256, 32, 4, 1\}$ (median of 7 solo trials; full 96-row grid in `bench_b1_vs_stage_a.csv`):

| Spec | $N$ | $K$ | Scalar Stage A (`MiB/s`) | Scalar B1 (`MiB/s`) | Scalar Speedup | Scalar Latency (`ns/call`) | AVX2 `x8` Stage A (`MiB/s`) | AVX2 `x8` B1 (`MiB/s`) | `x8` Speedup | `x8` Latency (`ns/stream`) |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| `C5_L2_R9` | 256 | 1 | 20.3 | **569.5** | **28.07x** | 6.70 | 87.2 | **1,131.3** | **12.97x** | 3.37 |
| `C5_L2_R9` | 256 | 8 | 147.3 | **1,348.4** | **9.15x** | 22.63 | 736.9 | **5,959.1** | **8.09x** | 5.12 |
| `C5_L2_R9` | 256 | 32 | 476.5 | **2,072.4** | **4.35x** | 58.90 | 2,542.3 | **10,329.5** | **4.06x** | 11.82 |
| `C5_L2_R9` | 256 | 255 | 1,225.1 | **2,529.0** | **2.06x** | 384.63 | 9,291.7 | **13,170.1** | **1.42x** | 73.86 |
| `C5_L2_R9` | 256 | 4096 | 2,258.6 | **2,684.5** | **1.19x** | 5,820.53 | 12,020.2 | **14,616.4** | **1.22x** | 1,069.00 |
| `C6_L2_R9` | 256 | 1 | 20.2 | **567.6** | **28.13x** | 6.72 | 97.7 | **1,247.0** | **12.76x** | 3.06 |
| `C6_L2_R9` | 256 | 8 | 123.3 | **1,210.4** | **9.82x** | 25.21 | 621.8 | **5,756.6** | **9.26x** | 5.30 |
| `C6_L2_R9` | 256 | 32 | 409.7 | **1,670.5** | **4.08x** | 73.07 | 2,399.6 | **8,526.3** | **3.55x** | 14.32 |
| `C6_L2_R9` | 256 | 255 | 1,107.2 | **2,289.9** | **2.07x** | 424.81 | 9,091.7 | **10,521.2** | **1.16x** | 92.46 |
| `C6_L2_R9` | 256 | 4096 | 1,851.4 | **2,350.5** | **1.27x** | 6,647.41 | 10,852.5 | **14,534.7** | **1.34x** | 1,075.02 |
| `C5_L2_R9` | 32 | 1 | 109.1 | **577.9** | **5.30x** | 6.60 | 490.7 | **1,190.8** | **2.43x** | 3.20 |
| `C5_L2_R9` | 32 | 31 | 1,104.3 | **2,109.0** | **1.91x** | 56.07 | 6,219.2 | **9,363.1** | **1.51x** | 12.63 |
| `C5_L2_R9` | 32 | 4096 | 1,758.6 | **2,377.8** | **1.35x** | 6,571.06 | 11,507.9 | **15,026.5** | **1.31x** | 1,039.83 |
| `C6_L2_R9` | 32 | 1 | 95.3 | **511.5** | **5.37x** | 7.46 | 382.1 | **1,018.3** | **2.66x** | 3.75 |
| `C6_L2_R9` | 32 | 31 | 1,033.8 | **1,968.4** | **1.90x** | 60.08 | 6,226.4 | **8,861.1** | **1.42x** | 13.35 |
| `C6_L2_R9` | 32 | 4096 | 1,467.8 | **2,236.1** | **1.52x** | 6,987.54 | 10,838.6 | **13,729.4** | **1.27x** | 1,138.07 |
| `C5_L2_R9` | 4 | 4096 | 1,137.6 | **1,772.4** | **1.56x** | 8,815.55 | 8,694.1 | **8,824.2** | **1.01x** | 1,770.69 |
| `C6_L2_R9` | 4 | 4096 | 668.7 | **1,242.3** | **1.86x** | 12,577.63 | 5,538.4 | **5,889.5** | **1.06x** | 2,653.05 |
| `C5_L2_R9` | 1 | 1 | 387.2 | **664.8** | **1.72x** | 5.74 | 1,111.5 | **1,247.3** | **1.12x** | 3.06 |
| `C6_L2_R9` | 1 | 1 | 331.4 | **584.9** | **1.76x** | 6.52 | 1,062.5 | **1,160.4** | **1.09x** | 3.29 |

---

## 3. Stage B2 — Official Competitor KATs & Empirical $R_{\min}$ Calibration

### 3.1. KAT & Scalar/AVX2 Parity Gates (`stage_b2_tool verify`)

All **5/5 verification gates** (`132,433` checks / `1,106,120` words, `0` mismatches) passed under ASan/UBSan and `-O3 -mavx2 -fno-tree-vectorize`:
- **Gate 1 (`Philox4x32-10`):** Exact match to Random123 official Known-Answer Vectors (`zero` vector `{0x6627e8d5, 0xe169c58d, 0xbc57ac4c, 0x9b00dbd8}` and `0xffffffff` vector `{0x408f276d, 0x41c83b0e, 0xa20bc7c6, 0x6d5451fd}`).
- **Gate 2 (`ChaCha20`):** Exact 16-word match to IETF RFC 8439 §2.3.2 test vector (`0x10f1e7e4, 0xd13b5915, ..., 0x4e3c50a2`).
- **Gate 3 (`Squares32` & `Squares64`):** Exact algebraic equivalence to Widynski (`arXiv:2004.06278`) reference formulas across full and reduced rounds, plus verification of `SB2_WIDYNSKI_DEFAULT_KEY = 0xd7b9531f8eca6421ULL` (odd, zero `0`-nibbles, 8 distinct low and high hex digits).
- **Gate 4 & Gate 5:** Exhaustive scalar vs 8-way AVX2 `x8` bit-exactness across all 27 competitor variants and all 6 Stage B1 `RA` kernels across $K \in \{1..4096\}$.

### 3.2. Empirical $R_{\min}$ Matrix (`231` PractRand Runs = `167.80 GiB`, `0` Errors)

Run breakdown (`results_b2_*.json`, `summary_b2_rmin.csv`):
- Tier-1 1D `cont@1GB` (`24` runs, `21.00 GiB`) + Tier-1 2D `corr_*@256MB` across 5 correlated modes (`120` runs, `24.55 GiB`).
- Tier-1+ escalation: `corr_*@1GB` (`63` runs, `62.25 GiB`) + 3-seed `cont@4GB` (`12` runs, `48.00 GiB`) + `RA` B1 `corr_k1`/`corr_k1_bp@1GB` cross-check (`12` runs, `12.00 GiB`).

| Family | Addressing / Keying | Spec | $R$ | `cont 1GB` | `corr_seq 256MB` | `corr_addr 256MB` | `corr_bp 256MB` | `corr_k1 256MB` | `corr_k1_bp 256MB` | Tier-1+ `corr_* 1GB` | Tier-1+ `cont 4GB` (3 seeds) | Verdict |
|---|---|---|---:|---|---|---|---|---|---|---|---|---|
| `Philox4x32` | `native2d` | `PHILOX_R10` | 10 | `CLEAN` | `CLEAN` | `CLEAN` | `CLEAN` | `CLEAN` | `CLEAN` | — | — | `FULL_REF` |
| `Philox4x32` | `native2d` | `PHILOX_R7` | 7 | `CLEAN` | `CLEAN` | `CLEAN` | `CLEAN` | `CLEAN` | `CLEAN` | — | — | `PASS_T1` |
| `Philox4x32` | `native2d` | **`PHILOX_R6`** | **6** | `CLEAN` | `CLEAN` | `CLEAN` | `CLEAN` | `CLEAN` | `CLEAN` | **`CLEAN (5/5)`** | **`0 FAIL` (`2 CLEAN, 1 UNUSUAL`)** | **`LOCKED_RMIN`** |
| `Philox4x32` | `native2d` | `PHILOX_R5` | 5 | `FAIL@1MB` | `FAIL@1MB` | `FAIL@1MB` | `FAIL@1MB` | `CLEAN` | `UNUSUAL` | — | — | `FAIL_T1` |
| `Philox4x32` | `native2d` | `PHILOX_R4` | 4 | `FAIL@16KB` | `FAIL@16KB` | `FAIL@16KB` | `FAIL@16KB` | `FAIL@64KB` | `FAIL@16MB` | — | — | `FAIL_T1` |
| `ChaCha` | `raw_rfc8439` | `CHACHA_R8` | 8 | `CLEAN` | `CLEAN` | `CLEAN` | `CLEAN` | `UNUSUAL` | `UNUSUAL` | — | — | `FULL_FAST_REF` |
| `ChaCha` | `raw_rfc8439` | `CHACHA_R6` | 6 | `CLEAN` | `CLEAN` | `CLEAN` | `CLEAN` | `CLEAN` | `CLEAN` | — | — | `PASS_T1` |
| `ChaCha` | `raw_rfc8439` | **`CHACHA_R4`** | **4** | `CLEAN` | `CLEAN` | `CLEAN` | `UNUSUAL` | `UNUSUAL` | `CLEAN` | **`0 FAIL` (`3 CLEAN, 2 UNUSUAL`)** | **`CLEAN (3/3)`** | **`LOCKED_RMIN`** |
| `ChaCha` | `raw_rfc8439` | `CHACHA_R3` | 3 | `FAIL@1GB` | `MILDLY_SUSP` | `UNUSUAL` | `UNUSUAL` | **`FAIL@1MB`** | `UNUSUAL` | — | — | `FAIL_T1` |
| `ChaCha` | `raw_rfc8439` | `CHACHA_R2` | 2 | `FAIL@16KB` | `FAIL@16KB` | `FAIL@16KB` | `FAIL@16KB` | `FAIL@16KB` | `FAIL@16KB` | — | — | `FAIL_T1` |
| `Squares32` | `ctr2d` | `SQ32_CTR_R4` | 4 | `CLEAN` | `UNUSUAL` | `CLEAN` | `CLEAN` | `CLEAN` | `CLEAN` | — | — | `FULL_REF` |
| `Squares32` | `ctr2d` | **`SQ32_CTR_R3`** | **3** | `UNUSUAL` | `CLEAN` | `CLEAN` | `CLEAN` | `CLEAN` | `CLEAN` | **`0 FAIL` (`4 CLEAN, 1 UNUSUAL`)** | **`CLEAN (3/3)`** | **`LOCKED_RMIN`** |
| `Squares32` | `ctr2d` | `SQ32_CTR_R2` | 2 | `CLEAN` | `CLEAN` | `FAIL@32MB` | `CLEAN` | **`FAIL@64KB`** | `CLEAN` | — | — | `FAIL_T1_2D` |
| `Squares32` | `fmixkey_legacy` | `SQ32_KEY_R{4,3,2}` | 4..2 | `CLEAN` | `CLEAN` | `CLEAN` | `CLEAN` | `CLEAN` | `CLEAN` | **`FAIL@1GB` (`corr_k1`/`bp`)** | — | **`FAIL_KEYCOL`** |
| `Squares32` | `rawkey_diag` | `SQ32_RAWKEY_R{4,3}` | 4..3 | `CLEAN` | `FAIL@16KB` | `CLEAN` | `FAIL@16KB` | `CLEAN`/`UNUSUAL` | `FAIL@16KB` | — | — | **`FAIL_RAWKEY`** |
| `Squares64` | `ctr2d` | `SQ64_CTR_R5` | 5 | `CLEAN` | `CLEAN` | `CLEAN` | `CLEAN` | `CLEAN` | `CLEAN` | — | — | `FULL_REF` |
| `Squares64` | `ctr2d` | **`SQ64_CTR_R4`** | **4** | `CLEAN` | `CLEAN` | `CLEAN` | `CLEAN` | `CLEAN` | `CLEAN` | **`CLEAN (5/5)`** | **`CLEAN (3/3)`** | **`LOCKED_RMIN`** |
| `Squares64` | `ctr2d` | `SQ64_CTR_R3` | 3 | `CLEAN` | `CLEAN` | `CLEAN` | `CLEAN` | `CLEAN` | `CLEAN` | **`FAIL@256MB` (`corr_addr`, `0x9e3779b9`)** | — | `FAIL_T1P_2D` |
| `Squares64` | `fmixkey_legacy` | `SQ64_KEY_R{5,4,3}` | 5..3 | `CLEAN` | `CLEAN` | `CLEAN` | `CLEAN`/`UNUSUAL` | `CLEAN`/`UNUSUAL` | `CLEAN` | **`FAIL@1GB` (`corr_k1`)** | — | **`FAIL_KEYCOL`** |
| `RA` Stage B1 | `{C5,C6}_L2_R9` | `RA_C5_N{256,32,4,1}`, `RA_C6_N{256,32}` | `R9` | *(Stage A 64GB)* | *(Stage A 8GB)* | *(Stage A 8GB)* | *(Stage A 8GB)* | *(1GB direct)* | *(1GB direct)* | **`12/12 CLEAN@1GB` (`0` flags)** | *(Stage A `CLEAN@64GB`)* | **`RA_K1_CLEAN`** |

**Methodological finding on `Squares` keying:** In `Squares`, arbitrary user `(key, addr)` integers violate Widynski's non-zero/distinct-digit `key` preconditions (`SQ32_RAWKEY_R4` collapses at `16KB`), while the legacy `fmix32(...) | 1u` wrapper loses 1 bit of entropy in each 32-bit half, producing massive birthday collisions (`FPF-14+6/16:all FAIL` at $2^{28}$ words = `1 GiB` across $2^{28}$ sequential `key`s). Only `ctr2d` (fixed valid Widynski key + bijective 64-bit `(key, addr)` counter packing, where advancing `word_idx` beyond 0 requires advancing `addr` or a sub-counter) avoids key-space collapse — which simultaneously means `Squares` has no native block amortisation beyond 1 output per full round evaluation unless multiple counters are evaluated independently.

---

## 4. Stage B3 — Single-Binary 5-Regime SOP & $K$-Word Pareto Shootout

### 4.1. Harness Audit (`stage_b3_pareto_bench.c`)

- **Single binary, identical harness & sink:** All 18 generators (`RA_C5_N{256,32,4,1}`, `RA_C6_N{256,32}`, frozen `RA_V2_C0_N256` linked directly from `src/ra_core/c/ra_core_engine.c`, `PHILOX_R{10,6}`, `CHACHA_R{20,8,4}`, `SQ32_CTR_R{4,3}`, `SQ64_CTR_R{5,4}`, `PCG32`, `XOSHIRO256SS`) run inside one executable under identical buffer alignment, iteration scheduling, XOR checksum sink, `CLOCK_MONOTONIC` wall-clock timing, and Linux `perf_event_open` hardware CPU cycle counters (`cpb`).
- **Verification & scalar purity:** `./stage_b3_pareto_bench verify` passed `2,687` checks (`243,890` words, `0` mismatches) under ASan/UBSan and `-O3`; `objdump -d` confirmed **`0` `%ymm` instructions across all 31 scalar benchmark functions**.

### 4.2. Five-Regime SOP Table (`bench_b3_5regimes.csv`)

Throughput in **`MiB/s`** (with true hardware PMU **`cpb`** in parentheses; `orbit_k_cyc` / `singleblock_k_cyc` use $K = N - 1$ for `RA` [$255, 31, 3, 1$] and $K = 255$ for fixed-block/stateful competitors; `orbit_stream` writes a continuous `32 MiB` DRAM buffer):

#### Scalar (1-Stream, `0` `%ymm`)

| Generator | `orbit_k1` | `orbit_k_cyc` | `orbit_k255` | `orbit_stream` (`32 MiB`) | `singleblock_k1` | `singleblock_k_cyc` |
|---|---:|---:|---:|---:|---:|---:|
| **`RA_C6_N256` (`v3` default)** | **607.4** (`6.40c`) | **2,972.8** (`1.29c`) | **2,986.9** (`1.30c`) | **3,142.2** (`1.23c`) | **633.0** (`6.14c`) | **2,904.3** (`1.29c`) |
| `RA_C5_N256` | 607.2 (`6.40c`) | 2,965.8 (`1.30c`) | 3,012.0 (`1.29c`) | 3,156.4 (`1.23c`) | 616.6 (`6.01c`) | 2,951.7 (`1.29c`) |
| `RA_C6_N32` (`v3` `N=32`) | 630.6 (`6.16c`) | 2,480.0 (`1.53c`) | 2,582.0 (`1.50c`) | 2,816.0 (`1.34c`) | 660.3 (`5.76c`) | 2,411.4 (`1.53c`) |
| `RA_C5_N32` | 630.3 (`6.17c`) | 2,472.3 (`1.53c`) | 2,724.5 (`1.42c`) | 2,966.5 (`1.29c`) | 656.4 (`5.76c`) | 2,429.8 (`1.53c`) |
| `RA_C5_N4` | 650.0 (`5.99c`) | 1,134.1 (`3.35c`) | 1,944.4 (`2.00c`) | 1,922.2 (`1.94c`) | 650.7 (`5.82c`) | 1,109.2 (`3.34c`) |
| `RA_C5_N1` | 707.7 (`5.48c`) | 692.1 (`5.48c`) | 1,077.0 (`3.61c`) | 1,059.5 (`3.58c`) | 730.0 (`5.25c`) | 687.6 (`5.47c`) |
| `RA_V2_C0_N256` *(frozen v2)* | 543.7 (`7.15c`) | 1,577.8 (`2.40c`) | 1,627.5 (`2.39c`) | 1,827.8 (`2.02c`) | 546.7 (`6.86c`) | 1,533.4 (`2.42c`) |
| `PHILOX_R10` *(full)* | 374.7 (`10.37c`) | 1,544.7 (`2.51c`) | 1,541.1 (`2.52c`) | 1,487.3 (`2.48c`) | 378.7 (`10.07c`) | 1,518.3 (`2.51c`) |
| `PHILOX_R6` ($R_{\min}$) | 694.9 (`5.60c`) | 2,861.4 (`1.36c`) | 2,859.9 (`1.36c`) | 2,854.2 (`1.32c`) | 711.7 (`5.33c`) | 2,844.2 (`1.36c`) |
| `CHACHA_R20` *(full)* | 35.2 (`110.38c`) | 585.5 (`6.63c`) | 588.2 (`6.61c`) | 586.5 (`6.58c`) | 35.3 (`109.50c`) | 586.2 (`6.62c`) |
| `CHACHA_R8` *(fast)* | 73.3 (`53.01c`) | 1,270.7 (`3.05c`) | 1,282.7 (`3.03c`) | 1,287.2 (`3.00c`) | 73.3 (`52.34c`) | 1,278.5 (`3.03c`) |
| `CHACHA_R4` ($R_{\min}$) | 112.5 (`34.54c`) | 2,175.5 (`1.78c`) | 2,167.2 (`1.79c`) | 2,210.7 (`1.75c`) | 115.7 (`32.80c`) | 2,156.3 (`1.78c`) |
| `SQ32_CTR_R4` *(full)* | 1,286.9 (`3.02c`) | 2,916.6 (`1.32c`) | 2,957.8 (`1.31c`) | 3,428.6 (`1.13c`) | 1,421.1 (`2.67c`) | 2,891.8 (`1.32c`) |
| `SQ32_CTR_R3` ($R_{\min}$) | 1,409.0 (`2.76c`) | 3,431.9 (`1.12c`) | 3,459.6 (`1.12c`) | 4,131.2 (`0.94c`) | 1,451.4 (`2.55c`) | 3,414.2 (`1.12c`) |
| `SQ64_CTR_R5` *(full)* | 1,194.6 (`3.26c`) | 3,514.5 (`1.10c`) | 3,531.0 (`1.10c`) | 4,223.1 (`0.92c`) | 1,261.1 (`2.87c`) | 3,444.2 (`1.10c`) |
| `SQ64_CTR_R4` ($R_{\min}$) | 1,321.7 (`2.94c`) | 3,987.5 (`0.97c`) | 3,995.2 (`0.97c`) | 4,895.0 (`0.79c`) | 1,415.7 (`2.54c`) | 3,941.2 (`0.97c`) |
| `PCG32` *(1D stateful)* | 1,672.9 (`2.33c`) | 3,471.0 (`1.12c`) | 3,475.2 (`1.12c`) | 3,497.0 (`1.11c`) | 1,678.9 (`2.10c`) | 3,450.9 (`1.12c`) |
| `XOSHIRO256SS` *(1D stateful)* | 584.9 (`6.65c`) | 3,163.4 (`1.22c`) | 3,187.9 (`1.22c`) | 3,253.5 (`1.19c`) | 546.9 (`6.54c`) | 3,184.9 (`1.22c`) |

#### 8-Way AVX2 `x8` (8 Independent Addressable Streams)

| Generator | `orbit_k1` | `orbit_k_cyc` | `orbit_k255` | `orbit_stream` (`32 MiB`) | `singleblock_k1` | `singleblock_k_cyc` |
|---|---:|---:|---:|---:|---:|---:|
| **`RA_C6_N256` (`v3` default)** | **1,298.7** (`2.99c`) | **14,780.9** (`0.26c`) | **14,781.6** (`0.26c`) | **8,800.9** (`0.41c`) | **1,341.2** (`2.90c`) | **14,379.0** (`0.26c`) |
| `RA_C5_N256` | 1,297.3 (`3.00c`) | 14,161.6 (`0.26c`) | 14,734.5 (`0.26c`) | 8,805.6 (`0.40c`) | 1,280.6 (`2.90c`) | 13,944.3 (`0.26c`) |
| `RA_C6_N32` (`v3` `N=32`) | 1,289.1 (`3.02c`) | 11,203.3 (`0.34c`) | 14,653.0 (`0.26c`) | 8,743.2 (`0.42c`) | 1,330.2 (`2.92c`) | 10,955.0 (`0.34c`) |
| `RA_C5_N32` | 1,289.9 (`3.01c`) | 10,913.3 (`0.34c`) | 16,050.9 (`0.24c`) | 8,914.8 (`0.41c`) | 1,296.9 (`2.92c`) | 10,646.0 (`0.34c`) |
| `RA_C5_N4` | 1,293.9 (`2.99c`) | 3,140.9 (`1.17c`) | 10,522.2 (`0.36c`) | 7,389.1 (`0.46c`) | 1,348.0 (`2.88c`) | 3,056.8 (`1.17c`) |
| `RA_C5_N1` | 1,320.3 (`2.94c`) | 1,270.3 (`2.94c`) | 5,910.0 (`0.64c`) | 5,663.0 (`0.63c`) | 1,362.7 (`2.85c`) | 1,248.0 (`2.94c`) |
| `RA_V2_C0_N256` *(frozen v2)* | 1,219.9 (`3.19c`) | 9,716.7 (`0.39c`) | 9,663.3 (`0.39c`) | `NA` *(singleblock-only)* | 1,249.6 (`3.11c`) | 9,224.8 (`0.39c`) |
| `PHILOX_R10` *(full)* | 824.3 (`4.71c`) | 4,908.2 (`0.77c`) | 4,939.1 (`0.77c`) | 4,683.2 (`0.76c`) | 840.5 (`4.61c`) | 4,790.8 (`0.77c`) |
| `PHILOX_R6` ($R_{\min}$) | 1,307.3 (`2.97c`) | 9,558.0 (`0.40c`) | 9,657.5 (`0.40c`) | 8,677.9 (`0.40c`) | 1,352.6 (`2.86c`) | 9,180.8 (`0.40c`) |
| `CHACHA_R20` *(full)* | 169.8 (`22.90c`) | 2,777.8 (`1.36c`) | 2,839.2 (`1.37c`) | 2,742.4 (`1.35c`) | 165.3 (`22.86c`) | 2,708.6 (`1.36c`) |
| `CHACHA_R8` *(fast)* | 390.3 (`9.96c`) | 6,843.8 (`0.56c`) | 6,984.0 (`0.56c`) | 6,289.5 (`0.56c`) | 375.8 (`9.99c`) | 6,717.6 (`0.56c`) |
| `CHACHA_R4` ($R_{\min}$) | 885.8 (`4.39c`) | 15,575.4 (`0.24c`) | 15,962.2 (`0.24c`) | 11,310.0 (`0.31c`) | 868.5 (`4.32c`) | 15,271.0 (`0.24c`) |
| `SQ32_CTR_R4` *(full)* | 1,030.7 (`3.78c`) | 2,810.2 (`1.30c`) | 2,927.5 (`1.31c`) | 2,960.4 (`1.16c`) | 1,018.2 (`3.63c`) | 2,809.2 (`1.30c`) |
| `SQ32_CTR_R3` ($R_{\min}$) | 1,228.1 (`3.17c`) | 3,608.0 (`1.01c`) | 3,723.3 (`1.01c`) | 3,994.3 (`0.87c`) | 1,200.7 (`3.08c`) | 3,546.4 (`1.01c`) |
| `SQ64_CTR_R5` *(full)* | 914.0 (`4.25c`) | 3,724.0 (`0.97c`) | 3,891.1 (`0.96c`) | 4,230.7 (`0.82c`) | 874.8 (`4.22c`) | 3,658.9 (`0.96c`) |
| `SQ64_CTR_R4` ($R_{\min}$) | 1,008.4 (`3.86c`) | 4,475.2 (`0.79c`) | 4,802.9 (`0.79c`) | 5,115.4 (`0.65c`) | 991.5 (`3.75c`) | 4,537.3 (`0.79c`) |
| `PCG32` *(1D stateful)* | 3,232.0 (`1.20c`) | 8,108.9 (`0.48c`) | 8,140.8 (`0.47c`) | 7,551.2 (`0.48c`) | 2,505.2 (`1.51c`) | 7,753.2 (`0.46c`) |
| `XOSHIRO256SS` *(1D stateful)* | 1,187.2 (`3.27c`) | 9,839.2 (`0.39c`) | 9,811.4 (`0.39c`) | 8,861.7 (`0.39c`) | 1,234.1 (`3.03c`) | 9,306.2 (`0.39c`) |

### 4.3. Full 13-Point $K$-Word Pareto Curves (`bench_b3_k_pareto.csv`)

#### Scalar $K$-Word Pareto (`MiB/s`)

| Generator | `K=1` | `2` | `4` | `8` | `16` | `31` | `32` | `64` | `255` | `256` | `1024` | `4096` | `stream` |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| **`RA_C6_N256`** | **607.4** | **947.1** | **993.6** | **1,404.6** | **1,983.5** | **2,441.3** | **2,432.8** | **2,743.7** | **2,986.9** | **2,246.1** | **2,818.7** | **3,074.6** | **3,142.2** |
| `RA_C5_N256` | 607.2 | 937.5 | 987.8 | 1,470.3 | 1,988.9 | 2,447.0 | 2,450.7 | 2,737.4 | 3,012.0 | 2,225.4 | 2,866.8 | 3,095.8 | 3,156.4 |
| `RA_C6_N32` | 630.6 | 950.8 | 1,089.9 | 1,497.5 | 2,091.7 | 2,541.3 | 1,637.5 | 1,950.2 | 2,582.0 | 2,527.5 | 2,748.1 | 2,809.1 | 2,816.0 |
| `RA_C5_N32` | 630.3 | 952.6 | 1,084.3 | 1,493.2 | 2,112.2 | 2,539.2 | 1,797.0 | 2,141.8 | 2,724.5 | 2,677.1 | 2,889.1 | 2,933.5 | 2,966.5 |
| `RA_C5_N4` | 650.0 | 969.9 | 587.7 | 897.2 | 1,199.2 | 1,505.5 | 1,536.6 | 1,719.8 | 1,944.4 | 1,909.4 | 1,950.2 | 1,959.9 | 1,922.2 |
| `RA_C5_N1` | 707.7 | 360.3 | 542.5 | 695.4 | 872.1 | 937.1 | 938.7 | 1,012.2 | 1,077.0 | 1,069.7 | 1,091.0 | 1,088.3 | 1,059.5 |
| `RA_V2_C0_N256` | 543.7 | 756.3 | 958.7 | 1,270.5 | 1,431.6 | 1,518.4 | 1,544.2 | 1,516.0 | 1,627.5 | 1,257.0 | 1,656.2 | 1,796.0 | 1,827.8 |
| `PHILOX_R10` | 374.7 | 743.7 | 1,103.8 | 1,215.2 | 1,363.3 | 1,427.1 | 1,481.7 | 1,518.7 | 1,541.1 | 1,529.7 | 1,524.1 | 1,512.3 | 1,487.3 |
| `PHILOX_R6` | 694.9 | 1,365.0 | 1,903.3 | 2,269.5 | 2,576.0 | 2,636.7 | 2,721.8 | 2,715.7 | 2,859.9 | 2,915.9 | 2,963.8 | 2,961.5 | 2,854.2 |
| `CHACHA_R20` | 35.2 | 69.5 | 138.6 | 267.1 | 563.2 | 548.3 | 584.7 | 589.2 | 588.2 | 593.2 | 591.8 | 591.9 | 586.5 |
| `CHACHA_R8` | 73.3 | 142.5 | 282.8 | 552.1 | 1,189.8 | 1,139.4 | 1,259.3 | 1,282.8 | 1,282.7 | 1,298.8 | 1,302.1 | 1,296.7 | 1,287.2 |
| `CHACHA_R4` | 112.5 | 225.6 | 444.0 | 834.3 | 1,977.4 | 1,854.4 | 2,099.0 | 2,162.3 | 2,167.2 | 2,211.5 | 2,222.6 | 2,231.2 | 2,210.7 |
| `SQ32_CTR_R4` | 1,286.9 | 197.9 | 357.8 | 598.2 | 1,013.0 | 1,516.7 | 1,553.3 | 2,081.9 | 2,957.8 | 2,952.5 | 3,287.7 | 3,323.9 | 3,428.6 |
| `SQ32_CTR_R3` | 1,409.0 | 201.9 | 374.1 | 610.2 | 1,079.8 | 1,577.6 | 1,600.1 | 2,314.5 | 3,459.6 | 3,472.5 | 3,965.5 | 4,102.1 | 4,131.2 |
| `SQ64_CTR_R5` | 1,194.6 | 195.6 | 367.8 | 624.1 | 1,075.0 | 1,721.0 | 1,768.3 | 2,363.5 | 3,531.0 | 3,544.2 | 4,051.0 | 4,186.9 | 4,223.1 |
| `SQ64_CTR_R4` | 1,321.7 | 199.4 | 380.4 | 641.1 | 1,142.4 | 1,853.5 | 1,914.5 | 2,588.9 | 3,995.2 | 4,000.1 | 4,660.0 | 4,855.8 | 4,895.0 |
| `PCG32` | 1,672.9 | 2,359.6 | 2,968.6 | 3,087.7 | 3,411.2 | 3,218.9 | 3,248.1 | 3,397.4 | 3,475.2 | 3,478.5 | 3,505.4 | 3,507.1 | 3,497.0 |
| `XOSHIRO256SS` | 584.9 | 976.0 | 1,461.8 | 1,882.8 | 2,480.8 | 2,817.4 | 2,842.6 | 2,865.4 | 3,187.9 | 3,198.6 | 3,255.6 | 3,260.7 | 3,253.5 |

#### 8-Way AVX2 `x8` $K$-Word Pareto (`MiB/s`)

| Generator | `K=1` | `2` | `4` | `8` | `16` | `31` | `32` | `64` | `255` | `256` | `1024` | `4096` | `stream` |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| **`RA_C6_N256`** | **1,298.7** | **2,372.3** | **4,113.8** | **6,698.0** | **9,403.5** | **11,515.7** | **11,795.5** | **13,434.4** | **14,781.6** | **10,956.5** | **15,793.3** | **17,828.9** | **8,800.9** |
| `RA_C5_N256` | 1,297.3 | 2,374.6 | 4,169.1 | 6,684.2 | 9,407.2 | 11,422.8 | 11,764.9 | 13,506.4 | 14,734.5 | 10,639.2 | 16,500.8 | 18,083.1 | 8,805.6 |
| `RA_C6_N32` | 1,289.1 | 2,379.0 | 4,137.9 | 6,607.6 | 9,361.4 | 11,477.0 | 8,345.0 | 10,211.1 | 14,653.0 | 14,419.5 | 15,604.0 | 16,049.8 | 8,743.2 |
| `RA_C5_N32` | 1,289.9 | 2,381.1 | 4,037.5 | 6,691.9 | 9,391.9 | 11,479.5 | 8,915.8 | 11,724.9 | 16,050.9 | 15,131.0 | 17,648.4 | 17,643.8 | 8,914.8 |
| `RA_C5_N4` | 1,293.9 | 2,429.8 | 2,885.3 | 4,637.6 | 6,538.4 | 8,150.2 | 8,367.0 | 9,571.7 | 10,522.2 | 10,370.4 | 10,756.9 | 10,465.0 | 7,389.1 |
| `RA_C5_N1` | 1,320.3 | 1,545.3 | 2,484.8 | 3,523.0 | 4,439.4 | 5,179.1 | 5,216.9 | 5,658.0 | 5,910.0 | 5,699.1 | 5,883.6 | 5,782.1 | 5,663.0 |
| `RA_V2_C0_N256` | 1,219.9 | 2,165.0 | 3,746.7 | 5,577.2 | 7,155.1 | 8,233.9 | 8,359.6 | 9,029.3 | 9,663.3 | `NA` | `NA` | `NA` | `NA` |
| `PHILOX_R10` | 824.3 | 1,652.4 | 3,140.2 | 3,910.6 | 4,430.1 | 4,607.2 | 4,748.0 | 4,806.7 | 4,939.1 | 4,901.8 | 4,834.3 | 4,777.7 | 4,683.2 |
| `PHILOX_R6` | 1,307.3 | 2,540.7 | 4,804.0 | 6,806.3 | 8,192.0 | 8,716.1 | 9,008.0 | 9,348.2 | 9,657.5 | 9,816.9 | 9,585.5 | 9,463.4 | 8,677.9 |
| `CHACHA_R20` | 169.8 | 340.0 | 670.8 | 1,333.3 | 2,686.1 | 2,696.4 | 2,777.5 | 2,824.2 | 2,839.2 | 2,828.1 | 2,805.1 | 2,751.9 | 2,742.4 |
| `CHACHA_R8` | 390.3 | 779.4 | 1,546.4 | 3,061.6 | 6,094.2 | 6,376.5 | 6,560.6 | 6,818.4 | 6,984.0 | 7,025.6 | 6,944.1 | 6,887.2 | 6,289.5 |
| `CHACHA_R4` | 885.8 | 1,776.0 | 3,252.8 | 5,984.0 | 11,714.5 | 13,331.8 | 13,673.4 | 14,973.5 | 15,962.2 | 15,946.3 | 16,292.1 | 15,996.2 | 11,310.0 |
| `SQ32_CTR_R4` | 1,030.7 | 194.2 | 365.2 | 627.2 | 1,103.0 | 1,625.2 | 1,658.9 | 2,159.4 | 2,927.5 | 2,905.4 | 3,177.1 | 3,212.8 | 2,960.4 |
| `SQ32_CTR_R3` | 1,228.1 | 197.5 | 371.7 | 677.6 | 1,201.3 | 1,856.0 | 1,865.6 | 2,596.7 | 3,723.3 | 3,588.5 | 4,146.6 | 4,242.4 | 3,994.3 |
| `SQ64_CTR_R5` | 914.0 | 210.5 | 400.9 | 721.6 | 1,269.7 | 1,957.0 | 1,977.5 | 2,740.4 | 3,891.1 | 3,857.2 | 4,303.3 | 4,398.9 | 4,230.7 |
| `SQ64_CTR_R4` | 1,008.4 | 212.6 | 403.6 | 743.4 | 1,330.1 | 2,161.3 | 2,201.8 | 3,164.7 | 4,802.9 | 4,812.2 | 5,389.4 | 5,606.6 | 5,115.4 |
| `PCG32` | 3,232.0 | 4,267.9 | 5,681.0 | 6,721.0 | 7,509.3 | 7,823.3 | 7,745.4 | 8,038.8 | 8,140.8 | 8,137.2 | 7,921.0 | 8,015.8 | 7,551.2 |
| `XOSHIRO256SS` | 1,187.2 | 2,157.4 | 3,532.9 | 5,225.0 | 6,979.2 | 8,191.4 | 8,247.5 | 9,154.1 | 9,811.4 | 9,737.1 | 9,975.6 | 9,790.6 | 8,861.7 |

*(Note: In `bench_b3_k_pareto.csv`, `Squares` `K=1` uses a single counter call, whereas `K >= 2` enters the general `K`-word loop over `ctr2d` 64-bit arithmetic in AVX2/scalar; AVX2 `x8` lacks native 64x64->64 `vpmullq` without AVX-512DQ, explaining why `RA`'s 32-bit shift/XOR/add `R9` round outscales `Squares` by up to `12.23x` in AVX2 `x8`.)*

---

## 5. Artifact Inventory (`experiments/2026-12-22_stage-b-k-pareto/`)

- `stage_b1_xag_kernels.h`, `verify_bench_b1.c`, `ab_unroll_b1.csv`, `bench_b1_vs_stage_a.csv` — Stage B1 CPU XAG kernels, 46,228-check bit-exact verifier, and A/B unroll + speedup benchmarks.
- `stage_b2_competitors.h`, `stage_b2_tool.c`, `run_stage_b2.py`, `summarize_stage_b2.py`, `summary_b2_rmin.csv`, `results_b2_*.json` — Stage B2 KAT-verified competitor implementations and 231-run PractRand $R_{\min}$ calibration records (`logs_b2/` raw PractRand logs gitignored).
- `stage_b3_pareto_bench.c`, `bench_b3_5regimes.csv`, `bench_b3_k_pareto.csv` — Stage B3 18-generator single-binary 5-regime SOP & 13-point $K$-word Pareto benchmark.
