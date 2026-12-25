# RA64 (`RA64_C6_L2_R9_64`)

- **Version:** `0.9.1-rc` (pre-release on `exp/v3-fundamental`)
- **Morphology:** 64-bit native addressable 2D `(key, addr)` PRNG with lazy OTF `N=4` closed-loop state (`640-bit` bijective transition, exact minimum period $\ge 4 \times 2^{64} = 2^{66}$)
- **Standalone C99 Header:** [`ra64.h`](ra64.h) (`ra64_t`, `ra64_init_2d`, `ra64_init_seed64`, `ra64_eval_2d_k1`, `ra64_next_u64`, `ra64_self_test()`)
- **Golden KAT Vectors:** [`KAT.hex`](KAT.hex) (`64 x u64` for `seed64 = 0` and `0x1234`, parity-checked `4,096` words × `5` seeds against eager reference)
- **Central Benchmarks:** [`../../../benchmarks/statistical/ra64/`](../../../benchmarks/statistical/ra64/) · [`../../../benchmarks/SUMMARY.md`](../../../benchmarks/SUMMARY.md)

## Quick Usage (C99)

```c
#include "ra64.h"

ra64_t rng;
ra64_init_2d(&rng, 0xCAFEBABEULL, 0x00000001ULL);
uint64_t x = ra64_next_u64(&rng);
uint64_t k1 = ra64_eval_2d_k1(0xCAFEBABEULL, 0x00000001ULL);
```

## Closed-Loop Fix (`v0.9.0-rc -> v0.9.1-rc`)

`v0.9.0-rc` passed `PractRand 1 TiB x2`, `12/12` 2D/downscaled `4 GiB` regimes, `vigna/modlin-rs`, `vigna/coll-birth-rs`, and `NIST STS`, but failed `gjrand --standard` `slicerda` (`P = 2.56e-16`, Grade 16, bit `8`, lag `128 = 32 x 4`) due to an open-loop second-order polynomial update across the `N=4` slots sharing one constant `step_l`.

`v0.9.1-rc` closes the nonlinear state feedback loop while preserving full 10-word `640-bit` bijectivity (`Z3 UNSAT` over $2^{640}$ states) and exact minimum period $\ge 2^{66}$:
- **Non-degenerate 2D init (`ra64_init_from_h` & `ra64_eval_2d_k1`):** `s_0 = rotl64(h, 19) ^ 0x243F6A8885A308D3`, `cons_0 = (h ^ 0x94D049BB133111EB) | 1`, `step_l = (h ^ 0x9E3779B97F4A7C15) | 1` (eliminates `v0.9.0-rc`'s constant `a_0 = h ^ (h ^ C)` degeneracy at `t = 0` / `K = 1`).
- **Closed-loop slot update:** `M[i] = mv + rotl64(lv ^ s_next, 29)`, `L[i] = lv + step_l`.
- **Cycle-boundary `cons` feedback (`i == 3`):** `bm = b ^ (b >> 26); cons ^= rotl64(bm, 21) + s_next + L[0];` (injects nonlinear feedback into `cons` while keeping backward peeling strictly unique).

## Verified Local Gates (`v0.9.1-rc`)

- **Tier 0:** Zero-warning `-std=c99 -O2 -Wall -Wextra -Werror -pedantic` + ASan/UBSan clean (`ra64_self_test() == 0`), `4,096`-word × `5`-seed bit-exact parity (`lazy OTF == eager == eval_2d_k1`, `0` mismatches).
- **Formal Verification:** 1-step joint transition and full 10-word `640-bit` 4-step transition verified bijective (`Z3 UNSAT`, single-SCC closed-loop nonlinear feedback).
- **`gjrand --standard` (`pmcp`, `1 GiB` × `6` mandatory seeds × `2` orientations = `12/12 PASS`):**
  - Seeds `{0, 1, 0x1234, 0xCAFEBABE, 0xCAFEBABF, 0xFFFFFFFFFFFFFFFF}` in both `normal` and `bitrev32`: overall `P = 0.387..0.966 : ok`, `0` grade $\ge 2$ anomalies (`slicerda` `12/12 PASS`, `P = 0.086..0.484`).
  - Archived `seed=0x1234` reports: [`gjrand_standard_normal.txt`](../../../benchmarks/statistical/ra64/gjrand_standard_normal.txt) (`P = 0.387`) and [`gjrand_standard_bitrev.txt`](../../../benchmarks/statistical/ra64/gjrand_standard_bitrev.txt) (`P = 0.805`).
- **Local `PractRand` (`4 GiB` × `9` regimes = `36 GiB` total, `0` anomalies / 279 tests at `4 GiB`):**
  - 1D continuous: `seed=0x1234` (`4 GiB` CLEAN), `seed=0xCAFEBABE` (`4 GiB` CLEAN).
  - 2D adversarial & downscaled-$N$: `seq_addr_k1`, `seq_addr_k4`, `seq_key_k1`, `gray_addr_k1`, `bitplane_2d_k1`, `downscaled_n1`, `downscaled_n2` (all `7/7` `4 GiB` CLEAN).
- **Local `LFENCE+RDTSCP` Cycle-Timing (`Intel Core i3-1115G4`, 64 epochs pinned core) & 4 Tier-3 Workloads (`PASS 4/4`):**
  - `R1_1D_Stream`: `6.21 cyc/u64` (`0.78 C/B`, `3.43 GiB/s`, `IQRCV 0.12%`).
  - `R2_2D_K1` (`RA64(OTF)`): `3.34 cyc/u64` (`0.42 C/B`, `~6.5 GiB/s` steady; beats `xoshiro256++` `3.51 cyc/u64`, `Squares64` `4.16 cyc/u64`, and `Philox4x32` `10.11 cyc/u64` by `3.0x`). *Forensic note:* `v0.9.0-rc`'s `2.31 cyc/u64` at `K=1` resulted from GCC constant-folding the degenerate `a_0 = const`; `3.34 cyc/u64` is the true non-degenerate `nasam64 + R9_64` cost.
  - `R3_2D_K4` (`RA64(lazy)`): `3.39 cyc/u64` (`0.42 C/B`, `6.56 GiB/s`, `IQRCV 0.01%`; `2.88x` faster than `Philox4x32`).
  - `R4_2D_K255`: `6.18 cyc/u64` (`3.34 GiB/s`, `IQRCV 0.27%`); `R5_Batch2KB`: `6.10 cyc/u64` (`3.55 GiB/s`, `IQRCV 0.27%`).
  - Workloads: W1 Photon Transport (`P=0.50..0.98`, `|z| <= 1.67`), W2A Bounded-Burst Pi (`z = +1.19`), W2B 2D Ising `T_c` (`E/N = -1.42987 ± 0.00665`, `|M|/N = 0.64449 ± 0.01618`), W3 Asian Option GBM (`z = +0.29`), W4A Branching Tree (`BIT-EXACT`), W4B Fisher-Yates (`Chi2 = 1046.00`, `3.45 ns/elem`).

## Pending Heavy Full-Suite Reruns for `v0.9.1-rc` (Before Promotion to `main`)

Prior `1 TiB` `PractRand`, `HWD 1 TiB`, `vigna`, and `NIST STS` logs in [`../../../benchmarks/statistical/ra64/`](../../../benchmarks/statistical/ra64/) belong to `v0.9.0-rc` and must not be attributed to `v0.9.1-rc`. This buffered 4-slot (`M[4] + L[4]`) generation is archived here as a forensic closed-loop baseline; full-suite VPS promotion runs are redirected to the register-resident successor in [`../../ra64/`](../../ra64/README.md). Historically queued heavy batteries:
- `PractRand 1 TiB x2` (`seed=0x1234`, `seed=0xCAFEBABE`) + full `12/12` 2D/downscaled `4 GiB` archive
- `TestU01 BigCrush` (3 orientations: `normal`, `bitrev32`, `lsb`)
- `SmokeRand` (`brief`, `full`, `coll64dec`)
- `vigna/modlin-rs` & `vigna/coll-birth-rs`
- `Blackman-Vigna HWD 1 TiB`
- `NIST STS` (`normal`, `bitrev32`) & 16-seed Poisson boundary check
