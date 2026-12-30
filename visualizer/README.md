# RA-PRNG `v1.0.0` Interactive Multi-Family Web Visualizer

Zero-build, zero-dependency static web visualizer for all five canonical `v1.0.0` members of the RA-PRNG family ([Zenodo DOI `10.5281/zenodo.25732780`](https://doi.org/10.5281/zenodo.25732780)):

- **`RA64`** (`family/ra64/ra64.h`) — `1×64b`, `32 B` register-resident `0-MUL` core with `2×32b split / 64b full` workbench toggle.
- **`RA32`** (`family/ra32/ra32.h`) — `1×32b`, `24 B` register-resident `0-MUL` core with 64-bit Weyl counter.
- **`RA4x32`** (`family/ra4x32/ra4x32.h`) — `4×32b` (`uint4`), `24 B`, `100% 0-MUL & 0-u64` portable CPU/CUDA/WebGPU (`WGSL`) engine.
- **`RA32x32-vec`** (`family/ra32x32_vec/ra32x32_vec.h`) — `32×32b`, `12 B/lane`, `100% 0-MUL & 0-ROT` 3-register vector engine with interactive 32-lane selector (`l ∈ [0..31]`).
- **`RA32-rtl`** (`family/ra32_rtl/ra32_rtl.h`) — `1×32b/clk`, 5-round `SPN64` seeder + `31-AND` XAG `0-DSP / 0-BRAM` FPGA/ASIC core.

## Views

1. **Algorithm Workbench** — Step `0` (`I_2D(key, addr)` coordinate injector & initial state) and Steps `1..K` (`PATH A` Output Scrambler `O(S)` + `PATH B` Weyl-coupled Transition `T(S)`) with stacked binary rows, rotation/shift bit coloring, hover-highlighted SVG signal bus wires, and live register/lane inspection.
2. **Diff HUD** — Clickable bit-flip strips for `key_B` and `addr_B`, per-stage internal diffusion cascade, and multi-step output XOR stream avalanche metrics.
3. **2D Grid & KAT HUD** — Live browser self-verification against frozen `family/*/KAT.hex` vectors (`seed64 = 0x0` and `0x1234`), interactive `4×4` 2D `(key + Δk, addr + Δa)` random-access coordinate matrix, and IEEE-754 `next_double()` `(u64 >> 11) × 2^-53` inspector.

## Local Preview

```bash
python3 -m http.server 8080 --directory visualizer
# Open http://localhost:8080
```

## Bit-Exact Verification

Verifies `visualizer/ra_family_core.js` against all 640 frozen Golden KAT words in `family/*/KAT.hex` and >3,100 differential checks compiled directly from the five C99 reference headers (`family/*/*.h`):

```bash
python3 visualizer/verify_bit_exact.py
```

## Deployment & Attribution

- Automated static deployment to GitHub Pages (`https://hamzy-hams.github.io/ra_prng/`) is configured in [`.github/workflows/pages.yml`](../.github/workflows/pages.yml) (runs `verify_bit_exact.py` as a pre-deploy gate and publishes only static browser assets).
- Licensed under the **Apache License, Version 2.0** ([`LICENSE`](../LICENSE)).
- Stacked-binary workbench visual layout inspired by [`sha256algorithm.com`](https://sha256algorithm.com/) by `@manceraio`.
