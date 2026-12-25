# Unified RA-PRNG Benchmarks Hub

Central benchmark archive comparing all `RA-PRNG` family members (`family/`)
and legacy generations against KAT-verified external baselines.

## Directory Layout

- `statistical/` — `PractRand` (`128 GiB` / `1 TiB`), `TestU01 BigCrush` (3 orientations), `vigna/modlin-rs` (`F_p` & `F_2`), `vigna/coll-birth-rs` (`64x1` & `32x2`), `NIST STS`, `gjrand`, plus `legacy/` archives (`ra_prng2_original`, `ra_prng3`, `ra_core_v2`).
- `competitors/` — Speed, entropy, and file-shuffling comparisons vs `xoshiro256**`, `PCG32`, `Philox4x32`, `ChaCha20`, `/dev/urandom` (consolidated from `benchmarks/comparisons/`).
- `speed/` — Multi-regime cross-machine `LFENCE+RDTSCP` `CV%` cycle-stability tables ([`speed/cycle_stability_v3.md`](speed/cycle_stability_v3.md)).
- `workloads/` — Real-world end-to-end Monte Carlo, Ising, quantitative finance, scheduler-invariance, and shuffling suites ([`workloads/workloads_v3.md`](workloads/workloads_v3.md)).
- `hardware/` — FPGA/ASIC LUT/DSP/BRAM synthesis & Tensix SFPU cycle summaries ([`hardware/hardware_synthesis_v3.md`](hardware/hardware_synthesis_v3.md)).

> Legacy paths `benchmarks/results/` and `benchmarks/comparisons/` are kept
> temporarily until `promo/v3 -> main` (`#153`) to avoid breaking historical
> references.

## Cross-Family Statistical Matrix (2026-12-24 VPS Wave 1 + Wave 2 Live Snapshot)

| Variant | FFI Speed (MiB/s) | PractRand | `gjrand --standard` (`normal` / `bitrev32`) | `NIST STS` (`100x1M`) | `modlin` (`F_p` / `F_2`) | `coll-birth` (`64x1` / `32x2`) |
| --- | ---: | --- | --- | --- | --- | --- |
| **`RA32`** (`C6_L2_R9_N256_B256`) | `1549.5` | `BigCrush` 3-mode archived | **PASS** (archived) | **PASS** (archived) | `corank=0, p=1` / `corank=2, p=0.1336` | `0 coll, p=0.5` / `893, p=0.1962` |
| **`RA64`** (`C6_L2_R9_64` `v0.9.0-rc`) | `3848.1` | **`1 TiB x2` PASS** + **`12/12` 2D/downscaled `4 GiB` PASS** | `v0.9.0-rc` **FAIL (`slicerda`, `P=2.56e-16`)**; `v0.9.1-rc` **PASS** (`P=0.387` / `P=0.805`, full-suite rerun pending) | **PASS** (`normal` `p_T>=0.33`; `bitrev32` `0` starred) | `corank=0, p=1` / `corank=1, p=0.7112` | `0 coll, p=0.5` / `887, p=0.2568` |
| **`RA-SFPU v2`** (`RA_SFPU_v2_12c`) | `2256.0` | **`128 GiB x2` PASS** | **PASS** (`P=0.104` / `P=0.0384`) | **PASS** (`normal` 1 border `95/100, p_T=0.494`; `bitrev32` 1 border `59/64, p_T=0.276`) | `corank=0, p=1` / `corank=1, p=0.7112` | `0 coll, p=0.5` / `840, p=0.8189` |
| **`RA-RTL`** (`RA_RTL_SPN64_N1`) | `1235.1` | **`128 GiB x2` PASS** | **PASS** (`13/13`, `P=0.888` / `P=0.807`) | **PASS** (`normal` `188/188`, `0` starred; `bitrev32` 1 border `NonOverlappingTemplate 95/100, p_T=0.740`) | `corank=0, p=1` / `corank=1, p=0.7112` | `0 coll, p=0.5` / `841, p=0.8097` |

### Blackman–Vigna HWD `1 TiB`, Exact 48-bit Poisson Collision & SmokeRand (VPS 2026-12-25)

| Variant | HWD `1 TiB` final `p` (min category `p`) | Poisson coll. 16 seeds pooled (`λ=448.02`) | `SmokeRand brief` (`28` subtests) | `SmokeRand coll64dec` (`2 TiB`, `λ=4`) | `TestU01 BigCrush` (`normal` / `bitrev` / `lsb`, `160` stats each) |
| --- | --- | --- | --- | --- | --- |
| `RA32` | **PASS** `0.907` (`0.378`) | **PASS** `438`, `p=0.657` (`16/16` seeds PASS) | **PASS** `28/28` (`Quality 4.00`) | **PASS** `ncoll=6`, `p=0.889` (`1-p=0.111`) | **PASS** (`0` anomalies × 3 modes, archived) |
| `RA64` `v0.9.0-rc` | **PASS** `0.393` (`0.0952`) | **PASS** `447`, `p=0.987` (`16/16` seeds PASS) | skipped (`#163`) | skipped (`#163`) | skipped (`#163`) |
| `RA-SFPU v2` | **PASS** `0.512` (`0.134`) | **PASS** `416`, `p=0.134` (`16/16` seeds PASS) | **PASS** `28/28` (`Quality 4.00`) | **PASS** `ncoll=3`, `p=0.433` (`1-p=0.567`) | **PASS** (`All tests were passed` × 3 modes: `4h55m` / `5h01m` / `5h34m` CPU) |
| `RA-RTL` | **PASS** `0.887` (`0.353`) | **PASS** `435`, `p=0.558` (`16/16` seeds PASS) | **PASS** `28/28` (`Quality 4.00`) | queued (`run_followup.sh` v3 after `PHASE2C`) | `normal` **PASS** (`159/160`, 1 mild suspect `CollisionOver t=21 p=0.9998`, `4h29m` CPU); `bitrev`/`lsb` finishing (`5h36m` wall elapsed) |

Raw: `statistical/<variant>/HWD_1TiB.txt`, [`statistical/poisson_boundary_16seeds.csv`](statistical/poisson_boundary_16seeds.csv), `statistical/<variant>/SmokeRand_brief.txt`, `statistical/<variant>/SmokeRand_coll64dec_2TiB.txt`, `statistical/<variant>/TestU01_BigCrush_*.txt`.

### Pending on VPS (snapshot 2026-12-25 07:03 WIB)

- `TestU01 BigCrush` `RA-RTL`: `normal` **DONE & harvested** (`06:51 WIB`); `bitrev` & `lsb` finishing (`5h36m` wall elapsed, ETA <20 min).
- `SmokeRand full` (`1–2 TiB`, `RA32`, `RA-SFPU v2`, `RA-RTL`) waiting in `PHASE2C` right after `RA-RTL BigCrush` finishes.
- `SmokeRand coll64dec` `RA-RTL` (`2 TiB`, `λ=4`) queued automatically in `run_followup.sh` v3 after `PHASE2C` finishes (~5.1 GiB RAM free; initial run hit host OOM at `91.3%` Iter 1 while sharing 7.8 GiB swapless RAM with 3× `BigCrush` + `mysql` + PHP workers).

## Active Tier-3 Defect Finding (`RA64 v0.9.0-rc` `gjrand slicerda`)

- Under strict `1 FAIL = FAIL` policy (`docs/TESTING_SOP.md`), `RA64 v0.9.0-rc` is **blocked from promotion** despite passing `PractRand 1 TiB x2`, `12/12` 2D/downscaled `4 GiB` PractRand regimes, `vigna/modlin-rs`, `vigna/coll-birth-rs`, and `NIST STS`.
- **`gjrand --standard` `slicerda`** caught a Grade 16 failure (`P = 2.56e-16`, slice bit `8`, lag `128 = 32 x 4`), reproducible on seeds `0`, `1`, `0xCAFEBABE`, and `0xCAFEBABF`.
- **Root cause:** Open-loop second-order polynomial update across `N=4` slots sharing one constant `step_l` (`M[i] = rotl64(mv, 37) + L[i]; L[i] += step_l`) without nonlinear `s`/`c` feedback into `M[i]` (unlike `RA32`). Closing the feedback loop (`M[i] = mv + rotl64(L[i] ^ s_next, 29)` and `cons ^= rotl64(bm, 21) + s_next + L[0]` at `i == 3`) in [`family/ra64/ra64.h`](../family/ra64/ra64.h) (`v0.9.1-rc`) passes Z3 640-bit 4-step bijectivity (`UNSAT`), `gjrand slicerda` (`12/12` across 6 seeds × `{normal, bitrev32}`, `P = 0.086..0.484`), `gjrand pmcp --standard` (`12/12`, `0x1234` archived at `P = 0.387` / `P = 0.805`), and local `4 GiB` PractRand (`9/9`); full `1 TiB` / `BigCrush` / `SmokeRand` / Vigna suite rerun for `v0.9.1-rc` is queued.

## Speed, Workloads & Hardware Summaries (`2026-12-24`)

- [`speed/cycle_stability_v3.md`](speed/cycle_stability_v3.md) — Cross-machine (`VPS 8-vCPU` + `Local i3-1115G4`) `LFENCE+RDTSCP` `RawCV%` / `IQRCV%` across 5 regimes (`RA64` `2.18–2.31` cyc/u64 at `2D K=1` beating `xoshiro256++`, `Squares64`, and `Philox4x32-10`; `RA32-N256` `1.23–1.56` cyc/u32 at `2D K=4`; `RA-SFPU` `22.0–27.1 GiB/s` auto-vectorized at `Batch2KB`).
- [`workloads/workloads_v3.md`](workloads/workloads_v3.md) — 4 mandatory Tier-3 workloads (Monte Carlo Photon Transport $P \in \{0.50..0.98\}$, Bounded-Burst $\pi$ + $32 \times 32$ 2D Ising $T_c$, Asian Option GBM, and `BIT-EXACT` `DFS == BFS == Work-Stealing` branching tree + Fisher-Yates shuffling).
- [`hardware/hardware_synthesis_v3.md`](hardware/hardware_synthesis_v3.md) — FPGA/ASIC `Yosys 0.66` + `nextpnr-ecp5` (`RA-RTL` `0-DSP/0-BRAM`, `272–824 LUT4 @ 121–124 MHz`, `15.5x` smaller / `8.4x` faster than `Philox2x32-6 -nodsp`) and Tenstorrent Tensix SFPU (`RA_SFPU v2` `12.00 cyc/row` across WH/BH/Quasar, `2.14x–2.51x` tile speedup).

## Legacy Archives Consolidated

- [`statistical/legacy/ra_prng2_original/`](statistical/legacy/ra_prng2_original/) — CSAI 2025 `ra_prng2` (`PractRand`, `TestU01`, `NIST STS`, `Dieharder`, `perf stat`).
- [`statistical/legacy/ra_prng3/`](statistical/legacy/ra_prng3/) — Experimental `ra_prng3` archive.
- [`statistical/legacy/ra_core_v2/`](statistical/legacy/ra_core_v2/) — Production `ra_core v2` (`PractRand 8 GiB`, `Dieharder 114`).
- [`competitors/`](competitors/) — External baseline comparisons (`xoshiro256**`, `PCG32`, `Philox4x32`, `ChaCha20`, `/dev/urandom`).

## Non-Escalating Intermediate PractRand Flags (VPS 2026-12-24)

- `RA64` `0x1234` (`1 TiB`): `[Low16/64]DC6-9x1Bytes-1` (`p=2.7e-3`, unusual) and `[Low16/64]BCFN(2+0,13-0,T)` (`p=1-5.6e-4`, unusual) — cleared before `512 GiB` and `1 TiB`.
- `RA64` `0xCAFEBABE` (`1 TiB`): `[Low1/64]DC6-9x1Bytes-1` (`p=1-2.2e-3`, unusual) and `[Low1/64]BCFN(2+1,13-0,T)` (`p=6.0e-4`, unusual at `512 GiB`) — cleared at `1 TiB`.
- `RA-SFPU v2` `0xCAFEBABE` (`128 GiB`): `[Low1/64]Gap-16:A` (`p=1-4.8e-5`, mildly suspicious at `16 GiB`) — cleared at `32 GiB`; `BCFN(2+5,13-0,T)` (`p=5.0e-5`, unusual at `64 GiB`) — cleared at `128 GiB`.
- `RA-SFPU v2` `0x1234`, `RA-RTL` `0x1234`, `RA-RTL` `0xCAFEBABE`: `0` flagged lines across all checkpoints.
