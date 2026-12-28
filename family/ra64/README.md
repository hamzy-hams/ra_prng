# `family/ra64/` — Register-Resident 64-bit 2D Addressable `RA64` (`v1.0.0`)

Canonical standalone zero-dependency C99 reference header ([`ra64.h`](ra64.h))
and Golden KAT ([`KAT.hex`](KAT.hex)) for the register-resident 64-bit 2D
addressable generator derived from the four structural design principles `(S, I, T, O)`.

## Architecture (`seed_2d(key, addr)` + multiplier-free `next()`)

- **State (`256` bits = `32 B`):** `4` scalar `uint64_t` registers `(w, a, b, c)` — `0` RAM/stack array `M[]`, `0` interior hot-loop branches, `0` stack spills on `x86-64` (`12` loop instructions) and `RISC-V RV64GC` (`14` loop instructions).
- **Upstream Bijective 2D Injector (3-multiply bijective 64-bit initializer):** 3-multiply staggered 128-bit bijective sponge (`Z3 UNSAT`), `1M`-sample `K=1` SAC `max_bias = 0.2108 pp`, `BIC = 0.00288`.
- **Core Transition & Scrambler (multiplier-free 64-bit ARX core):**
  - `out = rotl64(a ^ c, 29) + b` (decoupled off-path output projection `O \ T`)
  - `w' = w + 0x9E3779B97F4A7C15ULL` (Odd-Weyl period anchor, provable period `>= 2^64`, exact `O(1)` `ra64_seek_weyl`)
  - `a' = b + w;  b' = c + b;  c' = c + rotl64(a, 17)` (closed-loop nonlinear carry-ADD ring, Karp recurrence latency `lambda* = 4/3 = 1.33 cyc`).
- **Bit-Exact OTF `K=1` Shortcut:** `ra64_eval_2d_k1(key, addr)` matches `ra64_init_2d(&st, key, addr); ra64_next_u64(&st)` bit-for-bit without advancing state.

## Verification Status (`v1.0.0`, Full Tier-3 Terabyte Suite PASS)

- **Formal (Tier 0):** `Z3 UNSAT` bijectivity on the 64-bit coordinate initializer (`0.016s`) and 256-bit transition/mixer core; multi-step bit-level irreducibility (`1` primitive SCC of `192` core bits in `9` steps, nonlinear carry witness + Odd-Weyl anchor injection); `1 TiB` equiregular projection (`UNSAT`, `TV <= 3.26e-55`); Walsh Hull `1M` probe `max_z = 1.71`; 3-way `Python == Z3 == C` parity `64/64`; cross-ISA `x86-64 == riscv64` KAT bit-exact.
- **Local & VPS Adversarial 2D `PractRand` (`66 GiB`, `19/19` PASS, `0` FAIL, `0` suspicious):** Local `1D normal` `8 GiB` × 2 seeds (`0x1234`, `0xCAFEBABE`), `1D bitrev` `4 GiB`, and `6` local 2D/interleaved `1 GiB` regimes, plus VPS `10/10` adversarial 2D `4 GiB` regimes (`seq_addr_k{1,4,16,64}`, `seq_key_k{1,4}`, `gray_addr_k{1,4}`, `bitplane_2d_k{1,4}`; [`../../benchmarks/statistical/ra64_v1/`](../../benchmarks/statistical/ra64_v1/)).
- **Fast VPS Statistical Gates (PASS, [`../../benchmarks/statistical/ra64_v1/`](../../benchmarks/statistical/ra64_v1/)):** `gjrand --standard` (`normal` `P=0.0592`, `bitrev32` `P=0.0592`; `slicerda` `p=0.00468`), `NIST STS` (`100x1M`, `normal` & `bitrev32` PASS with `p_T >= 0.137` on 2–3 borderline `93..95/100` `NonOverlappingTemplate` sub-templates), `vigna/modlin-rs` (`F_p corank=0 p=1`, `LC=5000 p=1`, `F_2 corank=1 p=0.7112`), `vigna/coll-birth-rs` (`64x1 0 coll p=0.5`, `32x2 849 coll p=0.7267`), and exact 48-bit Poisson boundary collision (`16/16` seeds PASS, pooled `425` vs `λ=448.02`, `p=0.287`).
- **Terabyte Statistical Batteries (100% PASS, [`../../benchmarks/statistical/ra64_v1/`](../../benchmarks/statistical/ra64_v1/)):** `PractRand 1 TiB x2` (`0x1234`, `0xCAFEBABE`, `0` anomalies), Blackman–Vigna `HWD 1 TiB` (`p = 0.599`), `TestU01 BigCrush` (`3/3` orientations `480/480` PASS), and `SmokeRand` (`brief` `28/28`, `full` `65/65` quality `4.00`, `coll64dec 2 TiB` `p = 0.433`).
- **Tier-3 Benchmarks:** See [`../../benchmarks/speed/cycle_stability_v3.md`](../../benchmarks/speed/cycle_stability_v3.md) and [`../../benchmarks/workloads/workloads_v3.md`](../../benchmarks/workloads/workloads_v3.md).

## Archived Predecessor

The superseded 4-slot buffered `RA64_C6_L2_R9_64` (`v0.9.1-rc`) header and Golden
KAT remain preserved under [`../legacy/ra64_v3_buffered/`](../legacy/ra64_v3_buffered/)
as the controlled ablation baseline.
