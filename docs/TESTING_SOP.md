# Non-Cryptographic PRNG Testing SOP & Promotion Gate

This document defines the mandatory 4-tier validation checklist for promoting any change to `ra_core` (or introducing a new major version / named variant) to `main`. It consolidates practices used by established non-cryptographic PRNG families (Random123/Philox, PCG, xoshiro/xoroshiro, and LXM) together with modern empirical testing requirements.

> **Policy (Non-Negotiable Gold Standard `>= ra_prng2` & `ra_core v2 Final`):**
> 1. **Zero Quality Regression:** No candidate (whether `ra32`, `ra64`, `ra_sfpu`, `ra_rtl`, or sparse-writeback `k>1`) may ever be promoted to production if its empirical quality, structural guarantees, or real-workload accuracy is measurably worse than public `ra_prng2` (`benchmarks/results/ra_prng2_original/`) and `ra_core v2 Final` (`origin/main`). Speedups NEVER buy a pass on statistical or structural defects.
> 2. **Strict Seed Policy:** A single **FAIL** on any seed remains a **FAIL**. Never swap seeds to hide a failure. Keep `src/ra_core/` frozen on `main` until a candidate passes Tier 0–3 on a `promo/vX` branch (see [`CONTRIBUTING.md`](../CONTRIBUTING.md)).

---

## Tier 0 — Correctness, ABI & Memory Safety (Required on every `exp/...` commit)

- [ ] **Clean compiler build:** Zero warnings under `-Wall -Wextra -Werror` on the repository's supported standard (`gcc -std=gnu17 -include stdalign.h` or equivalent Clang build).
- [ ] **Sanitizers:** Pass with ASan + UBSan (`-fsanitize=address,undefined`) with zero UB, out-of-bounds access, or leaks.
- [ ] **Formal bijectivity & Odd-Weyl invariants:** Verify transition bijectivity (`UNSAT`) and odd-increment invariants (`LSB == 1`) algebraically/formally (e.g., SMT bit-vector proof) so zero state-space contraction or short cycles can exist.
- [ ] **Golden KATs & bit-exact parity:** Verify against frozen Known-Answer Tests (`pip-ra-core/tests/`). If SIMD/RTL/reference variants exist, verify 100% bit-exact equality (`reference == scalar == AVX2 == AVX-512`) with `0` mismatches for identical `(key, addr_hi, K)` inputs.
- [ ] **ABI / struct-size check:** Confirm public header/ABI sizes. Any breaking change to `ra_core.h` or stream output **requires** a major version bump or a new named variant (never silently mutate `v2` output).

---

## Tier 1 — Fast Screening (Required during iteration on `exp/...`)

- [ ] **Avalanche (SAC / BIC):** Run `tools/battery/avalanche.py` and verify single-bit input perturbation stays within the gate tolerance.
- [ ] **Quick PractRand dual-ordering:** Run `tools/battery/run_battery.py --binary <bin> --core <orbit|singleblock> --quick` covering:
  - `--stream` (Weyl-ordered `(key, addr_hi)`)
  - `--stream-hashed` (`splitmix32`-hashed `(key, addr_hi)`)
  - Both `K=1` and `K=255` (and continuous `--single` for orbit cores).
- [ ] **Experiment-specific stress knobs:** When shrinking state ($N$) or ablating round operations, record $\log_2(\text{bytes-to-FAIL})$ rather than only pass/fail.

---

## Tier 2 — Structural, Adversarial Matrix & NIST STS (Required before opening `promo/vX`)

- [ ] **57-Regime / Multi-Regime Adversarial PractRand (`2–8 GiB` per regime):**
  - Canonical continuous stream (`--single`)
  - Sequential `addr_hi` with fixed `key` (`K=1, 16, 64, 255`)
  - Sequential `key` with fixed `addr_hi` (`K=1, 16, 64, 255`)
  - Gray-code coordinate sweep & 2D bit-plane sweep
  - **Downscaled state (`N` reduced, e.g., `N in {4, 8, 16, 32, 64, 128}`):** Mandatory especially for multi-rate / sparse-writeback (`k > 1`) designs to expose state-starvation or sub-tap correlations early.
- [ ] **NIST SP 800-22 Statistical Test Suite (`NIST STS` — Flagship Formality Gate):** Pass all 15 statistical test families (`188` sub-tests, including `LinearComplexity`, `Rank`, `FFT`, `NonOverlappingTemplate`, `RandomExcursions`, `RandomExcursionsVariant`, `Serial`, `ApproximateEntropy`) on multi-sequence bitstreams (`>= 100–1000 x 10^6`-bit sequences) matching or exceeding `benchmarks/results/ra_prng2_original/NIST_STS_test.txt` (`p_T >= 0.0001` uniformity + proportion threshold).
- [ ] **Modular Rank & Linear-Complexity over $\mathbb{F}_p$ (`vigna/modlin-rs` / `modlin`):** Verify zero modular linearity biases across prime moduli $\mathbb{F}_p$, closing the blind spot of $\mathbb{F}_2$-only binary rank/linear-complexity tests in PractRand `BRank`, TestU01, and NIST STS (exposes algebraic structures such as CERN `MIXMAX`).
- [ ] **Multi-seed & trend check:** Run at least 2 independent seeds. Distinguish non-escalating `UNUSUAL` flags from escalating `SUSPICIOUS` or `FAIL` results.
- [ ] **Periodicity & non-degeneracy:** Provide an algebraic proof or explicit lower bound $P_{\min}$ for any minimum-period claim (avoid heuristic-only arguments).
- [ ] **Input-pool wrap check:** Verify finite input coordinate pools (e.g., low Hamming-weight sweeps) do not repeat verbatim before the target PractRand checkpoint.

---

## Tier 3 — Production Promotion Gate (`promo/vX` → `main`)

- [ ] **PractRand long-horizon (`128 GiB` baseline -> `1 TiB` mandatory flagship gate):**
  - Minimum **`128 GiB` (`2^37` B)** intermediate baseline (matching `ra_prng2_original/PractRand.txt`, `0 FAIL`), and mandatory **`1 TiB` (`2^40` B)** continuous stream (`0 FAIL`) for flagship production cores (`ra32` / `ra64` canonical), plus multi-seed verification (`>= 64 GiB` per secondary seed, `0 FAIL`).
- [ ] **TestU01 `BigCrush` (160 subtests across 3 bit orientations + 64-bit sub-word slices):** Run `BigCrush` directly (sequential `SmallCrush -> Crush` is retired as a mandatory gate; `SmallCrush` is optional only as a `<30s` C-wrapper sanity check) on all three orientations:
  - Normal word stream
  - Bit-reversed stream
  - LSB-focused stream (to catch linearity / `MatrixRank` / `LinearComp` defects)
  - For 64-bit generators (`ra64`), also test explicit 32-bit slices (`high32`, `mid32`, `low32`) across multiple independent seeds.
- [ ] **Hamming-Weight Dependencies (`HWD`, Blackman & Vigna TOMACS 2022):** Multi-TB continuous stream validation (`min category p-value` and overall `p`) — mandatory for zero-multiply ARX cores to rule out higher-order Hamming-weight and sparse-carry correlations.
- [ ] **Large-Scale Collision, Birthday-Spacings & `SmokeRand` (`vigna/coll-birth-rs` + `alvoskov/SmokeRand`):**
  - Run `vigna/coll-birth-rs` (`coll-birth`) memory-budgeted space/time-tradeoff collision and birthday-spacings tests beyond TestU01's RAM-bound limits (exposes multi-GiB/TiB structural/lattice defects in LCG, MWC, and `wyrand`-class designs; cover canonical stream and 2D/downscaled-$N$ regimes where applicable).
  - Cross-check with `SmokeRand` (`full` battery + `coll64`) and exact 64-bit Poisson collision audit across $\ge 10$ seeds (random + boundary seeds `0`, `1`, `2`, `4`, `UINT64_MAX`, `0x5555...`, `0xAAAA...`, e.g., via streaming $O(1)$ FCFS direct-addressing validation alongside `coll-birth`).
- [ ] **`gjrand` (`pmcp --standard` — Flagship Formality / Cross-Check):** Retained alongside `NIST STS` as an independent flagship formality gate. Legacy `Dieharder` and `ent` are retired from mandatory gates (superseded by `PractRand` `1 TiB`, `BigCrush` 3-mode, `modlin`, and `coll-birth`; archival `benchmarks/results/ra_prng2_original/dieharder_test.txt` is preserved solely as historical `ra_prng2` baseline evidence).
- [ ] **Real-World End-to-End Application Workloads (Mandatory — Raw Throughput Alone Is Insufficient):**
  - Every candidate must be evaluated inside realistic end-to-end simulation & consumption loops (separating pure-generate throughput from re-init + memory/branch/FP consumption, and verifying unbiased scientific observables $\pm$ SE against `xoshiro256**`, `Philox4x32-10`, and `ra_core v2 Final`):
    1. **Monte Carlo Photon Transport & Rare Trigger** ($P \in \{0.50, 0.80, 0.90, 0.98\}$, variable Draws-per-path).
    2. **Bounded-Burst $\pi$ Estimation & Multi-Lane Bernoulli Diagnostic** (catches block-reset / inter-lane correlation artifacts).
    3. **Quantitative Finance Asian Option GBM Pricing** (Box-Muller / normal transform sensitivity, payoff $\pm$ SE, end-to-end vs pure-gen).
    4. **Branching Tree / Parallel Scheduler Invariance** (`DFS`, `BFS Stream Compaction`, `Random Work-Stealing`, `Hybrid SIMD` — identical statistical observables regardless of execution order) and/or **Data Shuffling / Scrambling (`perf stat` IPC, branch-miss, cache-miss)**.
- [ ] **Fairness-audited 5-regime benchmark:** Report all five regimes (`orbit K=1`, `orbit K=N-1`, `orbit --stream`, `singleblock K=1`, `singleblock K=N-1`) against official/KAT-verified reference baselines (`Philox4x32-10`, `ChaCha`, `xoshiro256**`/`++`, `PCG32`, `Squares`, `wyrand`). Never infer overall superiority from `K=1` or pure-generate loops alone.
- [ ] **Cross-platform reproducibility:** Pass `pip-ra-core` pytest suite and verify bit-exact output across compilers/machines (e.g., local + second machine/VPS).
- [ ] **Evidence report (`RESULTS.md`):** Record tool versions, compiler flags, seeds, raw log paths, exact outcomes, and known untested limitations using structured quantitative reporting rather than bare "0 FAIL" summaries:
  - **PractRand stage matrix:** anomaly counts broken down by data stage (`1 GB .. 1 TB+`), sub-test anomaly frequency ranking, and upper/lower tail balance (`1 - p` vs `p`), separating Broad multi-seed runs (including boundary seeds `0, 1, 2, 4, UINT64_MAX, 0x5555..., 0xAAAA...`), Deep multi-orientation runs, and 2D adversarial matrices.
  - **TestU01 residual decade histogram:** distribution of normalized tail residuals $r = \min(p, 1 - p)$ across decades (`[1e-4, 1e-3)`, `[1e-5, 1e-4)`, `[1e-6, 1e-5)`, `[1e-7, 1e-6)`, `< 1e-7`) compared against theoretical uniform null expectations, plus upper- vs lower-tail split.
  - **Collision & `HWD` quantitative tables:** observed vs theoretical Poisson $\lambda$ collision counts across random + boundary seeds, and `HWD` bytes processed with `min category p-value` and overall `p`.
  - **Cycle-timing stability (`LFENCE + RDTSCP`):** pinned-core `Min / Median / Mean / Max` cycles per output with `CV%` (*Coefficient of Variation*) and stability rating (`EXCELLENT < 1%`, `GOOD < 3%`, `FAIR < 5%`, `POOR < 10%`, `INVALID >= 10%`), reported alongside the 5-regime throughput table.

---

## Reference Standards Mapping

| External family / trend | Practice adopted in this SOP |
| --- | --- |
| **Random123 (Philox / Threefry)** | Frozen constants/round counts, official KAT verification, tag-based release pinning, multi-stream `(key, addr_hi)` independence |
| **PCG (`pcg-cpp`)** | Multi-seed PractRand/BigCrush scrutiny, explicit stream-stability versioning, careful non-cryptographic scope labeling |
| **xoshiro / xoroshiro (Vigna)** | Variant naming instead of silent mutation, BigCrush on normal + bit-reversed/LSB streams |
| **LXM (Steele & Vigna)** | Algebraic/formal backing for minimum period and splittable/multi-stream claims |
| **2022–2026 frontier testing (Vigna, Voskov, Zapparoli)** | Blackman–Vigna `HWD` (TOMACS 2022), `modlin` (`vigna/modlin-rs`, $\mathbb{F}_p$ modular rank & linear-complexity, arXiv:2606.22684), `coll-birth` (`vigna/coll-birth-rs`, space/time-tradeoff large-scale collision & birthday-spacings), `SmokeRand` (`alvoskov/SmokeRand` `full` + `coll64`), and structured Zapparoli-style evidence presentation (Broad/Deep PractRand stage matrices & tail balance, BigCrush decade residual $\min(p, 1-p)$ histograms, exact Poisson collision tables across random + boundary seeds, and `CV%`-gated `LFENCE+RDTSCP` cycle tables); legacy `Dieharder`/`ent`/`SmallCrush->Crush` retired; `NIST STS` & `gjrand` retained for flagship formality |

---

## Scope & Limitations

- `ra_core` is a **non-cryptographic** PRNG. This SOP does not certify cryptographic security.
- `tools/battery/` automates **Tier 0–1** helpers only; **Tier 2–3** runs (`BigCrush`, `modlin`, `coll-birth`, `NIST STS`, `gjrand`, `1 TiB` PractRand, cross-machine benchmarks) are invoked explicitly and logged under `experiments/<date>_<topic>/RESULTS.md`.
