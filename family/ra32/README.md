# `family/ra32/` — Register-Resident 32-bit 2D Addressable `RA32` (`v1.0.0`)

Canonical standalone zero-dependency C99 reference header ([`ra32.h`](ra32.h))
and Golden KAT ([`KAT.hex`](KAT.hex)) for the register-resident 32-bit 2D
addressable generator derived from the four structural design principles `(S, I, T, O)`.

## Architecture (`seed_2d(key, addr)` + multiplier-free `next()`)

- **State (`192` bits = `24 B`):** 64-bit Odd-Weyl counter `w` (`(w0, w1)`) + `4` × `uint32_t` nonlinear carry ring `(a, b, c, d)` — `0` RAM/stack array `M[]`, `0` hot-loop branches, `0` stack spills on `x86-64` and `RISC-V RV64GC`.
- **Upstream Bijective 2D Injector (4-multiply parallel 32-bit initializer):** 2-round parallel 32-bit bijective sponge (`4` multiplies, multiply depth `2`, `Z3 UNSAT`), `1M`-sample `K=1` SAC `max_bias = 0.2598 pp`, `BIC = 0.00244`.
- **Core Transition & Scrambler (multiplier-free 32-bit ARX core):**
  - `u = rotl32(a ^ c, 13) + b;  q = rotl32(u, 17) + d;  out = q ^ (q >> 15)` (decoupled off-path `0-MUL` ARX scrambler)
  - `w' = w + 0x7F4A7C159E3779B9ULL` (64-bit Odd-Weyl anchor, provable period `>= 2^64`, exact `O(1)` `ra32_seek_weyl`)
  - `a' = b + w0;  b' = c + rotl32(w1, 13);  c' = d + b;  d' = d + rotl32(a, 7)` (closed-loop nonlinear carry-ADD ring, `0-MUL`, `AVX2 x8` bit-exact helpers `ra32_x8_*` included when `-mavx2` is active).
- **Bit-Exact OTF `K=1` Shortcut:** `ra32_eval_k1(key, addr)` matches `ra32_init(&st, key, addr); ra32_next_u32(&st)` bit-for-bit.

## Verification Status (`v1.0.0`, Full Tier-3 Terabyte Suite PASS)

- **Formal (Tier 0):** `Z3 UNSAT` bijectivity on the 32-bit coordinate initializer (`0.014s`) and 192-bit transition/mixer core; multi-step bit-level irreducibility (`1` primitive SCC of `128` core bits in `12` steps); `1 TiB` equiregular projection (`UNSAT`, `TV <= 6.02e-36`); Walsh Hull `1M` probe `max_z = 1.86`; Bit-XAG `MC = 282`, `MD = 64`, `XC = 1338`; 3-way parity `64/64`; cross-ISA `x86-64 == riscv64 == AVX2 x8` KAT bit-exact.
- **Local & VPS Adversarial 2D `PractRand` (`66 GiB`, `19/19` PASS, `0` FAIL, `0` suspicious):** Local `1D normal` `8 GiB` × 2 seeds (`0x1234`, `0xCAFEBABE`), `1D bitrev` `4 GiB`, and `6` local 2D/interleaved `1 GiB` regimes, plus VPS `10/10` adversarial 2D `4 GiB` regimes (`seq_addr_k{1,4,16,64}`, `seq_key_k{1,4}`, `gray_addr_k{1,4}`, `bitplane_2d_k{1,4}`; [`../../benchmarks/statistical/ra32_v1/`](../../benchmarks/statistical/ra32_v1/)).
- **Fast VPS Statistical Gates (PASS, [`../../benchmarks/statistical/ra32_v1/`](../../benchmarks/statistical/ra32_v1/)):** `gjrand --standard` (`normal` `13/13 P=0.805`, `bitrev32` `12/13 P=0.558`), `NIST STS` (`100x1M`, `0` starred lines across `normal` & `bitrev32`), `vigna/modlin-rs` (`F_p corank=0 p=1`, `LC=5000 p=1`, `F_2 corank=2 p=0.1336`), `vigna/coll-birth-rs` (`64x1 0 coll p=0.5`, `32x2 853 coll p=0.6795`), and exact 48-bit Poisson boundary collision (`16/16` seeds PASS, pooled `426` vs `λ=448.02`, `p=0.309`).
- **Terabyte Statistical Batteries (100% PASS, [`../../benchmarks/statistical/ra32_v1/`](../../benchmarks/statistical/ra32_v1/)):** `PractRand 1 TiB x2` (`0x1234`, `0xCAFEBABE`, `0` anomalies), Blackman–Vigna `HWD 1 TiB` (`p = 0.520`), `TestU01 BigCrush` (`3/3` orientations `480/480` PASS), and `SmokeRand` (`brief` `28/28`, `full` `64/65` with `Failed: 0` quality `4.00/4.00` [1 mild `gap16_count0 p=9.17e-4`], `coll64dec 2 TiB` `ncoll=1, p = 0.0916`).
- **Tier-3 Benchmarks:** See [`../../benchmarks/speed/cycle_stability_v3.md`](../../benchmarks/speed/cycle_stability_v3.md) and [`../../benchmarks/workloads/workloads_v3.md`](../../benchmarks/workloads/workloads_v3.md).

## Archived Predecessor

The superseded block-buffered `RA32_C6_L2_R9` (`M[256]` / `N in {256, 32, 4, 1}`,
`v0.9.0-rc`) header, Golden KAT, and full-suite evidence remain preserved under
[`../legacy/ra32_v3_buffered/`](../legacy/ra32_v3_buffered/) as the controlled
block-buffered ablation baseline.
