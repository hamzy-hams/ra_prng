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

## Cross-Family Statistical Matrix (2026-12-24..26 VPS Full-Suite Complete Archive)

| Variant | FFI Speed (MiB/s) | PractRand | `gjrand --standard` (`normal` / `bitrev32`) | `NIST STS` (`100x1M`) | `modlin` (`F_p` / `F_2`) | `coll-birth` (`64x1` / `32x2`) |
| --- | ---: | --- | --- | --- | --- | --- |
| **`RA64` *(register-resident `v1.0.0-rc`)*** (`family/ra64/`, 3-mul init + 0-MUL 64-bit ARX core, `32 B`) | `9482` *(local 1D)* | Local **`9/9` (`26 GiB`, 1D+2D) PASS** + VPS **`10/10` 2D `4 GiB` PASS** + **`1 TiB x2` PASS** | **PASS** (`P=0.0592` / `P=0.0592`; `slicerda` `p=0.00468`) | **PASS** (`normal` 2 sub-templates `95/100, p_T>=0.137`; `bitrev32` 3 sub-templates `93..95/100, p_T>=0.137`) | `corank=0, p=1` / `corank=1, p=0.7112` | `0 coll, p=0.5` / `849, p=0.7267` |
| **`RA32` *(register-resident `v1.0.0-rc`)*** (`family/ra32/`, 4-mul init + 0-MUL 32-bit ARX core, `24 B`) | `2703` *(local 1D)* | Local **`9/9` (`26 GiB`, 1D+2D) PASS** + VPS **`10/10` 2D `4 GiB` PASS** + **`1 TiB x2` PASS** | **PASS** (`13/13 P=0.805` / `12/13 P=0.558`) | **PASS** (`normal` `188/188`, `0` starred; `bitrev32` `188/188`, `0` starred) | `corank=0, p=1` / `corank=2, p=0.1336` | `0 coll, p=0.5` / `853, p=0.6795` |
| **`RA32` *(buffered baseline)*** (`legacy/ra32_v3_buffered`, `C6_L2_R9_N256_B256`) | `1549.5` | `BigCrush` 3-mode + `SmokeRand full` archived | **PASS** (archived) | **PASS** (archived) | `corank=0, p=1` / `corank=2, p=0.1336` | `0 coll, p=0.5` / `893, p=0.1962` |
| **`RA64` *(buffered forensic)*** (`legacy/ra64_v3_buffered`, `C6_L2_R9_64`) | `3848.1` | `v0.9.0-rc` **`1 TiB x2` PASS** + **`12/12` 2D/downscaled `4 GiB` PASS** | `v0.9.0-rc` **FAIL (`slicerda`, `P=2.56e-16`)**; `v0.9.1-rc` **PASS** (`P=0.387` / `P=0.805`, archived; register-resident rebuild pending) | **PASS** (`normal` `p_T>=0.33`; `bitrev32` `0` starred) | `corank=0, p=1` / `corank=1, p=0.7112` | `0 coll, p=0.5` / `887, p=0.2568` |
| **`RA4x32`** *(portable `4x32b` `0-MUL/0-u64`, `v1.0.0-rc`)* (`family/ra4x32/`, `24 B`) | `2915` *(local 1D STRICT)* | Local **`9/9` (`22 GiB`, 1D+2D) PASS** + VPS **`10/10` 2D `4 GiB` PASS** + **`1 TiB x2` PASS** | **PASS** (`10/13 P=0.0756` / `11/13 P=0.272`) | **PASS** (`normal` 2 border `95/100, p_T>=0.475`; `bitrev32` `188/188`, `0` starred) | `corank=0, p=1` / `corank=0, p=1` | `0 coll, p=0.5` / `840, p=0.8189` |
| **`RA32x32-vec`** (`RA32x32-vec`) | `2256.0` | **`128 GiB x2` PASS** | **PASS** (`P=0.104` / `P=0.0384`) | **PASS** (`normal` 1 border `95/100, p_T=0.494`; `bitrev32` 1 border `59/64, p_T=0.276`) | `corank=0, p=1` / `corank=1, p=0.7112` | `0 coll, p=0.5` / `840, p=0.8189` |
| **`RA32-rtl`** (`RA32-rtl`) | `1235.1` | **`128 GiB x2` PASS** | **PASS** (`13/13`, `P=0.888` / `P=0.807`) | **PASS** (`normal` `188/188`, `0` starred; `bitrev32` 1 border `NonOverlappingTemplate 95/100, p_T=0.740`) | `corank=0, p=1` / `corank=1, p=0.7112` | `0 coll, p=0.5` / `841, p=0.8097` |

### Blackman–Vigna HWD `1 TiB`, Exact 48-bit Poisson Collision, SmokeRand & BigCrush (VPS 2026-12-25..26 — Complete)

| Variant | HWD `1 TiB` final `p` (min category `p`) | Poisson coll. 16 seeds pooled (`λ=448.02`) | `SmokeRand brief` (`28` subtests) | `SmokeRand full` (`65` subtests, `1–2 TiB`) | `SmokeRand coll64dec` (`2 TiB`, `λ=4`) | `TestU01 BigCrush` (`normal` / `bitrev` / `lsb`, `160` stats each) |
| --- | --- | --- | --- | --- | --- | --- |
| **`RA64` *(register-resident `v1.0.0-rc`)*** | **PASS** `0.599` (`0.167`) | **PASS** `425`, `p=0.287` (`16/16` seeds PASS) | **PASS** `28/28` (`Quality 4.00`, `3m32s`) | **PASS** `65/65` (`Quality 4.00`, `2h30m`) | **PASS** `ncoll=3`, `p=0.433` (`1-p=0.567`, `34m52s`) | **PASS** (`All tests were passed` × 3 modes `480/480`: `4h23m` / `4h37m` / `4h39m` CPU; 32b slices `high32`/`mid32`/`low32` PASS `0 < 1e-4`, 3 mild `3.1e-4..9.5e-4`) |
| **`RA32` *(register-resident `v1.0.0-rc`)*** | **PASS** `0.520` (`0.137`) | **PASS** `426`, `p=0.309` (`16/16` seeds PASS) | **PASS** `28/28` (`Quality 4.00`, `4m15s`) | **PASS** `64/65` + 1 mild `gap16_count0 p=9.17e-4` (`Failed: 0`, `Quality 4.00`, `3h02m`) | **PASS** `ncoll=1`, `p=0.0916` (`1-p=0.908`, `57m45s`) | **PASS** (`All tests were passed` × 3 modes `480/480`: `4h37m` / `4h57m` / `5h08m` CPU) |
| **`RA4x32` *(portable `4x32b` `v1.0.0-rc`)*** | **PASS** `0.626` | **PASS** `499`, `p=0.0188` (`16/16` seeds PASS) | **PASS** `28/28` (`Quality 4.00`) | **PASS** `65/65` (`Quality 4.00`) | **PASS** `ncoll=1`, `p=0.0916` (`1-p=0.908`) | **PASS** (`All tests were passed` × 3 modes `480/480`) |
| `RA32` *(buffered baseline)* | **PASS** `0.907` (`0.378`) | **PASS** `438`, `p=0.657` (`16/16` seeds PASS) | **PASS** `28/28` (`Quality 4.00`) | **PASS** `65/65` (`Quality 4.00`, `3h39m`) | **PASS** `ncoll=6`, `p=0.889` (`1-p=0.111`) | **PASS** (`normal` `159/160` + 1 mild `CollisionOver t=3 p=0.9998`; `bitrev` `All passed`; `lsb` `159/160` + 1 mild `Permutation t=5 p=0.9994`) |
| `RA64` `v0.9.0-rc` | **PASS** `0.393` (`0.0952`) | **PASS** `447`, `p=0.987` (`16/16` seeds PASS) | skipped (blocked by `slicerda`) | skipped (blocked by `slicerda`) | skipped (blocked by `slicerda`) | skipped (blocked by `slicerda`) |
| `RA32x32-vec` | **PASS** `0.512` (`0.134`) | **PASS** `416`, `p=0.134` (`16/16` seeds PASS) | **PASS** `28/28` (`Quality 4.00`) | **PASS** `65/65` (`Quality 4.00`, `4h01m`) | **PASS** `ncoll=3`, `p=0.433` (`1-p=0.567`) | **PASS** (`All tests were passed` × 3 modes: `4h55m` / `5h01m` / `5h34m` CPU) |
| `RA32-rtl` | **PASS** `0.887` (`0.353`) | **PASS** `435`, `p=0.558` (`16/16` seeds PASS) | **PASS** `28/28` (`Quality 4.00`) | **PASS** `65/65` (`Quality 4.00`, `3h24m`) | **PASS** `ncoll=5`, `p=0.785` (`1-p=0.215`, `1h07m`) | **PASS** (`normal` `159/160` + 1 mild `CollisionOver t=21 p=0.9998`; `bitrev` `All passed`; `lsb` `All passed`: `4h29m` / `4h48m` / `5h13m` CPU) |

Raw: [`statistical/ra64_v1/`](statistical/ra64_v1/), [`statistical/ra32_v1/`](statistical/ra32_v1/), `statistical/<variant>/HWD_1TiB.txt`, [`statistical/poisson_boundary_16seeds.csv`](statistical/poisson_boundary_16seeds.csv), `statistical/<variant>/SmokeRand_brief.txt`, `statistical/<variant>/SmokeRand_full.txt`, `statistical/<variant>/SmokeRand_coll64dec_2TiB.txt`, `statistical/<variant>/TestU01_BigCrush_*.txt`.

## Four-Organ Ablation & State-Footprint Progression

### Structural Necessity of the Four Canonical Organs

| Organ | Role | Ablation / Defect Evidence | Restoration / Surviving Floor |
| --- | --- | --- | --- |
| **1. Upstream 2D Coordinate Mixer** | Injects `(key, addr)` bijectively (`fmix32` / `Opsi_A3`) | Dropping `xs_in >> 13` (`R4`) triggers `FAIL @ 256 MiB` (`corr_bitplane`, `N=4`) | Full `Opsi_A3` + `xs_in >> 13` passes all 2D `corr_*` regimes |
| **2. Odd-Increment Cycle-Weyl Anchor** | Guarantees lower-bound period across cycles (`C6` 256-bit split-carry) | Removing cross-cycle Weyl (`C4` Dead-`L`) causes 32-bit `cons` $\rho$-collision `FAIL @ 64 KiB–64 MiB` across `N=1..256` | `C6` restores exact period lower bound $P_{\min} \ge (N-1)\cdot 2^{256}$ words |
| **3. Closed-Loop Nonlinear State Transition** | Couples running accumulator `s` back into state transition (`T`) | Dropping `s` (`R6`) fails `6/6` `corr_*` at `256 KiB–1 MiB`; open-loop polynomial `M[i]` without `s` feedback (`RA64 v0.9.0-rc`) fails `gjrand slicerda` (`P=2.56e-16`) | Closing `s_next` feedback (`RA64 v0.9.1-rc`) clears `12/12` `slicerda` + `pmcp`; `RA32`, `RA32x32-vec`, and `RA32-rtl` pass full Tier-3 VPS suite |
| **4. Irreducible Output Scrambler** | Off-path whitening (`R9`, `31 AND/word`) | Dropping `rot32(u, 11)` (`R10`) or `xs_out >> 17` (`R11`) triggers epistatic `BCFN` collapse `FAIL @ 256 MiB` (`corr_bitplane`) | All 9 `R9` operations required; `30/30` zero-FAIL Tier-1+ and full Tier-3 VPS PASS |

### Evolutionary State-Footprint Progression (`3,520 B` -> Register-Resident)

| Generation / Morphology | Location | State Footprint | Array / Branch Profile | Tier-3 VPS Status |
| --- | --- | ---: | --- | --- |
| `RA-Core v2` (`W2_D2_xag_opt`) | `family/legacy/ra_core_v2/` (`src/ra_core/`) | `3,520 B` | Dual `M[256]` + `L[256]` swap-free lag-2 buffer | Production `main` baseline (frozen) |
| `RA32` buffered (`C6_L2_R9`) | `family/legacy/ra32_v3_buffered/` | `2,176 B` (`N256_B256`) .. `128 B` (`N1`) | Single `M[N]` (`L[]` eliminated by `C6+L2+R9`), Stage-1/2 branch | **Full Tier-3 VPS PASS** (`BigCrush` 3/3, `SmokeRand full` 65/65, `coll64dec 2 TiB`, `HWD 1 TiB`, Vigna) |
| `RA64` buffered (`v0.9.1-rc`) | `family/legacy/ra64_v3_buffered/` | `104 B` | `M[4]+L[4]` 4-slot closed-loop buffer | Forensic archive (`gjrand` 12/12 + Z3 `UNSAT`; superseded by register-resident rebuild) |
| `RA32x32-vec` (`12c` VPU) | `family/ra32x32_vec/` | `3 × 32`-lane vector regs (`0 B` RAM) | `0` array, `0` branch, `0-mul`, `0-rot` | **Full Tier-3 VPS PASS** (`BigCrush` 3/3, `SmokeRand full` 65/65, `coll64dec 2 TiB`, `HWD 1 TiB`, Vigna) |
| `RA32-rtl` (`SPN64_N1` FPGA) | `family/ra32_rtl/` | `192-bit` flip-flops (`0` BRAM) | `0` BRAM, `0` DSP, `144` AND gates (`MD=2`) | **Full Tier-3 VPS PASS** (`BigCrush` 3/3, `SmokeRand full` 65/65, `coll64dec 2 TiB`, `HWD 1 TiB`, Vigna) |
| `RA64` *(register-resident `v1.0.0-rc`)* | `family/ra64/` | `4 × u64` (`32 B` scalar regs) | `0` array `M[]`, `0` hot-loop branch, `0-MUL` core (`12` x86-64 / `14` RV64 insns) | **Full Tier-3 VPS PASS** (`PractRand 1 TiB x2`, `HWD 1 TiB p=0.599`, `BigCrush` 6/6 `480/480` + 3 slices, `SmokeRand full` 65/65, `coll64dec 2 TiB p=0.433`, `Z3 UNSAT`, `10/10` 2D, `gjrand`, `NIST`, Vigna, `16/16` Poisson, 4 workloads) |
| `RA32` *(register-resident `v1.0.0-rc`)* | `family/ra32/` | `u64 + 4 × u32` (`24 B` scalar regs) | `0` array `M[]`, `0` hot-loop branch, `0-MUL` core + `AVX2 x8` (`12.92 GiB/s` Batch2KB) | **Full Tier-3 VPS PASS** (`PractRand 1 TiB x2`, `HWD 1 TiB p=0.520`, `BigCrush` 3/3 `480/480`, `SmokeRand full` 64/65 + 1 mild `9.17e-4` [`Quality 4.00`], `coll64dec 2 TiB p=0.0916`, `Z3 UNSAT`, `10/10` 2D, `gjrand`, `NIST`, Vigna, `16/16` Poisson, 4 workloads) |
| `RA4x32` *(portable `4x32b` `v1.0.0-rc`)* | `family/ra4x32/` | `6 × u32` (`24 B` VGPRs -> `16 B/step`) | `0` array `M[]`, `0` branch, **100% `0-MUL` & `0-u64`** (`CPU == CUDA T4 == WebGPU WGSL`) | **Full Tier-3 VPS PASS** (`PractRand 1 TiB x2`, `HWD 1 TiB p=0.626`, `BigCrush` 3/3 `480/480`, `SmokeRand full` 65/65, `coll64dec 2 TiB p=0.0916`, `Z3 UNSAT`, `10/10` 2D, `gjrand`, `NIST`, Vigna, `16/16` Poisson, `1M` 2D SAC `0.22 pp`, T4 Stage-2C `G4=4,412 MPaths/s`, `0` spills) |

## Zapparoli-Style Decade Residual `p`-Value Distribution

Disjoint two-sided residual $r = \min(p, 1-p)$ counts across all five completed morphologies (`RA64 v1.0.0-rc`, `RA32 v1.0.0-rc`, `RA32` buffered baseline, `RA32x32-vec`, `RA32-rtl`), computed directly from the archived raw logs (`0` tail failures $< 10^{-4}$ across all `4,745` statistics):

| Suite (`N` stats/variant) | Variant | $[10^{-1}, 0.5]$ | $[10^{-2}, 10^{-1})$ | $[10^{-3}, 10^{-2})$ | $[10^{-4}, 10^{-3})$ | $< 10^{-4}$ | Min residual $r$ (test) |
| --- | --- | ---: | ---: | ---: | ---: | ---: | --- |
| **`TestU01 BigCrush`** (`3×160 = 480`*) | `RA64 v1.0.0-rc` | — | — | `480` ($\ge 10^{-3}$) | `0` | `0` | $\ge 10^{-3}$ (`0` reported anomalies across 3 modes) |
| | `RA32 v1.0.0-rc` | — | — | `480` ($\ge 10^{-3}$) | `0` | `0` | $\ge 10^{-3}$ (`0` reported anomalies across 3 modes) |
| | `RA32` *(buffered)* | — | — | `478` ($\ge 10^{-3}$) | `2` | `0` | `2.00e-4` (`normal: CollisionOver t=3`, `p=0.9998`) |
| | `RA32x32-vec` | — | — | `480` ($\ge 10^{-3}$) | `0` | `0` | $\ge 10^{-3}$ (`0` reported anomalies across 3 modes) |
| | `RA32-rtl` | — | — | `479` ($\ge 10^{-3}$) | `1` | `0` | `2.00e-4` (`normal: CollisionOver t=21`, `p=0.9998`) |
| **`SmokeRand full`** (`65`, `1–2 TiB`) | `RA64 v1.0.0-rc` | `47` | `16` | `2` | `0` | `0` | `7.00e-3` (`bspace21_3d_high`, `p=0.007`) |
| | `RA32 v1.0.0-rc` | `54` | `9` | `1` | `1` | `0` | `9.17e-4` (`gap16_count0`, `p=9.17e-4`) |
| | `RA32` *(buffered)* | `49` | `16` | `0` | `0` | `0` | `1.00e-2` (`collover5_8d`, `p=0.01`) |
| | `RA32x32-vec` | `49` | `16` | `0` | `0` | `0` | `1.80e-2` (`hamming_ot_low8`, `p=0.018`) |
| | `RA32-rtl` | `48` | `16` | `1` | `0` | `0` | `5.00e-3` (`bspace32_2d`, `p=0.995`) |
| **`SmokeRand brief`** (`28`) | `RA64 v1.0.0-rc` | `27` | `1` | `0` | `0` | `0` | `8.30e-2` (`linearcomp_mid`, `p=0.917`) |
| | `RA32 v1.0.0-rc` | `24` | `4` | `0` | `0` | `0` | `1.30e-2` (`mod3`, `p=0.013`) |
| | `RA32` *(buffered)* | `19` | `8` | `1` | `0` | `0` | `9.00e-3` (`byte_freq`, `p=0.991`) |
| | `RA32x32-vec` | `21` | `6` | `1` | `0` | `0` | `5.00e-3` (`bspace32_2d`, `p=0.995`) |
| | `RA32-rtl` | `18` | `8` | `2` | `0` | `0` | `3.00e-3` (`bspace32_2d`, `p=0.003`) |
| **`NIST STS`** (`2×188 = 376` $p_T$) | `RA64 v1.0.0-rc` | `309` | `60` | `6` | `1` | `0` | `1.84e-4` (`normal: NonOverlappingTemplate`, `p=0.000184`) |
| | `RA32 v1.0.0-rc` | `304` | `61` | `10` | `1` | `0` | `9.54e-4` (`normal: RandomExcursionsVariant`, `p=0.000954`) |
| | `RA32` *(buffered)* | `302` | `67` | `7` | `0` | `0` | `1.90e-3` (`normal: NonOverlappingTemplate`, `p=0.001895`) |
| | `RA32x32-vec` | `301` | `66` | `9` | `0` | `0` | `3.16e-3` (`normal: RandomExcursionsVariant`, `p=0.003161`) |
| | `RA32-rtl` | `306` | `64` | `5` | `1` | `0` | `5.49e-4` (`normal: RandomExcursions`, `p=0.000549`) |

*\*TestU01 summary mode emits exact $p$-values only outside $[0.001, 0.9990]$ ($r < 10^{-3}$). Pooled across all five completed variants (`2,400` BigCrush statistics), `3` mild anomalies appear in $[10^{-4}, 10^{-3})$ vs `4.32` expected under uniform $U(0,1)$ (`0/960` on register-resident `RA64`/`RA32` `v1.0.0-rc`), and `0` fall below $10^{-4}$.*

## Active Tier-3 Defect Finding (`RA64 v0.9.0-rc` `gjrand slicerda`)

- Under strict `1 FAIL = FAIL` policy (`docs/TESTING_SOP.md`), `RA64 v0.9.0-rc` is **blocked from promotion** despite passing `PractRand 1 TiB x2`, `12/12` 2D/downscaled `4 GiB` PractRand regimes, `vigna/modlin-rs`, `vigna/coll-birth-rs`, and `NIST STS`.
- **`gjrand --standard` `slicerda`** caught a Grade 16 failure (`P = 2.56e-16`, slice bit `8`, lag `128 = 32 x 4`), reproducible on seeds `0`, `1`, `0xCAFEBABE`, and `0xCAFEBABF`.
- **Root cause:** Open-loop second-order polynomial update across `N=4` slots sharing one constant `step_l` (`M[i] = rotl64(mv, 37) + L[i]; L[i] += step_l`) without nonlinear `s`/`c` feedback into `M[i]` (unlike `RA32`). Closing the feedback loop (`M[i] = mv + rotl64(L[i] ^ s_next, 29)` and `cons ^= rotl64(bm, 21) + s_next + L[0]` at `i == 3`) in [`family/legacy/ra64_v3_buffered/ra64.h`](../family/legacy/ra64_v3_buffered/ra64.h) (`v0.9.1-rc`, archived buffered 4-slot baseline) passes Z3 640-bit 4-step bijectivity (`UNSAT`), `gjrand slicerda` (`12/12` across 6 seeds × `{normal, bitrev32}`, `P = 0.086..0.484`), `gjrand pmcp --standard` (`12/12`, `0x1234` archived at `P = 0.387` / `P = 0.805`), and local `4 GiB` PractRand (`9/9`); full VPS suite execution is deferred to the upcoming register-resident `family/ra64/` candidate.

## Speed, Workloads & Hardware Summaries (`2026-12-24..25`)

### Executive Speed & Positioning Matrix (Local Tiger Lake `i3-1115G4`, `LFENCE+RDTSCP` 64-Epoch)

Full cross-machine (`VPS 8-vCPU` + `Local i3-1115G4`) tables, compiler-profile notes, and `RawCV%`/`IQRCV%` stability data live in [`speed/cycle_stability_v3.md`](speed/cycle_stability_v3.md) (§§1–2.2).

| Domain / Regime | Active RA Family Champion | Measured Speed | External Baseline Comparison (Fair Context) |
| --- | --- | --- | --- |
| **1D `STRICT` Scalar (`u64`, 256-bit state)** | **`RA64(v1.0-rc)`** (`32 B`, `0-MUL`) | **`2.41 cyc/u64`** (`0.30 C/B`, `9.25 GiB/s`) | Beats `sfc64` (`2.60c`), `xoshiro256++` (`3.04c`), `xoshiro256**` (`3.17c`), and `SplitMix64` (`3.46c` `STRICT`; `-O3` `0.99–1.60c` is auto-vec). Only `wyrand` (`2.10c`, `8 B` 64-bit state, `128-bit mulx`) is faster in 1D scalar |
| **2D Addressable `K=1 -> K=1024` (`u64`)** | **`RA64(v1.0-rc)`** (`32 B`, `0-MUL` core) | **`2.55c` (`K=1`) -> `1.54c` (`K=4`) -> `0.69c` (`K=255`, `32.22 GiB/s`) -> `0.63c` (`K=1024`, `35.53 GiB/s`)** | Beats `xoshiro256++` (`3.65c / 2.15c / 1.01c`), `Squares64` (`4.36c / 3.76c / 4.08c`), and legacy `RA64-buf` (`3.51–8.44c`) across every regime |
| **Native 32-bit 2D OTF & `AVX2` (`u32`)** | **`RA32(v1.0-rc)`** (`24 B`, `0-MUL` core) | **`2.21c` (`K=1`)**, `1.57c` (`K=4` AVX2), **`0.85c` (`Batch2KB` `AVX2x8` = `12.92 GiB/s`)** | `4.6x` faster than `Philox4x32-10` at `K=1` (`10.22c`); scalar 1D (`4.22c`) is slower than `PCG32` (`3.60c`) & `RA64` (`~1.20c/32b`) — use `RA32` for native 32-bit shaders/SIMD/MCUs |
| **AI VPU (`Tenstorrent Tensix SFPU`)** | **`RA32x32-vec`** (`0-MUL`, `0-ROT`, `3 LREG`) | **`12.00 cyc/row`** (`WH/BH/QSR`); **`22.0–27.1 GiB/s`** C auto-vec (`Batch2KB`) | `2.14x–2.51x` dropout tile speedup vs `TT_Wang2` (`35–37 cyc/row`); `QSR PR#70800` fails PractRand at `16 MB` |
| **FPGA / ASIC (`0-DSP`, `0-BRAM`)** | **`RA32-rtl`** (`ra32_steady` / `ra_rtl_spn_n1`) | **`272` / `824 LUT4` @ `121.1` / `124.4 MHz`** | `18.2x` smaller (`55.1x` steady datapath) and `8.4x` faster than `Philox2x32-6 -nodsp` (`14,988 LUT4 @ 14.8 MHz`) |
| **Multi-Core CPU OpenMP (`2C/4T` `i3-1115G4`)** | **`RA64(v1.0-rc)`** & **`RA32(AVX2x8)`** | **`77.58 GiB/s`** (`M2` 2D `K=256` `4T_smt`, `2.41x`); **`14.70 GiB/s`** (`M3` `64 MiB` DRAM `AVX2x8`); **`3.35 ms`** (`2.91x`) live `schedule(dynamic, 1)` `BIT-EXACT` | Beats `xoshiro256++` (`66.51 GiB/s`), `wyrand` (`21.86 GiB/s`, `3.55x`), `Squares64` (`12.18 GiB/s`, `6.37x`), `Philox4x32-7` (`9.21–16.6 GiB/s`), and `Philox4x32-10` (`8.77–11.0 GiB/s`). In scalar `M1_STRICT_1D` `4T_smt`, 8 B `wyrand` (`22.02 GiB/s`) slightly edges `RA64` (`21.49 GiB/s`); all scalar 64-bit stores saturate the same `~12.3 GiB/s` DDR4 write ceiling at `2T_phys` |
| **GPU CUDA SIMT (`NVIDIA Tesla T4` `sm_75`, `40` SMs)** | **`RA32x32-vec`**, **`RA64(v1.0-rc)`**, & **`RA4x32(v1.0-rc)`** (`0` spills) | **`RA32x32-vec`**: `1,945–2,023 GB/s` (`G2a`) / `1,800–1,870 GB/s` (`G2b`); **`RA64`**: `1,837–1,920 GB/s` (`G2a`) / `1,743–1,815 GB/s` (`G2b`); **`RA4x32`** (`0-MUL/0-u64`): **`4,412.0 MPaths/s`** (`G4` Asian GBM FP32), `4.48 c/B` (`G1`), `1,503.0 / 1,392.6 GB/s` (`G2a/G2b`), `230.3 GB/s` (`G3b`) | **`RA32x32-vec` & `RA64`** rank **#1/#2** in 2D burst (`G2b`), beating `Philox-7` (`1,676–1,763 GB/s`) and `Philox-10` (`1,198–1,233 GB/s`). Portable `0-MUL/0-u64` **`RA4x32`** beats `Philox-10` (`4,156.8 MPaths/s`, `1,223 GB/s`) and `Philox-7` (`4,196.7 MPaths/s`) on real `G4` FP32 workload while matching `cuRAND_Philox` (`4,437.1`, `0.57%` gap) without `4.52 ms` `curand_init`; `Philox4x32` (`IMAD.HI`) leads short `G3a K=1/4` (`48–55` vs `30–41 GCoords/s`) |

- [`speed/cycle_stability_v3.md`](speed/cycle_stability_v3.md) — Complete cross-machine `LFENCE+RDTSCP` stability tables (`-O3` + `STRICT` 1D scalar reference + extended `K=8, 1024`), Section 3 OpenMP multi-core scaling (`1T / 2T_phys / 4T_smt`) & live `BIT-EXACT` work-stealing, plus Section 4 GPU CUDA SIMT (`NVIDIA Tesla T4` `sm_75`) shootout.
- [`workloads/workloads_v3.md`](workloads/workloads_v3.md) — 4 mandatory Tier-3 workloads (Monte Carlo Photon Transport $P \in \{0.50..0.98\}$, Bounded-Burst $\pi$ + $32 \times 32$ 2D Ising $T_c$, Asian Option GBM, and `BIT-EXACT` `DFS == BFS == Work-Stealing` branching tree + Fisher-Yates shuffling) including active `RA64(v1.0-rc)` and `RA32(v1.0-rc)`.
- [`hardware/hardware_synthesis_v3.md`](hardware/hardware_synthesis_v3.md) — FPGA/ASIC `Yosys 0.66` + `nextpnr-ecp5` (`RA32-rtl` `0-DSP/0-BRAM`) and Tenstorrent Tensix SFPU (`RA_SFPU v2`) physical hardware evidence.

## Legacy Archives Consolidated

- [`statistical/legacy/ra_prng2_original/`](statistical/legacy/ra_prng2_original/) — CSAI 2025 `ra_prng2` (`PractRand`, `TestU01`, `NIST STS`, `Dieharder`, `perf stat`).
- [`statistical/legacy/ra_prng3/`](statistical/legacy/ra_prng3/) — Experimental `ra_prng3` archive.
- [`statistical/legacy/ra_core_v2/`](statistical/legacy/ra_core_v2/) — Production `ra_core v2` (`PractRand 8 GiB`, `Dieharder 114`).
- [`competitors/`](competitors/) — External baseline comparisons (`xoshiro256**`, `PCG32`, `Philox4x32`, `ChaCha20`, `/dev/urandom`).

## Non-Escalating Intermediate PractRand Flags (VPS 2026-12-24)

- `RA64` `0x1234` (`1 TiB`): `[Low16/64]DC6-9x1Bytes-1` (`p=2.7e-3`, unusual) and `[Low16/64]BCFN(2+0,13-0,T)` (`p=1-5.6e-4`, unusual) — cleared before `512 GiB` and `1 TiB`.
- `RA64` `0xCAFEBABE` (`1 TiB`): `[Low1/64]DC6-9x1Bytes-1` (`p=1-2.2e-3`, unusual) and `[Low1/64]BCFN(2+1,13-0,T)` (`p=6.0e-4`, unusual at `512 GiB`) — cleared at `1 TiB`.
- `RA32x32-vec` `0xCAFEBABE` (`128 GiB`): `[Low1/64]Gap-16:A` (`p=1-4.8e-5`, mildly suspicious at `16 GiB`) — cleared at `32 GiB`; `BCFN(2+5,13-0,T)` (`p=5.0e-5`, unusual at `64 GiB`) — cleared at `128 GiB`.
- `RA64` `v1.0.0-rc` `0x1234` (`1 TiB`): `[Low1/64]Gap-16:A` (`p=1-8.1e-4`, unusual) and `[Low1/64]DC6-9x1Bytes-1` (`p=1-1.0e-3`, unusual) — cleared at `1 TiB` (`0` anomalies in `397` results).
- `RA64` `v1.0.0-rc` `0xCAFEBABE` (`1 TiB`): `BCFN(2+1,13-0,T)` (`p=1-3.6e-4`, unusual) and `[Low4/64]DC6-9x1Bytes-1` (`p=2.6e-3`, unusual) — cleared at `1 TiB` (`0` anomalies in `397` results).
- `RA32` `v1.0.0-rc` `0x1234` (`1 TiB`): `0` flagged lines across all checkpoints (`304` results at `1 TiB`).
- `RA32` `v1.0.0-rc` `0xCAFEBABE` (`1 TiB`): `BCFN(2+0,13-0,T)` (`p=8.8e-4`, unusual at `512 GiB`) — cleared at `1 TiB`; `[Low8/32]FPF-14+6/16:cross` (`p=1-1.8e-4`, unusual at `1 TiB`, non-escalating, `0` suspicious/FAIL).
- `RA32x32-vec` `0x1234`, `RA32-rtl` `0x1234`, `RA32-rtl` `0xCAFEBABE`: `0` flagged lines across all checkpoints.
