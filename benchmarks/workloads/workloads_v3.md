# Real-World End-to-End Application Workloads (`v3` Family, `2026-12-24..25`)

Evaluates active register-resident `RA64(v1.0-rc)` and `RA32(v1.0-rc)` alongside `RA32x32-vec`, `RA32-rtl`, archived buffered `RA64-buf(v0.9)` / `RA32-N256(buf)`, `xoshiro256++`, `Philox4x32-10`, and `PCG32` across the 4 mandatory Tier-3 simulation workloads defined in [`docs/TESTING_SOP.md`](../../docs/TESTING_SOP.md).

- **Archived 7-Generator Run (`2026-12-24`, not re-measured):** [`bench_family_suite.c`](../../experiments/2026-12-24_family-workloads-and-cycles/bench_family_suite.c) · [`raw_output.txt`](../../experiments/2026-12-24_family-workloads-and-cycles/raw_output.txt) (Intel Core i3-1115G4, `gcc -std=gnu17 -O3 -march=native`, `taskset -c 1`).
- **Active Register-Resident Run (`2026-12-25`, `RA64(v1.0-rc)` & `RA32(v1.0-rc)` only):** [`bench_axiomatic_2d.c`](../../experiments/2026-12-25_axiomatic-2d-ra32-ra64/bench_axiomatic_2d.c) · [`raw_output.txt`](../../experiments/2026-12-25_axiomatic-2d-ra32-ra64/raw_output.txt) (same host & compiler flags).
- **Methodology Note on Wall-Clock `ns`:** `bench_axiomatic_2d.c` uses a `40 B`, 2-branch `any_rng_t` union on an idle `~4.1 GHz` turbo core (`IQRCV <= 0.22%`), whereas the `2026-12-24` run dispatched through a `>1.1 KB`, 7-way `switch` union (due to legacy `M[256]`) under heavier desktop load (`RawCV` 20–171%). Use [`speed/cycle_stability_v3.md`](../speed/cycle_stability_v3.md) (`LFENCE+RDTSCP` cycles/unit) for bias-free raw cross-generator speed ratios; use the workload tables below to verify end-to-end statistical unbiasedness, scheduler invariance, and standalone register-resident latency.

## Workload 1: Monte Carlo Photon Transport & Rare Trigger (`100,000` Photons / Albedo)

Per-photon 2D `(run_key, photon_id)` seeding with survival albedo $P \in \{0.50, 0.80, 0.90, 0.98\}$, 3D isotropic scattering, and rare penetration trigger `bounces >= ceil(ln(0.01)/ln(P))`.

| Generator | $P=0.50$ (`z_Bnc` / `z_Rare` / ns) | $P=0.80$ (`z_Bnc` / `z_Rare` / ns) | $P=0.90$ (`z_Bnc` / `z_Rare` / ns) | $P=0.98$ (`z_Bnc` / `z_Rare` / ns) |
| --- | --- | --- | --- | --- |
| **`RA64(v1.0-rc)`** | `-0.32` / `-1.01` / `22.8` | `-0.28` / `-1.90` / `45.5` | `-0.71` / `+0.52` / `83.6` | `+0.40` / `+2.04` / `394.4` |
| **`RA32(v1.0-rc)`** | `+0.07` / `-2.31` / `32.9` | `+0.31` / `-0.87` / `75.6` | `-0.52` / `-0.06` / `145.5` | `-0.73` / `-0.73` / `712.8` |
| `RA64-buf(v0.9)` | `-1.02` / `-2.06` / `53.0` | `-0.37` / `+1.21` / `114.2` | `+2.09` / `+1.30` / `197.7` | `+0.15` / `+1.11` / `881.0` |
| `RA32-N256(buf)` | `-2.44` / `-1.88` / `50.5` | `-0.31` / `-0.04` / `106.0` | `-0.24` / `+0.56` / `244.0` | `+0.61` / `+0.10` / `1511.3` |
| `RA32x32-vec` | `+0.31` / `+0.13` / `43.0` | `-0.49` / `-0.34` / `95.5` | `+0.53` / `-0.48` / `157.2` | `-0.04` / `-0.19` / `669.8` |
| `RA32-rtl` | `+1.86` / `-0.55` / `176.0` | `+0.88` / `+1.31` / `253.9` | `-0.44` / `-0.77` / `400.3` | `+0.50` / `-0.76` / `1555.6` |
| `xoshiro256++` | `-0.34` / `+0.67` / `32.7` | `-1.81` / `-1.14` / `80.6` | `-1.39` / `-0.80` / `136.5` | `+1.17` / `-0.60` / `644.3` |
| `Philox4x32` | `+0.69` / `+0.24` / `79.7` | `-2.05` / `-1.43` / `161.1` | `+1.17` / `+0.88` / `335.8` | `+1.91` / `+1.18` / `1685.0` |
| `PCG32` | `-0.85` / `-1.77` / `31.9` | `-0.16` / `-0.24` / `80.1` | `-0.20` / `+0.46` / `170.9` | `-1.51` / `-0.44` / `852.0` |

**Result:** Unbiased across all 36 `(generator, P)` cells (`RA64(v1.0-rc)` `max |z_Bnc| = 0.71`, `RA32(v1.0-rc)` `max |z_Bnc| = 0.73`).

## Workload 2: Bounded-Burst $\pi$ (`K=4`, `2M` Darts) & 2D Ising Metropolis at Onsager $T_c$

- **2A:** `1,000,000` independent bursts `(key, burst_id)` × `K=4` (`2,000,000` darts).
- **2B:** $32 \times 32$ periodic 2D checkerboard Ising lattice at $T_c = 2/\ln(1+\sqrt{2}) \approx 2.269185$, `2,000` thermalization + `8,000` measurement sweeps (`40` blocks of `200` sweeps for autocorrelation-aware SE).

| Generator | $\hat{\pi} \pm \text{SE}$ (2A) | `z_Pi` | ns/burst | Ising $\langle E/N \rangle \pm \text{SE}$ (2B) | Ising $\langle |M|/N \rangle \pm \text{SE}$ (2B) | ns/sweep |
| --- | --- | ---: | ---: | --- | --- | ---: |
| **`RA64(v1.0-rc)`** | `3.140248 +/- 0.001162` | `-1.16` | `7.5` | `-1.43920 +/- 0.00502` | `0.67097 +/- 0.01180` | `6652.7` |
| **`RA32(v1.0-rc)`** | `3.143574 +/- 0.001160` | `+1.71` | `17.7` | `-1.43288 +/- 0.00590` | `0.64889 +/- 0.01863` | `8281.2` |
| `RA64-buf(v0.9)` | `3.141442 +/- 0.001161` | `-0.13` | `36.6` | `-1.43558 +/- 0.00602` | `0.66071 +/- 0.01491` | `11358.8` |
| `RA32-N256(buf)` | `3.141380 +/- 0.001161` | `-0.18` | `49.2` | `-1.42410 +/- 0.00640` | `0.62370 +/- 0.01810` | `14056.1` |
| `RA32x32-vec` | `3.140986 +/- 0.001161` | `-0.52` | `51.1` | `-1.44063 +/- 0.00619` | `0.66391 +/- 0.01635` | `11992.9` |
| `RA32-rtl` | `3.141724 +/- 0.001161` | `+0.11` | `165.7` | `-1.43841 +/- 0.00497` | `0.67443 +/- 0.01265` | `13794.8` |
| `xoshiro256++` | `3.139722 +/- 0.001162` | `-1.61` | `28.9` | `-1.42657 +/- 0.00699` | `0.61934 +/- 0.02103` | `11999.3` |
| `Philox4x32` | `3.141182 +/- 0.001161` | `-0.35` | `57.4` | `-1.42694 +/- 0.00745` | `0.62862 +/- 0.02241` | `23229.6` |
| `PCG32` | `3.141852 +/- 0.001161` | `+0.22` | `26.8` | `-1.42751 +/- 0.00685` | `0.63354 +/- 0.01859` | `16775.8` |

**Result:** All 9 generator entries unbiased in both $\hat{\pi}$ (`|z| <= 1.71`) and critical 2D Ising observables.

## Workload 3: Quantitative Finance Arithmetic Asian Option GBM (`200,000` Paths × `16` Steps)

$S_0=100, K=100, r=0.05, \sigma=0.20, T=1.0$, per-path 2D `(key, path_id)` seeding with exact Box-Muller normal transforms.

| Generator | Price $\pm$ SE | `z` vs `xoshiro256++` | ns/path |
| --- | --- | ---: | ---: |
| **`RA64(v1.0-rc)`** | `6.07280 +/- 0.01880` | `+0.37` | `334.0` |
| **`RA32(v1.0-rc)`** | `6.03754 +/- 0.01875` | `-0.96` | `375.4` |
| `RA64-buf(v0.9)` | `6.07286 +/- 0.01874` | `+0.37` | `690.6` |
| `RA32-N256(buf)` | `6.03154 +/- 0.01871` | `-1.19` | `657.4` |
| `RA32x32-vec` | `6.04449 +/- 0.01871` | `-0.70` | `602.1` |
| `RA32-rtl` | `6.05051 +/- 0.01876` | `-0.47` | `1004.4` |
| `xoshiro256++` | `6.06298 +/- 0.01873` | `0.00` | `758.6` |
| `Philox4x32` | `6.03410 +/- 0.01869` | `-1.09` | `879.3` |
| `PCG32` | `6.08209 +/- 0.01881` | `+0.72` | `656.9` |

**Result:** Full statistical consensus across all 9 entries (`|z| <= 1.19`).

## Workload 4: Branching Tree Scheduler Invariance & Fisher-Yates Data Shuffling

- **4A (Scheduler Invariance):** `200` stochastic binary trees (`1,023` nodes each, variable burst `1..4` draws/node) keyed solely by 2D `(tree_key, node_id)` and executed under `DFS`, `BFS`, and pseudo-random `Work-Stealing` order.
- **4B (Fisher-Yates Shuffling):** `4,096` shuffles of `1,024` `uint32_t` elements using Lemire unbiased bounded multiply-shift.

| Generator | `DFS == BFS == WorkSteal` Checksum (4A) | Invariance | us/tree | Shuffle $\chi^2(\text{df}=1023)$ (4B) | ns/elem |
| --- | --- | --- | ---: | ---: | ---: |
| **`RA64(v1.0-rc)`** | `0x4b0f4c3b0dd027a9` | **`BIT-EXACT`** | `11.68` | `982.50` | `1.41` |
| **`RA32(v1.0-rc)`** | `0x81c51fcd9709fe07` | **`BIT-EXACT`** | `19.75` | `1033.50` | `1.92` |
| `RA64-buf(v0.9)` | `0x2ce5021af861d89d` | **`BIT-EXACT`** | `44.01` | `1038.00` | `5.65` |
| `RA32-N256(buf)` | `0xbd0fd42147990864` | **`BIT-EXACT`** | `56.97` | `998.00` | `6.39` |
| `RA32x32-vec` | `0x690a2eefff22df21` | **`BIT-EXACT`** | `65.10` | `1066.00` | `2.54` |
| `RA32-rtl` | `0x12a9d2d5ea57aa8b` | **`BIT-EXACT`** | `214.60` | `1045.50` | `5.07` |
| `xoshiro256++` | `0xb75a6d293ec51178` | **`BIT-EXACT`** | `38.79` | `1024.50` | `3.25` |
| `Philox4x32` | `0x989092d53a1bee4b` | **`BIT-EXACT`** | `76.94` | `1006.00` | `6.89` |
| `PCG32` | `0xbe510736dbfca942` | **`BIT-EXACT`** | `28.69` | `964.50` | `2.48` |

**Result:** `0`-bit difference across `DFS`, `BFS`, and `Work-Stealing` schedules for every generator, and unbiased Fisher-Yates uniformity across all 9 entries (`RA64(v1.0-rc)` `982.50`, `RA32(v1.0-rc)` `1033.50`).

## API Contract Diagnostic (`ra_sfpu_init_2d`)

Initial testing passed raw stride-1 trajectory IDs (`addr = 1, 2, 3, ...`) directly into `ra_sfpu_init_2d(st, key, addr)`. Because the SFPU lane origin computes `r4 = k1 + lane` (`lane = 0..31`), adjacent stride-1 `k1` values shared 31/32 shifted lanes, immediately exposed by Workloads 1 (`z = -4.49`), 2A (`z = -3.46`), and 3 (`z = +3.07`). Pre-mixing `(key, addr)` via `ra_sfpu_fmix32` (matching the Tenstorrent tile/face key schedule) restored full statistical unbiasedness (`z = -0.04`, `-0.52`, `-0.70`), and the invariant is documented directly in [`family/ra32x32_vec/ra32x32_vec.h`](../../family/ra32x32_vec/ra32x32_vec.h).
