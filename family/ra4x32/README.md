# `RA4x32` — Portable 4x32-bit `0-MUL` / `0-u64` Register-Resident 2D PRNG (`v1.0.0-rc`)

Standalone zero-dependency C99 reference header [`ra4x32.h`](ra4x32.h) with
bit-exact execution backends for WebGPU ([`backends/ra4x32.wgsl`](backends/ra4x32.wgsl))
and CUDA/HIP ([`backends/ra4x32.cuh`](backends/ra4x32.cuh)), anchored to the
frozen Golden KAT contract [`KAT.hex`](KAT.hex).

## Architectural Summary

- **State Footprint:** `24 B` (`6 x uint32_t` register-resident: 64-bit
  split-carry Weyl anchor `[w0, w1]` + 128-bit nonlinear core `[a, b, c, d]`),
  emitting `16 B` (`4 x uint32_t` / `uint4`) per step.
- **Intersection-ISA Primitives:** Strictly 32-bit `ADD`, `XOR`, `SHL/SHR`,
  funnel shift (`FSHL`/`ROTL`), and ternary `CHI` (`a ^ (~b & c)`). Uses
  **zero multiplications (`0-MUL`)** and **zero 64-bit integer operations (`0-u64`)**
  from 2D coordinate injection through step emission, requiring no WebGPU
  `SHADER_INT64` extension and guaranteeing 100% bit-exact parity across
  x86-64, AArch64, RISC-V64, ARM Cortex-M4, NVIDIA CUDA, and WebGPU WGSL.
- **Formal Certificates:**
  - **Axiom 1 (Bijectivity):** Z3 `UNSAT` constructive-peel proof on both
    2D coordinate injector (5-round shift-add & bitwise-select initializer, 1M-sample 2D `SAC = 0.22 pp`,
    `BIC = 0.0028`) and 192-bit transition `T`.
  - **Axiom 2 (Bit-SCC):** `128/128` core bits form a single primitive
    strongly connected component in `7` steps with nonlinear witness and
    64-bit split-carry Weyl anchor (`P_min >= 2^64` steps = `2^66` `u32` words).
  - **Axiom 3 (Equiregular Capacity):** `192`-bit state, `128`-bit observable
    word per step, `64`-bit hidden fiber (`TV <= 6.0e-36` at `2^38` horizon).
  - **Cross-ISA Audit:** `0` multiply instructions across `x86-64`, `AArch64`,
    `RISC-V64`, and `ARMv7-M` (`clang` disassembly); `0` register spills across
    CUDA `sm_75` (`nvcc 13.0`).

## Silicon & Cross-Platform Highlights

- **NVIDIA Tesla T4 (`sm_75`, CUDA 13.0, `0` spills):**
  - `G4` Asian Option GBM (`FP32`, `1M` paths, `0.0 ULP` `1T == Grid`):
    **`4,412.0 MPaths/s`** (`+6.1%` vs `Philox4x32-10` `4,156.8`, `+5.1%` vs
    `Philox4x32-7` `4,196.7`, within `0.57%` of `cuRAND_Philox` `4,437.1`
    without `4.52 ms` `curand_init` or global state overhead).
  - `G1` single-thread latency: **`4.48 clk/B`** (`1.69x` faster than
    `Philox4x32-10` `7.56`).
  - `G2a` in-register 1D / `G2b` Salmon 2D: **`1,503.0 / 1,392.6 GB/s`**
    (`+22.9%` / `+12.9%` vs `Philox4x32-10`), `G3b` GDDR6 saturation `230.3 GB/s`.
  - `G3a` short 2D bursts (`K=1/4/8`): `37.29 / 30.17 / 21.53 GCoords/s`
    (trade-off vs `Philox4x32` `IMAD.HI` and the archived `SHF`-thrifty `V2`
    ablation `40.65 / 38.95 / 27.48 GCoords/s` on quarter-rate Turing `SHF`).
- **WebGPU `WGSL` (Live Vulkan `Intel UHD TGL GT2`):** `0-u64`, `0-MUL`,
  bit-exact against `KAT.hex` and `4,096`-coord C parity.

## Usage

```c
#include "ra4x32.h"

int main(void) {
    if (ra4x32_self_test() != 0) return 1;
    uint32_t out[4];
    ra4x32_eval_k4(0x12345678u, 0x9ABCDEF0u, out);
    return 0;
}
```
