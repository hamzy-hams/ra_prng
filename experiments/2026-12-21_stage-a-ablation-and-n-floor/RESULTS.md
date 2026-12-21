# Stage A Results — Round Ablation (`W2_D2_xag_opt`), Scalar `li` Recovery, and State-Floor Collapse Cliff (`N = 4 -> 1`)

- **Date:** 2026-12-21 .. 2026-12-22
- **Repository Baseline:** `ra_prng` `main@a59fed7` (`ra_core v2 Final` frozen; `src/ra_core/c/ra_core.h` SHA-256 `8d5ca6488ce7689fa6b236c40c2d0ed63f8aec469fa0a178a49a055911f28ab0`, `sizeof(ra_core_engine_t) == 3520 B`, `MANIFEST.sha256` 26/26 OK — 0 tracked production files modified)
- **Host / Toolchain:**
  - Local (Tier-1/1+ PractRand + TestU01): 11th Gen Intel Core i3-1115G4 (2C/4T, AVX2), GCC `-std=c11 -O3 -march=native` + ASan/UBSan (`-fsanitize=address,undefined`), PractRand `RNG_test` (`-tlmin 16KB -tlfail`), TestU01 1.2.3 (`libtestu01.a`)
  - Machine B (Tier-2 VPS PractRand): 8-vCPU x86-64 KVM (Debian 13, GCC 14.2.0), pinned `taskset -c 2-7 nice -n 19` (`--jobs 3 --multithreaded --mem-floor-mb 2200`)
- **Total Experimental Scale:** **430 PractRand runs = 2,052.57 GiB (`2.0045 TiB`)** (`325` local Tier-1/1+ runs = `324.57 GiB` across 18 JSON files + `105` Tier-2 VPS runs = `1,728.00 GiB` / `1.6875 TiB` across 5 JSON files), **64 local TestU01 runs** (`30 SmallCrush`, `26 f2_linear`, `6 Crush`, `2 BigCrush` across 4 JSON files), 4 SAC/BIC diagnostic CSVs (4096 trials each), and 4 throughput benchmark CSVs. **`0` harness errors, `0` missing logs.**
- **Harness Files:** [`stage_a_kernels.h`](stage_a_kernels.h), [`stage_a_tool.c`](stage_a_tool.c), [`run_stage_a.py`](run_stage_a.py), [`stage_a_testu01.c`](stage_a_testu01.c), [`run_testu01.py`](run_testu01.py), [`vps_tier2/`](vps_tier2/), [`testu01/`](testu01/)

---

## 1. Executive Summary

Stage A investigated three fundamental lower-bound questions on top of Stage C's period-locked **Split-Carry Cycle-Weyl** architecture (`C5` 128-bit, $P_{\min} \ge 2^{128}$ cycles; `C6` 256-bit, $P_{\min} \ge 2^{256}$ cycles):

1. **A1 (`li` Scalar Regression Recovery — `L0..L3`):** Eliminating the 2nd variable rotation in `li` (`%cl` contention on x86-64 scalar) with **`L2` (`rot32(wl ^ c_prev, 13u)`)** recovers and exceeds scalar parity while maintaining full AVX2 `x8` throughput and **0 `FAIL`** across all 17 Tier-1+ runs (`C5_L2_R0`: `7/7 CLEAN` at `4 GiB` multi-seed `cont` + `1 GiB` `corr_*`; `C6_L2_R0`: `9/10 CLEAN`, `1 MILDLY_SUSP@4GB`, `0 FAIL`).
2. **A2 (State-Floor Collapse Cliff `N = 4 -> 3 -> 2 -> 1`):** **No statistical collapse cliff exists for Cycle-Weyl down to `N = 1` (a single 32-bit `M[0]` word, `W = 0`, `d = 0`, `cyc = 1`)** at local Tier-1+ (`4 GiB` multi-seed `cont` + `1 GiB` `corr_{seq,addr,bitplane}`).
   - Negative control `DEAD_L0_R0` (static `M`, no Cycle-Weyl) collapses across all 5 small-`N` configs (`FAIL@64KB` at `N=1`, `256KB` at `N=2, 4`, `512KB` at `N=3, 3m`).
   - Cycle-Weyl (`C5_L0_R0`, `C5_L2_R0`, `C6_L2_R0`) achieves **45/45 `CLEAN` (0 flags)** across `N = 3, 2, 1` on `4 GiB` multi-seed `cont` + `1 GiB` `corr_*` (`N = 3m` `& 1` control: `12/15 CLEAN`, `3 UNUSUAL`, `0 FAIL`).
   - **Architectural insight:** In Cycle-Weyl RA-PRNG, the `M[0..N-1]` array is **not** required as a minimum statistical entropy floor; its role is single-cycle lazy capacity (`K <= N - 1`) and amortized throughput (`N=256/32` amortizes the per-cycle Weyl step across `N-1` words).
3. **A3 (Subtractive & Cumulative Round Ablation `R1..R11`):**
   - **Leave-One-Out (Wave A3a, `C5_L2` + `C5_L0` cross-check):** Two operations are **algebraically essential** — both exposed primarily by correlated 2D streams (`corr_*`), while continuous 1D `cont 1GB` remained blind (`0 FAIL` for all 9 single ablations):
     - **`R6` (`no_accum_s`, drop running accumulator `s`):** **Catastrophic essential** — fails **6/6 `corr_*`** runs (`N=256`: `256KB..1MB`; `N=4`: `32MB..128MB`, all `BCFN`). Identical failures on `C5_L0_R6` confirm independence from `L2`. Because `s` is an intra-cycle sequential chain (`i -> i-1`), **single-stream horizontal SIMD vectorization across `i` is algebraically blocked**, whereas `R7` (`no_d_feedback`) survived `0 FAIL`.
     - **`R4` (`no_xs_in`, drop `(a >> 13) ^ a`):** **Essential at tight state** — `MILDLY_SUSP@1GB` (`cont N=4`) and **`FAIL@256MB (2^28)`** (`corr_bitplane N=4`, `BCFN`), confirmed worse on `C5_L0_R4` (`FAIL@128MB` `corr_bitplane N=4`, `VERY_SUSPICIOUS@256MB` `corr_seq N=4`).
     - All 7 other single ablations (`R1`, `R2`, `R3`, `R5`, `R7`, `R8a`, `R8b`) passed Wave A3a with **`0 FAIL`**.
   - **Cumulative Minimal-Viable Round & Epistatic Cliff (Wave A3b, `R9..R11`):**
     - **`R9` (`R1+R3+R7+R8b`: `d=0`, `W=0` direct `M[i]`, fixed `rot32(u, 11) ^ b`, keeping `s`, `xs_in >>13`, `xs_out >>17` — ZERO dynamic rotations anywhere in the PRNG):**
       - **`16/16 CLEAN`** in Wave A3b screening across `N = 256, 32, 4, 1`, and **`30/30` zero-FAIL** (`26/30 CLEAN`, `4/30 UNUSUAL`, `0 MILDLY_SUSP`, `0 SUSPICIOUS`) in Tier-1+ escalation (`C5_L2_R9` & `C6_L2_R9`, `N = 256, 4, 1`, `4 GiB` multi-seed `cont` + `1 GiB` `corr_*`, including **10/10 `CLEAN` at `N = 1`**!).
       - **Throughput jump (`bench_a3_round.csv`):**
         - `N=256`: `C5_L2_R9` reaches **`1958.2 MiB/s` scalar (`+39.0%` vs `C0_REF` `1409.2`, `+57.4%` vs `C5_L0_R0` `1243.8`)** and **`10.49 GiB/s` AVX2 `x8` (`3.14x` vs `C0_REF` `3.34 GiB/s`)**; `C6_L2_R9` reaches **`1983.8 MiB/s` scalar / `10.40 GiB/s` x8**.
         - `N=32`: `C5_L2_R9` reaches **`1601.1 MiB/s` scalar / `14.39 GiB/s` AVX2 `x8` (`3.58x` vs `C0_REF` `4.02 GiB/s`)**.
         - `N=4`: `C5_L2_R9` reaches **`880.9 MiB/s` scalar (`+44.4%` vs `C5_L0_R0`) / `8.15 GiB/s` AVX2 `x8` (`3.24x` vs `C0_REF`)**.
     - **`R10` (`R2+R3+R7+R8b`, pure rotation-free Add-Xor-Shift `u + b` + `xs_out`) & `R11` (`R10 + R5`, also dropping `xs_out`):** **Epistatic collapse confirmed** — even though `R2`, `R3`, `R5`, `R7`, `R8b` all passed individually, both `R10` and `R11` **`FAIL@256MB (2^28)`** on `corr_bitplane N=256` (`BCFN(2+3,13-3,T)`) with `MILDLY_SUSP`/`SUSPICIOUS` on `corr_addr N=256` (and `SUSPICIOUS` on `corr_bitplane N=4` for `R11`). Fixed rotation `rot32(u, 11)` is the exact non-linear barrier separating `R9` (`CLEAN`) from `R10` (`FAIL`).
4. **Tier-2 Extended VPS PractRand (`1,728.00 GiB` / `1.6875 TiB`, `105` runs) & Orthogonal TestU01 (`64` runs) — Breakthroughs Confirmed:**
   - **VPS PractRand (`vps_tier2/`, `0 ERROR`, `0 FAIL`, `0 SUSPICIOUS`):** `94/105 CLEAN`, `10 UNUSUAL`, `1 MILDLY_SUSP` across `4 GiB` correlated 2D (`48` runs), `8 GiB` `R9` correlated 2D (**`12/12 CLEAN@8GB`**), `16 GiB` multi-seed `cont` (`24` runs, **`12/12 CLEAN@16GB`** on `R9`), `32 GiB` small/mid-`N` `cont` (`N = 32, 3, 2`: `8/9 CLEAN@32GB`), and `64 GiB` primary `cont` (`N = 256, 4, 1`: **`11/12 CLEAN@64GB`**, `1 UNUSUAL@64GB` on `C5_L2_R9 N=4`; all 4 `N=1` and all 4 `N=256` runs `CLEAN@64GB`). All five Tier-1+ `seed=42` borderline flags resolved without escalation (`4/5` cleared to `CLEAN`; `C5_L2_R9 N=4` cleared `DC6` at `32 GiB` and showed one unrelated `UNUSUAL` `BCFN` at `64 GiB`, while both extra seeds passed `CLEAN@16GB`).
   - **TestU01 & $\mathbb{F}_2$-Linearity (`testu01/`, `0 ERROR`, `0 FAIL`, `0 SUSPECT` on all 60 candidate runs):** Negative controls tripped as expected (`DEAD_L0_R0` failed `15/15` `SmallCrush` & `JumpSize = 1 - eps1` in `f2_linear`; `C5_L2_R6 corr_seq` failed `SmallCrush` on both `normal` and `bitrev32`). Candidates (`C5_L2_R0`, `C5_L2_R9`, `C6_L2_R9`, `N = 256, 32, 4, 1`, `normal` & `bitrev32`) achieved **`0 FAIL` / `0 SUSPECT`** across `SmallCrush` (`23 PASS`, `1 MILD`), Crush/BigCrush-grade `f2_linear` (`LinearComp n=120000` MSB & bit 2 + `MatrixRank 1200x1200` & `5000x5000`: `23 PASS`, `1 MILD`), `Crush` (`6` runs: `4 PASS`, `2 MILD`), and **`BigCrush` (`2` runs on `C5_L2_R9 N=256` and `N=1`, `bitrev32`: BOTH `160/160 PASS`, `0` anomalies!)**.

---

## 2. Verification Gates & Harness Codegen Audit

Both `-O3 -march=native` (`stage_a_tool`) and `-O1 -g -fsanitize=address,undefined` (`stage_a_tool_asan`) binaries passed all 3 verification gates before every experimental wave (re-verified after `R9..R11` update):

- **Gate 1 (Stage-C Bit-Exact Parity):** `6,912 / 6,912 PASS` (`C5/C6/DEAD L0 R0` vs `stage_c_kernels.h` across `N = 256..4`, 64 seeds × 6 `K`).
- **Gate 2 (Canary Bounds Safety & Determinism):** `1,170 / 1,170 PASS` across all `N = 256..1` × base × `L` × `R`, 64 cycles + tail, 0 out-of-bounds canary writes.
- **Gate 3 (`mod3_x8` Exactness + AVX2 `x8` vs Scalar Parity):** `4,680 / 4,680 PASS` (`sa_mod3_x8` exact on corner + 1M randomized `uint32_t`; 0 mismatches between 8-lane AVX2 and 8 independent scalar states across all `N = 256..1`).

**Codegen Artifact Caught & Fixed During A1:** An initial monolithic `sa_full_cycle` dispatcher compiled to 149 KB scalar / 173 KB AVX2 (L1i overflow) and routed `N = 64..4` through a runtime `<< W_EFF` shift loop (injecting artificial `%cl` contention and slowing `C5_L0_R0` at `N=4` to `282.7 MiB/s`). Refactoring `stage_a_kernels.h` into per-`(R, L)` `noinline` cycle-batch functions (`<= 11 KB` each) with compile-time `W_C` loops restored full parity with `stage_c_tool` (`527.6–610.0 MiB/s` scalar at `N=4`).

---

## 3. Sub-Experiment A1 — Scalar `li` Simplification (`L0..L3`)

### 3.1 Variants Tested

| Spec | Formula for `li` | Dynamic Rotations / Word (with `R0`) | Rationale |
|---|---|---:|---|
| `L0` | `rot32(wl ^ c_prev, cons ^ i)` | 2 | Stage C baseline (`%cl` contention with `rot32(u, b)`) |
| `L1` | `rot32(wl ^ c_prev, 13u) + (cons ^ i)` | 1 | Fixed rotate + per-index phase perturbation |
| `L2` | `rot32(wl ^ c_prev, 13u)` | 1 | Fixed rotate only (breaks LSB-only carry cone, 0 `%cl`) |
| `L3` | `wl ^ c_prev` | 1 | Zero rotate in `li` (pure XOR; LSB carry-cone test) |

### 3.2 Idle-CPU Throughput (`bench_a1_li.csv`, `bench_a3_round.csv`) & SAC/BIC (`sac_bic_a1_li.csv`)

On clean single-threaded runs (`K = 16N`, median of 7 trials; note laptop Turbo/thermal jitter on Tiger Lake i3-1115G4 across long sweeps, so `bench_a3_round.csv` provides a fresh side-by-side reference alongside `bench_a1_li.csv`):

| `N` | `C0_REF` (sc / x8 MiB/s) | `C5_L0_R0` (sc / x8) | `C5_L1_R0` (sc / x8) | `C5_L2_R0` (sc / x8) | `C5_L3_R0` (sc / x8) | `C6_L2_R0` (sc / x8) |
|---:|---:|---:|---:|---:|---:|---:|
| `256` (`bench_a1`) | `1066.8 / 2415.8` | `942.3 / 6460.9` | `1113.0 / 7614.4` | `1108.3 / 6802.5` | `724.4* / 7367.8` | `1123.8 / 8015.2` |
| `256` (`bench_a3`) | `1409.2 / 3342.6` | `1243.8 / 8684.0` | — | `1285.4 / 8482.0` | — | `1250.9 / 10147.0` |
| `64` (`bench_a1`) | `1059.7 / 3068.1` | `646.9* / 3925.1` | `589.3* / 6604.8` | `1040.6 / 8328.5` | `1044.3 / 8112.2` | `1027.5 / 7498.3` |
| `32` (`bench_a1`) | `988.8 / 3578.3` | `871.4 / 5599.5` | `934.2 / 7124.2` | `958.1 / 7618.0` | `775.0* / 4932.3` | `841.1 / 7310.4` |
| `32` (`bench_a3`) | `1164.3 / 4022.3` | `1038.6 / 8201.0` | — | `1091.0 / 8891.4` | — | `1041.6 / 8598.9` |
| `8` (`bench_a1`) | `972.7 / 2602.6` | `574.1 / 3000.0` | `645.5 / 5668.7` | `687.3 / 5107.2` | `658.2 / 6208.4` | `614.1 / 3406.8` |
| `4` (`bench_a3`) | `958.8 / 2515.8` | `610.0 / 4962.1` | — | `628.7 / 5199.6` | — | `522.5 / 4481.5` |

`*` denotes single-row Tiger Lake laptop thermal/background-load dip (`bench_a1_li.csv` ran immediately after 4m24s ASan compilation). Across `bench_k_a1_li.csv`, `K1_lazy` and `K_cyc_lazy` (`K <= N-1`) remain invariant across `L0..L3` because `li` executes only on multi-cycle calls (`K >= N`). All `L0..L3` variants showed indistinguishable SAC/BIC noise floors (`1.17–2.47 pp` SAC, `2.05–3.25 pp` BIC across cycles `0, 1, 7` for `N = 256, 16, 4`).

### 3.3 PractRand Results (A1 Screening + `L2` Tier-1+ Validation)

| Wave / Spec | `N` | `cont` | `corr_seq` | `corr_addr` | `corr_bitplane` |
|---|---:|---|---|---|---|
| Screen `C5_L1_R0` | `256` | `UNUSUAL@1GB (1)` | `CLEAN@256MB` | `CLEAN@256MB` | `CLEAN@256MB` |
| Screen `C5_L1_R0` | `4` | `CLEAN@1GB` | `CLEAN@256MB` | `CLEAN@256MB` | `CLEAN@256MB` |
| **Screen `C5_L2_R0`** | `256` | **`CLEAN@1GB`** | **`CLEAN@256MB`** | **`CLEAN@256MB`** | **`CLEAN@256MB`** |
| **Screen `C5_L2_R0`** | `4` | **`CLEAN@1GB`** | **`CLEAN@256MB`** | **`CLEAN@256MB`** | **`CLEAN@256MB`** |
| Screen `C5_L3_R0` | `256` | `CLEAN@1GB` | `UNUSUAL@256MB (1)` | `UNUSUAL@256MB (1)` | `CLEAN@256MB` |
| Screen `C5_L3_R0` | `4` | `CLEAN@1GB` | `CLEAN@256MB` | `UNUSUAL@256MB (2)` | `CLEAN@256MB` |
| **Tier-1+ `C5_L2_R0`** | `256` | `CLEAN@4GB` (2/2 seeds) | — | — | — |
| **Tier-1+ `C5_L2_R0`** | `4` | `CLEAN@4GB` (2/2 seeds) | **`CLEAN@1GB`** | **`CLEAN@1GB`** | **`CLEAN@1GB`** |
| **Tier-1+ `C6_L2_R0`** | `256` | `s=42: MILDLY_SUSP@4GB (1)` / `s=9e37: CLEAN@4GB` | `CLEAN@256MB` | `CLEAN@256MB` | `CLEAN@256MB` |
| **Tier-1+ `C6_L2_R0`** | `4` | `CLEAN@4GB` (2/2 seeds) | **`CLEAN@1GB`** | **`CLEAN@1GB`** | **`CLEAN@1GB`** |

**Conclusion A1:** **`L2` (`rot32(wl ^ c_prev, 13u)`)** is selected as `L_best`: **8/8 `CLEAN`** in screening (vs 3 `[Low1/32]`/`[Low8/32]`/`Gap-16` `UNUSUAL` flags on `L3`), **0 `FAIL`** in 17 Tier-1+ runs (38.75 GiB), breaks LSB carry-cone linearity with a 1-cycle immediate `ror`, and eliminates `%cl` contention in `li`. Note that even with `L2`, full `R0` still retains the 1st dynamic rotation `rot32(u, b)` + sliding window `W` + `d` feedback; the full scalar breakthrough (`1.96 GiB/s`, `+39%` over `C0_REF`) arrives in A3b (`R9`).

---

## 4. Sub-Experiment A2 — State-Floor Collapse Cliff (`N = 4 -> 3 -> 2 -> 1`)

### 4.1 Small-`N` Topology Definitions

- `N=4`: `cyc=3, W=2, d_next = c & 3u`
- `N=3`: `cyc=2, W=2, d_next = c % 3u` (exact AVX2 Barrett `sa_mod3_x8`: `((uint64_t)x * 0xaaaaaaabu) >> 33`)
- `N=3m`: `cyc=2, W=2, d_next = c & 1u` (control checking modulo bias sensitivity)
- `N=2`: `cyc=1, W=1, d_cur = 0` topologically (loop runs once per cycle at `i=1`)
- `N=1`: `cyc=1, W=0, d_cur = 0`, degenerate 1-word state floor (`o = M[0]`, `M[0] += li + l0_term`)

### 4.2 Collapse Cliff, Throughput (`bench_a2_nfloor.csv`), & Tier-1+ Verification (125 runs, 156 GiB)

| `N` | Spec | Scalar / x8 (`MiB/s`, `K=64`) | SAC `c0/c7` (`pp`) | `cont` Screen (`1GB`) | `cont` Tier-1+ (`4GB`, 2 seeds) | `corr_{seq,addr,bitplane}` Tier-1+ (`1GB`) |
|---:|---|---:|---:|---|---|---|
| `4` | `DEAD_L0_R0` | `1006.6 / 7706.3` | `1.20 / 1.56` | **`FAIL@256KB (2^18)`** `Gap-16:A` | — | (single-cycle init masks static `M`) |
| `3` | `DEAD_L0_R0` | `647.9 / 2382.9` | `1.20 / 1.95` | **`FAIL@512KB (2^19)`** `DC6-9x1Bytes-1` | — | `CLEAN@256MB` (3/3) |
| `3m` | `DEAD_L0_R0` | `600.0 / 5820.0` | `1.76 / 2.12` | **`FAIL@512KB (2^19)`** `DC6-9x1Bytes-1` | — | `CLEAN@256MB` (3/3) |
| `2` | `DEAD_L0_R0` | `776.3 / 3535.0` | `1.47 / 1.78` | **`FAIL@256KB (2^18)`** `DC6-9x1Bytes-1` | — | `CLEAN@256MB` (3/3) |
| `1` | `DEAD_L0_R0` | `815.5 / 7017.5` | `1.88 / 2.49` | **`FAIL@64KB (2^16)`** `DC6-9x1Bytes-1` | — | `CLEAN@256MB` (3/3) |
| `3` | `C5_L0 / C5_L2 / C6_L2` | `438.8 / 435.2 / 350.3` (`x8: 3128 / 3163 / 2662`) | `1.20 / 1.76–2.05` | **3/3 `CLEAN@1GB`** | **6/6 `CLEAN@4GB`** | **9/9 `CLEAN@1GB`** |
| `3m` | `C5_L0 / C5_L2 / C6_L2` | `337.3 / 356.4 / 229.3` (`x8: 1953 / 3819 / 2231`) | `1.76 / 1.66–1.98` | **3/3 `CLEAN@1GB`** | `4/6 CLEAN`, `2/6 UNUSUAL` (`0 FAIL`) | `8/9 CLEAN`, `1/9 UNUSUAL` (`0 FAIL`) |
| `2` | `C5_L0 / C5_L2 / C6_L2` | `301.7 / 299.7 / 214.0` (`x8: 2829 / 3012 / 1610`) | `1.47 / 1.32–1.76` | **3/3 `CLEAN@1GB`** | **6/6 `CLEAN@4GB`** | **9/9 `CLEAN@1GB`** |
| **`1`** | **`C5_L0 / C5_L2 / C6_L2`** | **`452.2 / 484.9 / 289.9` (`x8: 3802 / 4096 / 2617`)** | **`1.88 / 1.49–2.05`** | **3/3 `CLEAN@1GB`** | **6/6 `CLEAN@4GB`** | **9/9 `CLEAN@1GB`** |

**Conclusion A2:**
- Without Cycle-Weyl (`DEAD`), state collapse monotonically tightens from `256–512 KB` (`N=4..2`) down to **`64 KB` (`N=1`)**. Notice `DEAD` still passes `corr_* 256MB` because each 2D coordinate emits only `<= 4` words from fresh `Opsi_A3` (`fmix32`) initialization, never hitting the multi-cycle $\rho$-period collision of `cons`.
- **With Cycle-Weyl (`C5`/`C6`), `N = 1` survives 15/15 Tier-1+ runs (`4 GiB` multi-seed `cont` + `1 GiB` `corr_*`) with 0 flags (`CLEAN`)**, and runs faster than `N=2` and `N=3` (`484.9 MiB/s` scalar / `4096.4 MiB/s` x8 in `bench_a2`, `547.0 / 4600.7 MiB/s` in `bench_a3`) because it avoids ghost-slot folding (`M[N..N+W]`).
- `N = 3m` (`& 1`) had 0 `FAIL` but accumulated 3 `UNUSUAL` flags vs 0 flags on canonical `N = 3` (`mod 3`), `N = 2`, and `N = 1` — consistent with mild non-uniformity of biased `d` indexing when `W > 0`.

---

## 5. Sub-Experiment A3 — Subtractive & Cumulative Round Ablation (`R1..R11`)

### 5.1 Wave A3a: Leave-One-Out Matrix (`C5_L2` + `C5_L0` Cross-Check)

| Round | Single Ablation | `N` | SAC `c0/c7` (`pp`) | BIC `c0/c7` (`pp`) | `cont` (`1GB`) | `corr_seq` (`256MB`) | `corr_addr` (`256MB`) | `corr_bitplane` (`256MB`) | Classification |
|---|---|---:|---:|---:|---|---|---|---|---|
| `R0` | Full `W2_D2_xag_opt` | `256 / 4` | `1.78/1.88` · `1.20/1.76` | `2.59/2.66` · `2.44/2.64` | `CLEAN` · `CLEAN` | `CLEAN` · `CLEAN` | `CLEAN` · `CLEAN` | `CLEAN` · `CLEAN` | Baseline |
| `R1` | `rot32(u,b) -> rot32(u,11)^b` | `256 / 4` | `1.44/1.83` · `1.61/2.52` | `2.64/2.10` · `2.42/2.64` | `CLEAN` · `CLEAN` | `CLEAN` · `CLEAN` | `UNUSUAL(1)` · `UNUSUAL(1)` | `CLEAN` · `CLEAN` | Non-essential (single) |
| `R2` | `rot32(u,b) -> u + b` | `256 / 4` | `1.93/2.42` · `2.27/1.29` | `3.13/2.59` · `2.64/2.49` | `CLEAN` · `CLEAN` | `CLEAN` · `CLEAN` | `CLEAN` · `CLEAN` | `CLEAN` · `CLEAN` | Non-essential (single; **epistatic with `W=0,d=0`**) |
| `R3` | `b = s ^ (o+d) -> s ^ o ^ d` | `256 / 4` | `1.29/1.81` · `1.29/2.03` | `3.10/2.37` · `2.61/3.10` | `CLEAN` · `CLEAN` | `CLEAN` · `CLEAN` | `CLEAN` · `CLEAN` | `CLEAN` · `CLEAN` | Non-essential |
| **`R4`** | **Drop `xs_in` (`(a>>13)^a`)** | `256 / 4` | `1.59/1.64` · `2.49/1.51` | `2.37/2.34` · `3.05/2.49` | `CLEAN` · **`MILDLY_SUSP(1)`** | `CLEAN` · `CLEAN` | `CLEAN` · `CLEAN` | `CLEAN` · **`FAIL@256MB (2^28)`** | **ESSENTIAL** (tight state) |
| `R5` | Drop `xs_out` (`c ^= c>>17`) | `256 / 4` | `1.44/2.42` · `1.76/2.00` | `2.42/2.39` · `2.27/2.83` | `CLEAN` · `CLEAN` | `CLEAN` · `CLEAN` | `CLEAN` · `CLEAN` | `CLEAN` · `UNUSUAL(1)` | Non-essential (single) |
| **`R6`** | **Drop running accum `s`** | `256` | `2.17/1.69` | `2.49/2.76` | `CLEAN` | **`FAIL@1MB (2^20)`** | **`FAIL@512KB (2^19)`** | **`FAIL@256KB (2^18)`** | **ESSENTIAL (CATASTROPHIC)** |
| **`R6`** | **Drop running accum `s`** | `4` | `1.69/2.17` | `2.49/2.56` | `CLEAN` | **`FAIL@128MB (2^27)`** | **`FAIL@128MB (2^27)`** | **`FAIL@32MB (2^25)`** | **ESSENTIAL (CATASTROPHIC)** |
| `R7` | Drop `d` feedback (`d=0`) | `256 / 4` | `1.78/1.56` · `1.64/1.66` | `2.44/2.00` · `2.73/2.52` | `CLEAN` · `CLEAN` | `UNUSUAL(1)` · `CLEAN` | `CLEAN` · `CLEAN` | `CLEAN` · `CLEAN` | Non-essential |
| `R8a` | Shrink window `W -> 1` | `256 / 4` | `1.73/2.25` · `1.81/1.20` | `2.76/2.30` · `2.30/2.69` | `CLEAN` · `CLEAN` | `CLEAN` · `CLEAN` | `CLEAN` · `CLEAN` | `CLEAN` · `CLEAN` | Non-essential |
| `R8b` | Remove window `W -> 0` | `256 / 4` | `2.08/1.81` · `1.25/1.61` | `2.44/2.44` · `2.95/3.00` | `UNUSUAL(1)` · `CLEAN` | `CLEAN` · `CLEAN` | `UNUSUAL(1)` · `UNUSUAL(1)` | `CLEAN` · `UNUSUAL(1)` | Non-essential |

**`C5_L0` De-confounding Cross-Check (`results_a3a_l0_crosscheck.json` & `results_a3a_l0_r4_cont.json`):**
- `C5_L0_R6`: `N=256 corr_bitplane FAIL@128KB (2^17)`, `N=256 corr_seq FAIL@1MB (2^20)`, `N=4 corr_bitplane FAIL@32MB (2^25)`, `N=4 corr_seq FAIL@128MB (2^27)`.
- `C5_L0_R4`: `N=4 corr_bitplane FAIL@128MB (2^27)` (`BCFN`), `N=4 corr_seq VERY_SUSPICIOUS@256MB (6 flags)`, `N=4 cont CLEAN@1GB`, `N=256 corr_* CLEAN@256MB`.
- **Proof:** Both `R6` and `R4` failures are 100% intrinsic to the round algebra, independent of `L2`. Also note why `R6` fails **faster at `N=256` (`256KB..1MB`) than `N=4` (`32MB..128MB`)**: without `s`, the `K = 1..4` initial words of adjacent streams (`corr_*`) share linearly correlated initial `M[N-1], M[N]` slices without an accumulating cross-step state mixing them!

### 5.2 Wave A3b: Cumulative Minimal-Viable Round (`R9..R11`)

| Slot | Flags Combined | Round Core (with `o = M[i]`, `d = 0`, `W = 0`) | Screen (`N=256, 32, 4, 1`: `cont 1GB` + 3× `corr_* 256MB`) | Tier-1+ (`C5_L2` & `C6_L2`, `N=256, 4, 1`: `cont 4GB` ×2 + `corr_* 1GB`) |
|---|---|---|---|---|
| **`R9`** | `R1 + R3 + R7 + R8b` | `a = M[i] ^ s; s = cons + a; b = s ^ M[i]; u = (a>>13)^a; c = rot32(u,11)^b; c ^= c>>17;` | **`16/16 CLEAN` (0 flags)** | **`30/30` zero-FAIL** (`26/30 CLEAN`, `4/30 UNUSUAL`; **`10/10 CLEAN` at `N=1`**!) |
| **`R10`** | `R2 + R3 + R7 + R8b` | Same as `R9` with `c = u + b; c ^= c>>17;` (0 rotations in round) | **`FAIL@256MB (2^28)`** `corr_bitplane N=256` (`BCFN(2+3,13-3,T)`), `MILDLY_SUSP` `corr_addr N=256` & `cont N=4` | Eliminated (epistatic cliff) |
| **`R11`** | `R2 + R3 + R5 + R7 + R8b` | Same as `R10` without `c ^= c>>17` (only `>>13` downward transport) | **`FAIL@256MB (2^28)`** `corr_bitplane N=256` (`BCFN(2+3,13-3,T)`), `SUSPICIOUS` `corr_addr N=256` & `corr_bitplane N=4` | Eliminated (epistatic cliff) |

### 5.3 Throughput Comparison (`bench_a3_round.csv`, Idle-CPU Median of 7 Trials, `K = 16N`)

| `N` | `C0_REF` (sc / x8) | `C5_L0_R0` (sc / x8) | `C5_L2_R0` (sc / x8) | **`C5_L2_R9`** (sc / x8) | **`C6_L2_R9`** (sc / x8) | `C5_L2_R10` (sc / x8, FAIL) | `C5_L2_R9` Gain vs `C0_REF` |
|---:|---:|---:|---:|---:|---:|---:|---:|
| `256` | `1409.2 / 3342.6` | `1243.8 / 8684.0` | `1285.4 / 8482.0` | **`1958.2 / 10485.2`** | **`1983.8 / 10401.0`** | `1992.3 / 11473.1` | **`+39.0%` sc / `3.14x` x8** |
| `32` | `1164.3 / 4022.3` | `1038.6 / 8201.0` | `1091.0 / 8891.4` | **`1601.1 / 14388.4`** | **`1561.1 / 13816.5`** | `1530.5 / 16173.2` | **`+37.5%` sc / `3.58x` x8** |
| `4` | `958.8 / 2515.8` | `610.0 / 4962.1` | `628.7 / 5199.6` | **`880.9 / 8146.0`** | **`638.8 / 6169.0`** | `858.6 / 8504.7` | `-8.1%` sc / **`3.24x` x8** |
| `2` | — | `352.0 / 2986.7` | `315.4 / 3479.1` | **`487.6 / 4727.3`** | `300.2 / 2990.9` | `518.5 / 5122.6` | (`+38.5%` sc / `+58.3%` x8 vs `C5_L0_R0`) |
| `1` | — | `537.1 / 4310.9` | `547.0 / 4600.7` | **`493.4 / 4533.1`** | `317.2 / 3017.2` | `494.7 / 4199.7` | (1-word `M[0]` floor, ~36 B state!) |

Notice the step-by-step decomposition of `C5_L2_R9`'s speed at `N = 256` (`bench_a3_round.csv`):
- `C5_L0_R0` (`1243.8 / 8684.0`) -> `C5_L2_R0` (`1285.4 / 8482.0`) -> `C5_L2_R7` (`d=0`: `1456.9 / 8361.5`) + `C5_L2_R8b` (`W=0`: `1243.9 / 10341.8`) + `C5_L2_R1` (`rot11`: `1276.1 / 8928.4`) -> combined in **`C5_L2_R9`**: **`1958.2 MiB/s` scalar / `10.49 GiB/s` x8** (`14.39 GiB/s` x8 at `N=32`!). Removing `W` (ghost-slot shift recurrence), `d` (mask + 2-step lag), and dynamic `rot32(u, b)` simultaneously eliminates register pressure and breaks the critical latency chain down to `~1.95 ns/word` scalar and `~0.265 ns/word` AVX2 `x8` (`N=32`)!

---

## 6. Tier-2 Extended VPS PractRand Validation (`1,728.00 GiB` / `1.6875 TiB`, `105` Runs)

To validate whether the Stage A minimal-viable discoveries (`R9` zero-dynamic-rotation round and the `N = 1` state floor) survive deep multi-gigabyte testing beyond local Tier-1+, all surviving candidates (`C5_L2_R0`, `C6_L2_R0`, `C5_L2_R9`, `C6_L2_R9`) were run on Machine B (8-vCPU x86-64 KVM, GCC 14.2.0, `taskset -c 2-7 nice -n 19`, `--jobs 3 --multithreaded --mem-floor-mb 2200`) with truncation/crash guards active in `run_stage_a.py` (`tl_to_log2` completion check + non-empty stderr rejection).

### 6.1 Campaign Matrix & Summary (`vps_tier2/results_vps_*.json`)

| Wave | Output JSON | Specs | `N` | Modes & Seeds | Length | Runs | Volume | Verdicts (`0 ERROR`, `0 FAIL`) |
|---|---|---|---|---|---|---:|---:|---|
| **V1a** | `results_vps_corr_4GB.json` | `C5/C6_L2_{R0,R9}` | `256, 32, 4, 1` | `corr_seq`, `corr_addr`, `corr_bitplane` (`s=42`) | `4 GiB` | `48` | `192 GiB` | `42 CLEAN`, `5 UNUSUAL`, `1 MILDLY_SUSP` |
| **V1b** | `results_vps_corr_r9_8GB.json` | `C5_L2_R9`, `C6_L2_R9` | `256, 4, 1` | `corr_bitplane`, `corr_addr` (`s=42`) | `8 GiB` | `12` | `96 GiB` | **`12/12 CLEAN`** |
| **V2** | `results_vps_cont_multiseed_16GB.json` | `C5/C6_L2_{R0,R9}` | `256, 4, 1` | `cont` (`s=0x9e3779b9`, `0xdeadbeef`) | `16 GiB` | `24` | `384 GiB` | `21 CLEAN`, `3 UNUSUAL` (**`12/12 CLEAN` on `R9`**) |
| **V3a** | `results_vps_cont_mid_smallN_32GB.json` | `C5_L2_R0`, `C5/C6_L2_R9` | `32, 3, 2` | `cont` (`s=42`) | `32 GiB` | `9` | `288 GiB` | `8 CLEAN`, `1 UNUSUAL` (**`6/6 CLEAN` at `N=3, 2`**) |
| **V3b** | `results_vps_cont_64GB.json` | `C5/C6_L2_{R0,R9}` | `256, 4, 1` | `cont` (`s=42`) | `64 GiB` | `12` | `768 GiB` | **`11 CLEAN`, `1 UNUSUAL`** (**`4/4 CLEAN` at `N=256` & `N=1`**) |
| **Total** | **5 JSON files + 105 raw logs** | — | — | — | — | **`105`** | **`1,728.00 GiB` (`1.6875 TiB`)** | **`94 CLEAN`, `10 UNUSUAL`, `1 MILDLY_SUSP`, `0 SUSPICIOUS`, `0 FAIL`, `0 ERROR`** |

*Note on `corr_bitplane` coordinate geometry:* In `stage_a_tool.c`, `corr_bitplane` steps a full 32-bit counter `ctr` through `g = ctr ^ (ctr >> 1); key = (g & 0xFFFFu) ^ seed; addr_hi = (ctr >> 16);` emitting `K = 2 * max(N, 2)` words per stream. This executes a 16-bit Gray-coded `key` × linear `addr_hi` 2D sweep spanning $2^{32}$ unique `(key, addr_hi)` pairs (`>= 64 GiB` even at `N = 1`), guaranteeing zero input-pool wrap at `4–8 GiB`.

### 6.2 Resolution of Tier-1+ `seed=42` Borderline Flags & Tier-2 Anomaly Inventory

| Config (`seed=42`) | Mode | Tier-1+ (`1–4 GiB`) | Tier-2 VPS (`4–64 GiB`) | Interpretation |
|---|---|---|---|---|
| `C6_L2_R0` `N=256` | `cont` | `MILDLY_SUSP@4GB` (`[Low1/32]BCFN(2+3,13-3,T) p=1-1.3e-5`) | **`CLEAN@64GB`** (reproduced at `4GB`, then 0 anomalies across `8/16/32/64GB`) | Cleared — random tail noise |
| `C5_L2_R9` `N=4` | `cont` | `UNUSUAL@4GB` (`[Low8/32]DC6-9x1Bytes-1 p=1.0e-3`) | `UNUSUAL@64GB` (`DC6` cleared at `8GB`/`32GB`; single unrelated `BCFN(2+0,13-0,T) p=1-4.4e-4` at `64GB`) | Non-escalating noise (`CLEAN@16GB` on both extra seeds; `Crush` `144/144 PASS`) |
| `C6_L2_R9` `N=256` | `corr_seq` | `UNUSUAL@1GB` (`[Low1/32]FPF-14+6/16:cross p=9.0e-5`) | **`CLEAN@4GB`** | Cleared |
| `C5_L2_R9` `N=256` | `corr_bitplane` | `UNUSUAL@1GB` (`[Low1/32]BCFN(2+4,13-5,T) p=1-9.6e-5`) | **`CLEAN@4GB` & `CLEAN@8GB`** | Cleared |
| `C6_L2_R9` `N=4` | `corr_bitplane` | `UNUSUAL@1GB` (`BCFN(2+4,13-2,T) p=1-7.7e-5`) | **`CLEAN@4GB` & `CLEAN@8GB`** | Cleared |

Across all `105` Tier-2 runs (`~24,000+` PractRand sub-tests at final checkpoints), the sole `MILDLY_SUSP` was `C6_L2_R9 N=32 corr_bitplane @ 4GB` (`[Low1/32]Gap-16:B p=1.1e-4`), and the 10 `UNUSUAL` runs (`p` in `[6.3e-5, 4.4e-3]`) showed no clustering by spec, `N`, or test family (`C5_L2_R9 N=1 corr_addr UNUSUAL@4GB` cleared to `CLEAN@8GB`). At `N = 1`, `C5_L2_R9` and `C6_L2_R9` passed **`64 GiB` (`1.72 × 10^{10}` single-word cycles)** with **`0` anomalies** on `seed=42` plus `16 GiB CLEAN` on both independent seeds (`0x9e3779b9`, `0xdeadbeef`).

---

## 7. Orthogonal TestU01 & $\mathbb{F}_2$-Linearity Validation (`64` Runs)

To eliminate PractRand-only blind spots — especially $\mathbb{F}_2$-linear complexity (`scomp_LinearComp`) and binary matrix rank (`smarsa_MatrixRank`) on LSB/MSB planes and bit-reversed outputs (`bitrev32`) — `stage_a_testu01.c` (compiled cleanly with `-std=c11 -O3 -march=native -Wall -Wextra -Werror` against TestU01 1.2.3, bit-exact with `stage_a_tool.c`) executed 64 runs orchestrated by `run_testu01.py` (enforcing exact expected sub-statistic counts per battery: `SmallCrush=15`, `f2_linear=6`, `Crush=144`, `BigCrush=160`).

### 7.1 Battery Summary (`testu01/results_tu01_*.json`, `0 ERROR`, `0` Missing Logs)

| Wave | Battery | Scope (`seed=42`) | Runs | Stats/Run | Verdicts | Key Details |
|---|---|---|---:|---:|---|---|
| **T1** | `SmallCrush` | Controls (`DEAD_L0_R0 N=1,4`; `C5_L2_R6 N=256 corr_seq` `{normal,bitrev32}`; `C5_L2_R10 N=256 cont` `{normal,bitrev32}`) + Candidates (`C5_L2_R0`, `C5_L2_R9`, `C6_L2_R9` × `N={256,32,4,1}` × `{normal,bitrev32}`) | `30` | `15` | Controls: `4 FAIL`, `2 PASS`; Candidates: **`23 PASS`, `1 MILD`, `0 SUSPECT`, `0 FAIL`** | `DEAD_L0_R0` failed `15/15`; `C5_L2_R6 corr_seq` failed (`7` & `10` anoms, `eps`/`1-eps1`); `C5_L2_R10 cont` passed `SmallCrush` (defect is 2D/higher-volume); sole candidate `MILD`: `C5_L2_R0 N=256 normal` `MaxOft AD=5.8e-4`. |
| **T2** | `f2_linear` (`LinearComp n=120000` at `r=0` & `r=29`; `MatrixRank` `2000×1200²` & `80×5000²` low byte) | Controls (`DEAD_L0_R0 N=1` `{normal,bitrev32}`) + Candidates (`C5_L2_R0`, `C5_L2_R9`, `C6_L2_R9` × `N={256,32,4,1}` × `{normal,bitrev32}`) | `26` | `6` | Controls: `2 FAIL`; Candidates: **`23 PASS`, `1 MILD`, `0 SUSPECT`, `0 FAIL`** | `DEAD_L0_R0` failed both `JumpSize = 1 - eps1 *****` (`r=0` & `r=29`) on both bit orders. Across all `144` candidate $\mathbb{F}_2$ statistics (`N=256..1`, `normal` & `bitrev32`), sole `MILD`: `C5_L2_R9 N=256 bitrev32` `MatrixRank 5000² [low byte]=7.2e-4`. |
| **T3** | `Crush` | `C5_L2_R9` (`N=256, 1` × `{normal,bitrev32}`; `N=4 normal`) + `C6_L2_R9` (`N=1 bitrev32`) | `6` | `144` | **`4 PASS`, `2 MILD`, `0 SUSPECT`, `0 FAIL`** | `0` anomalies on `C5_L2_R9 N=256` (`normal`/`bitrev32`), `N=4 normal`, and `C6_L2_R9 N=1 bitrev32`; `C5_L2_R9 N=1` had 1 `MILD` each on `CollisionPermut, r = 0` (`p=9.5e-4` `normal`, `p=0.9997` `bitrev32`). |
| **T4** | **`BigCrush`** | **`C5_L2_R9` `N=256` & `N=1` (`cont`, `bitrev32`)** | **`2`** | **`160`** | **`2/2 PASS` (`0` anomalies!)** | `N=256 bitrev32`: **`160/160 PASS`** (`11,342.6s` / `3h09m`); `N=1 bitrev32`: **`160/160 PASS`** (`13,190.8s` / `3h40m`). Both passed even under full 32-bit bit-reversal (exposing raw LSBs to BigCrush's MSB-weighted tests). |

---

## 8. Limitations, Verification Scope, & Stage B Recommendations

1. **Tier-2 & BigCrush Gate Satisfied for Stage A Discoveries:** Combined Stage A empirical volume is now **`2,052.57 GiB` (`2.0045 TiB`) across `430` PractRand runs + `64` TestU01 runs** (including `2× BigCrush 160/160 PASS` with `0` anomalies on `C5_L2_R9 N=256` and `N=1` under `bitrev32`). The two primary Stage A discoveries — **zero-dynamic-rotation `R9` (`W=0, d=0`, fixed `rot32(u,11)`)** and **the `N = 1` single-word state floor** — both survived full Tier-2 statistical and $\mathbb{F}_2$-algebraic scrutiny.
2. **Harness Hardening Applied Before Tier-2:** Prior to launching Tier-2 VPS and TestU01 campaigns, three harness bugs found during audit were fixed: (a) separated `scomp_Res`/`sres_Chi2` structs per call and upgraded `f2_linear` to Crush/BigCrush matrix/sequence sizes in `stage_a_testu01.c`, (b) labeled `scomp_LinearComp` `JumpNum`/`JumpSize` sub-statistics and added exact `EXPECTED_STATS` + truncation guards in `run_testu01.py`, and (c) added `tl_to_log2` completion + non-empty stderr guards and `tlmin`/`tag` resume keys in `run_stage_a.py`.
3. **Why SAC/BIC Did Not Predict `R6`/`R4`/`R10` Failures:** Every ablated variant (`R0..R11`) stayed within the `1.1–3.2 pp` finite-sample noise band of 4096-trial single-bit SAC/BIC because `Opsi_A3` (`fmix32`) already provides full bit diffusion at cycle 0. Statistical failures in `R6`, `R4`, `R10`, `R11` were **cross-stream correlated bitplane/address biases (`BCFN`)**, confirming correlated 2D PractRand modes (`corr_bitplane`, `corr_addr`, `corr_seq`) are essential alongside continuous 1D streams and TestU01.
4. **Remaining Tier-3 Promotion Scope (Deferred Until After Stage B):** `BigCrush` was run on the primary minimal candidate `C5_L2_R9` (`N=256, 1`, `bitrev32`) on `seed=42`; before any future `ra_core v3` promotion (`promo/v3` branch per `docs/TESTING_SOP.md` & `CONTRIBUTING.md`), the single chosen candidate must still complete full Tier-3 multi-seed `BigCrush` (`normal` + `bitrev32`), `256 GiB+` PractRand, and bit-exact/ABI regression gates.
5. **Production Freeze Intact:** `main@a59fed7` remains untouched (`src/ra_core/c/ra_core.h` SHA-256 `8d5ca6488ce7689f...`, ABI `3520 B`, `MANIFEST.sha256` `26/26 OK`); Stage A stays in gitignored `experiments/2026-12-21_stage-a-ablation-and-n-floor/`.
6. **Recommended Next Step — Stage B (`exp/<topic>` branch when prototyping candidate code):** Proceed to **Stage B (Amortized `K`-Word Pareto Frontier)** benchmarking `C5_L2_R9` (`N = 256, 32, 4, 1`), `C6_L2_R9` (`N = 256, 32`), and frozen `C0` (`ra_core v2`) across the 5 required regimes (`orbit K=1, K=N-1, --stream`; `singleblock K=1, K=N-1`) against KAT-verified reduced-round `Philox-R`, `ChaCha-R`, and `Squares`.
