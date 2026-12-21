# Non-Cryptographic PRNG Testing SOP & Promotion Gate

This document defines the mandatory 4-tier validation checklist for promoting any change to `ra_core` (or introducing a new major version / named variant) to `main`. It consolidates practices used by established non-cryptographic PRNG families (Random123/Philox, PCG, xoshiro/xoroshiro, and LXM) together with modern empirical testing requirements.

> **Policy:** A single **FAIL** on any seed remains a **FAIL**. Never swap seeds to hide a failure. Keep `src/ra_core/` frozen on `main` until a candidate passes Tier 0–3 on a `promo/vX` branch (see [`CONTRIBUTING.md`](../CONTRIBUTING.md)).

---

## Tier 0 — Correctness, ABI & Memory Safety (Required on every `exp/...` commit)

- [ ] **Clean compiler build:** Zero warnings under `-Wall -Wextra -Werror` on the repository's supported standard (`gcc -std=gnu17 -include stdalign.h` or equivalent Clang build).
- [ ] **Sanitizers:** Pass with ASan + UBSan (`-fsanitize=address,undefined`) with zero UB, out-of-bounds access, or leaks.
- [ ] **Golden KATs & bit-exact parity:** Verify against frozen Known-Answer Tests (`pip-ra-core/tests/`). If SIMD variants exist, verify bit-exact equality (`scalar == AVX2 == AVX-512`) for identical `(key, addr_hi, K)` inputs.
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

## Tier 2 — Structural & Anti-Regression (Required before opening `promo/vX`)

- [ ] **PractRand multi-regime:**
  - Canonical continuous stream (`--single`)
  - Sequential `addr_hi` with fixed `key`
  - Sequential `key` with fixed `addr_hi`
  - Gray-code coordinate sweep
  - 2D bit-plane sweep
  - Downscaled state (`N` reduced)
- [ ] **Multi-seed & trend check:** Run at least 2 independent seeds. Distinguish non-escalating `UNUSUAL` flags from escalating `SUSPICIOUS` or `FAIL` results.
- [ ] **Periodicity & non-degeneracy:** Provide an algebraic proof or explicit lower bound $P_{\min}$ for any minimum-period claim (avoid heuristic-only arguments).
- [ ] **Input-pool wrap check:** Verify finite input coordinate pools (e.g., low Hamming-weight sweeps) do not repeat verbatim before the target PractRand checkpoint.

---

## Tier 3 — Production Promotion Gate (`promo/vX` → `main`)

- [ ] **PractRand long-horizon:** Minimum **`64 GiB`** continuous stream + multi-seed verification (`0 FAIL`).
- [ ] **TestU01 BigCrush (160 subtests):** Run on:
  - Normal 32-bit word stream
  - Bit-reversed stream
  - LSB-focused stream (to catch linearity / `MatrixRank` / `LinearComp` defects)
- [ ] **Additional external batteries:** Dieharder (all subtests, record any `WEAK` flags) and `gjrand` (recommended for `v3+` candidates).
- [ ] **Fairness-audited 5-regime benchmark:** Report all five regimes (`orbit K=1`, `orbit K=N-1`, `orbit --stream`, `singleblock K=1`, `singleblock K=N-1`) against KAT-verified reference baselines (`Philox4x32-10`, `ChaCha`, `xoshiro256++`, `PCG32`, `Squares`). Separate pure-generate throughput from realistic re-init + consumption workloads.
- [ ] **Cross-platform reproducibility:** Pass `pip-ra-core` pytest suite and verify bit-exact output across compilers/machines (e.g., local + second machine/VPS).
- [ ] **Evidence report (`RESULTS.md`):** Record tool versions, compiler flags, seeds, raw log paths, exact outcomes, and known untested limitations.

---

## Reference Standards Mapping

| External family / trend | Practice adopted in this SOP |
| --- | --- |
| **Random123 (Philox / Threefry)** | Frozen constants/round counts, official KAT verification, tag-based release pinning, multi-stream `(key, addr_hi)` independence |
| **PCG (`pcg-cpp`)** | Multi-seed PractRand/BigCrush scrutiny, explicit stream-stability versioning, careful non-cryptographic scope labeling |
| **xoshiro / xoroshiro (Vigna)** | Variant naming instead of silent mutation, BigCrush on normal + bit-reversed/LSB streams |
| **LXM (Steele & Vigna)** | Algebraic/formal backing for minimum period and splittable/multi-stream claims |
| **2025–2026 research trends** | Cross-platform reproducibility checks; structural/ML-predictability tests tracked as optional post-v3 backlog |

---

## Scope & Limitations

- `ra_core` is a **non-cryptographic** PRNG. This SOP does not certify cryptographic security.
- `tools/battery/` automates **Tier 0–1** helpers only; **Tier 2–3** runs (BigCrush, `gjrand`, Dieharder, 64 GiB PractRand, cross-machine benchmarks) are invoked explicitly and logged under `experiments/<date>_<topic>/RESULTS.md`.
