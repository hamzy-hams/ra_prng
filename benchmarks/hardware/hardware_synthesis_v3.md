# Hardware Synthesis & AI Accelerator Cycle Summary (`v3` Family, `2026-12-24`)

Consolidates verified physical hardware evidence for the `RA-PRNG v3` morphological family across two silicon targets:
1. **FPGA / ASIC (`RA32-rtl` & `RA32`):** Real logic synthesis (`Yosys 0.66`, `abc`, `synth_ecp5`, `synth_xilinx -family xc7`), place-and-route (`yowasp-nextpnr-ecp5 0.11.1`, Lattice ECP5-25K `CABGA381` speed grade `8`, `--out-of-context`), `iverilog`/`vvp` bit-exact simulation (`568/568` words, `0` mismatch vs C), and `Z3` formal bijectivity proofs (`SPN64` injector, `R9` core step, and `CSA->CPA`; in `ra_rtl_next_u32`, coupling output `c` into `cons ^= (c + s + l0)` trades `(m0, cons)` step-invertibility for compact `272`-LUT4 area while the autonomous odd-Weyl counter `wc64` unconditionally enforces `P_min = 2^64`).
2. **AI VPU / NPU (`RA32x32-vec`):** Instruction-exact Tensix SFPU cycle, register, and `LateWritten` silicon-hazard verification across Tenstorrent Wormhole B0, Blackhole, and Quasar (`0/4,096` cross-chip mismatches; `20 GB` `PractRand v0.95` with `0` anomalies).

## 1. FPGA & ASIC RTL Synthesis (`0-DSP / 0-BRAM`, `1 word/clk`)

Source: [`experiments/2026-12-24_ra-rtl-yosys/results/yosys_synthesis_summary.csv`](../../experiments/2026-12-24_ra-rtl-yosys/results/yosys_synthesis_summary.csv) and [`RESULTS.md`](../../experiments/2026-12-24_ra-rtl-yosys/RESULTS.md).

| Module | Category | Addressable | ASIC AND | ASIC XOR | ASIC DFF | ECP5 LUT4 | ECP5 CCU2C | ECP5 DSP18 | ECP5 Fmax (MHz) | ECP5-25K Fit | XC7 LUT6 | XC7 DSP48 |
| --- | --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- | ---: | ---: |
| `ra32_core_step_comb` | Comb 1-step XAG | Yes | 105 | 198 | 0 | 105 | 16 | 0 | — | Yes | 128 | 0 |
| **`ra32_steady_datapath`** | **RA32 Steady Datapath** | **Yes** | **1,112** | **458** | **227** | **272** | **79** | **0** | **121.12** | **Yes (1.8%)** | **354** | **0** |
| `ra32_stage1_otf` | RA32 Stage-1 OTF | Yes | 1,150 | 259 | 166 | 488 | 35 | 0 | 118.50 | Yes (2.3%) | 428 | 0 |
| **`ra_rtl_spn_n1`** | **RA32-rtl Self-Contained 0-DSP** | **Yes (5-cyc reseed)** | **1,972** | **984** | **291** | **824** | **112** | **0** | **124.42** | **Yes (4.3%)** | **993** | **0** |
| `ra32_core_n1` | RA32 Bit-Exact `N=1` (256b Weyl) | Yes | 5,199 | 1,143 | 641 | 1,277 | 213 | 0 | 102.27 | Yes (7.0%) | 2,336 | 0 |
| `ra32_core_n1_csa` | RA32 `N=1` + 3:2 CSA | Yes | 5,257 | 1,118 | 641 | 1,287 | 213 | 0 | 102.31 | Yes (7.0%) | 2,476 | 0 |
| `ra32_core_n4` | RA32 Bit-Exact `N=4` (256b Weyl) | Yes | 6,356 | 1,224 | 739 | 1,512 | 245 | 0 | 90.68 | Yes (8.2%) | 2,678 | 0 |
| `xoshiro128pp` | 1D Stateful Baseline | No | 795 | 220 | 161 | 195 | 32 | 0 | 190.80 | Yes (1.1%) | 194 | 0 |
| `lutsr128_rng` | 1D FPGA LUT-SR Baseline | No | 355 | 384 | 161 | 513 | 0 | 0 | 401.77 | Yes (2.1%) | 131 | 0 |
| `philox2x32_r6_dsp` | CBRNG Baseline (DSP) | Yes | 11,363 | 7,365 | 162 | 298 | 430 | **24** | 15.29 | 85.7% DSP (1 core) | 573 | 24 |
| `philox2x32_r6_nodsp` | CBRNG Baseline (0-DSP) | Yes | 11,363 | 7,365 | 162 | **14,988** | 304 | 0 | 14.79 | 64.2% LUT4 (1 core) | 7,183 | 0 |
| `squares32_r3_dsp` | CBRNG Baseline (DSP) | Yes | 30,289 | 16,858 | 155 | 1,432 | 424 | **40** | 16.64* | **FAIL (142.9% DSP)** | 629 | 40 |
| `squares32_r3_nodsp` | CBRNG Baseline (0-DSP) | Yes | 30,289 | 16,858 | 155 | **48,382** | 160 | 0 | — | **FAIL (200.5% LUT4)** | 16,163 | 0 |

*\*`squares32_r3_dsp` overflows ECP5-25K (28 DSPs) and was placed on ECP5-85K for its 16.64 MHz Fmax.*

Key takeaways:
- All `RA32-rtl` and `RA32` cores use **`0` DSPs and `0` BRAMs**.
- Against multiply-based addressable CBRNGs forced to `0-DSP`, `ra_rtl_spn_n1` is **18.2x smaller** (`824` vs `14,988` LUT4; `55.1x` on the `272`-LUT4 steady datapath) and **8.4x faster** (`124.42` vs `14.79` MHz) than `Philox-2x32-6`, allowing `>20` independent addressable engines per ECP5-25K.
- Non-addressable 1D baselines (`xoshiro128++` `195 LUT4 @ 190.8 MHz`, `LUT-SR128` `131 LUT6 @ 401.8 MHz`) remain smaller/faster when 2D `(key, addr)` addressability is not required.

## 2. AI VPU / Tenstorrent Tensix SFPU (`RA_SFPU v2`, 12 Cycles / Row)

Source: [`experiments/2026-12-23_tenstorrent-sfpu-stream/RESULTS.md`](../../experiments/2026-12-23_tenstorrent-sfpu-stream/RESULTS.md). All `RA_SFPU v2` shifts satisfy `(imm12 & 15) == src_lreg` (`0` `SFPMUL24`, `0` `SFPMOV` row penalties, `0` `SFPCONFIG` clobbers, `0` `TTI_REPLAY` slots, `0` `LateWritten` hazards, bit-identical across Wormhole B0, Blackhole, and normalized Quasar).

| Kernel / Architecture | Setup (cyc) | PRNG / Row (cyc) | PRNG Speedup | Dropout / Tile (cyc) | Tile Speedup | LREGs (`LREG7` Free?) | `SFPCONFIG` / `REPLAY` | PractRand Verdict |
| --- | ---: | ---: | ---: | ---: | ---: | :---: | :---: | --- |
| `TT_Wang2` WH (`PR#66871`) | 19.0 | 37.00 | 1.00x | 1,452 | 1.00x | 8/8 (No) | 12 / 16 | `256 MB` PASS |
| `TT_Wang2` BH (`PR#66871`) | 11.0 | 35.00 | 1.00x | 1,356 | 1.00x | 6/8 (Yes) | 0 / 15 | `256 MB` PASS |
| `TT_QSR_Mul24x3` (`PR#70800`) | 11.0 | 23.00 | 1.00x QSR | 1,004 | 1.00x QSR | 8/8 (No) | 0 / 0 | **FAIL at `16 MB`** (`p=6.7e-117`) |
| **`RA_SFPU v2` WH (`K=8` / `K=32`)** | 34.0 | **12.00** | **3.08x WH** | **680 / 578** | **2.14x / 2.51x** | **7/8 (YES)** | **0 / 0** | **`128 GiB x2` + `20 GB` 5-regime PASS (`0` anomalies)** |
| **`RA_SFPU v2` BH (`K=8` / `K=32`)** | 34.0 | **12.00** | **2.92x BH** | **680 / 578** | **1.99x / 2.35x** | **7/8 (YES)** | **0 / 0** | **`128 GiB x2` + `20 GB` 5-regime PASS (`0` anomalies)** |
| **`RA_SFPU v2` QSR (`K=8` / `K=32`)** | 36.0 | **12.00** | **1.92x QSR** | **688 / 580** | **1.46x / 1.73x** | **7/8 (YES)** | **0 / 0** | **`128 GiB x2` + `20 GB` 5-regime PASS (`0` anomalies)** |
