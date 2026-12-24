# Unified RA-PRNG Benchmarks Hub

Central benchmark archive comparing all `RA-PRNG` family members (`family/`)
and legacy generations against KAT-verified external baselines.

## Directory Layout

- `statistical/` — `PractRand` (`128 GiB` / `1 TiB`), `TestU01 BigCrush` (3 orientations), `vigna/modlin-rs` (`F_p` & `F_2`), `vigna/coll-birth-rs` (`64x1` & `32x2`), `NIST STS`, `gjrand`, plus `legacy/` archives (`ra_prng2_original`, `ra_prng3`, `ra_core_v2`).
- `competitors/` — Speed, entropy, and file-shuffling comparisons vs `xoshiro256**`, `PCG32`, `Philox4x32`, `ChaCha20`, `/dev/urandom` (consolidated from `benchmarks/comparisons/`).
- `speed/` — Multi-regime throughput & cycle-stability summaries (reserved for Tier 3 `LFENCE+RDTSCP` `CV%` tables).
- `workloads/` — Real-world Monte Carlo / simulation workload comparisons (reserved for `#153` consolidation).
- `hardware/` — FPGA/ASIC LUT/DSP/BRAM synthesis & AI VPU cycle summaries.

> Legacy paths `benchmarks/results/` and `benchmarks/comparisons/` are kept
> temporarily until `promo/v3 -> main` (`#153`) to avoid breaking historical
> references.

## Cross-Family Statistical Matrix (2026-12-24 VPS Batch)

| Variant | FFI Speed (MiB/s) | PractRand Final | `modlin` Rank `F_p` (`R=500`) | `modlin` LinComp `F_p` (`L=10000`) | `modlin` Rank `F_2` (`R=1000`) | `coll-birth` `64x1` (`40M`) | `coll-birth` `32x2` (`40M`, exp. `867.36`) |
| --- | ---: | --- | --- | --- | --- | --- | --- |
| **`RA32`** (`C6_L2_R9_N256_B256`) | `1549.5` | `BigCrush` 3-mode + `NIST STS` + `gjrand` archived | `corank=0, p=1` | `5000, p=1` | `corank=2, p=0.1336` | `0 coll, p=0.5` | `893 coll, p=0.1962` |
| **`RA64`** (`C6_L2_R9_64`) | `3848.1` | **`1 TiB x2` PASS** (`0 anomalies` / 397 tests each) | `corank=0, p=1` | `5000, p=1` | `corank=1, p=0.7112` | `0 coll, p=0.5` | `887 coll, p=0.2568` |
| **`RA-SFPU v2`** (`RA_SFPU_v2_12c`) | `2256.0` | **`128 GiB x2` PASS** (`0 anomalies` / 355 tests each) | `corank=0, p=1` | `5000, p=1` | `corank=1, p=0.7112` | `0 coll, p=0.5` | `840 coll, p=0.8189` |
| **`RA-RTL`** (`RA_RTL_SPN64_N1`) | `1235.1` | **`128 GiB x2` PASS** (`0 anomalies` / 355 tests each) | `corank=0, p=1` | `5000, p=1` | `corank=1, p=0.7112` | `0 coll, p=0.5` | `841 coll, p=0.8097` |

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
