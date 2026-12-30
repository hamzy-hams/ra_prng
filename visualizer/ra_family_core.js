/* SPDX-License-Identifier: Apache-2.0
 *
 * RA-PRNG Family v1.0.0 — Bit-Exact Multi-Family Core & Step Trace Engine
 * Supports all five active v1.0.0 members:
 *   RA64, RA32, RA4x32, RA32x32-vec, RA32-rtl
 *
 * Zero external dependencies. Runs identically in Node.js (CommonJS) and
 * modern browsers (window.RAFamilyCore).
 */
(function (root, factory) {
  const api = factory();
  if (typeof module === 'object' && module.exports) {
    module.exports = api;
  }
  if (root) {
    root.RAFamilyCore = api;
  }
})(typeof globalThis !== 'undefined' ? globalThis : this, function () {
  'use strict';

  /* ===================================================================== *
   * 1. Exact 32-bit and 64-bit Unsigned Arithmetic Primitives             *
   * ===================================================================== */
  const MASK64 = 0xFFFFFFFFFFFFFFFFn;
  const MASK32N = 0xFFFFFFFFn;
  const INV_2_53 = 1.0 / 9007199254740992.0;

  function u32(x) { return x >>> 0; }
  function add32(a, b) { return (a + b) >>> 0; }
  function mul32(a, b) { return Math.imul(a, b) >>> 0; }
  function rotl32(x, r) {
    const s = r & 31;
    if (s === 0) return x >>> 0;
    return ((x << s) | (x >>> (32 - s))) >>> 0;
  }
  function fshl32(hi, lo, s) {
    return (((hi << s) | (lo >>> (32 - s))) >>> 0);
  }
  function shlAdd32(x, y, k) {
    return (x + ((y << k) >>> 0)) >>> 0;
  }
  function chi32(a, b, c) {
    return (a ^ ((~b) & c)) >>> 0;
  }
  function addCarry32(w0, s0, w0n) {
    return (((w0 & s0) | ((w0 | s0) & (~w0n))) >>> 31) >>> 0;
  }

  function u64(x) { return BigInt(x) & MASK64; }
  function add64(a, b) { return (a + b) & MASK64; }
  function mul64(a, b) { return (a * b) & MASK64; }
  function rotl64(x, r) {
    const s = BigInt(r & 63);
    if (s === 0n) return x & MASK64;
    return ((x << s) | (x >> (64n - s))) & MASK64;
  }
  function lo32(x) { return Number(x & MASK32N) >>> 0; }
  function hi32(x) { return Number((x >> 32n) & MASK32N) >>> 0; }
  function pack64(hi, lo) {
    return ((BigInt(hi >>> 0) << 32n) | BigInt(lo >>> 0)) & MASK64;
  }

  function popc32(x) {
    let v = x >>> 0;
    v = v - ((v >>> 1) & 0x55555555);
    v = (v & 0x33333333) + ((v >>> 2) & 0x33333333);
    return (((v + (v >>> 4)) & 0x0F0F0F0F) * 0x01010101) >>> 24;
  }
  function popc64(x) {
    return popc32(lo32(x)) + popc32(hi32(x));
  }

  function hex32(x) { return (x >>> 0).toString(16).padStart(8, '0'); }
  function hex64(x) { return (x & MASK64).toString(16).padStart(16, '0'); }
  function bin32(x) { return (x >>> 0).toString(2).padStart(32, '0'); }
  function bin64(x) { return (x & MASK64).toString(2).padStart(64, '0'); }

  function u64ToDouble(v64) {
    const sig53 = (v64 & MASK64) >> 11n;
    return {
      u64: v64 & MASK64,
      sig53,
      value: Number(sig53) * INV_2_53
    };
  }

  function parseUint32(str, mode) {
    const raw = String(str == null ? '' : str);
    if (mode === 'utf8') {
      let h = 0x811c9dc5 >>> 0;
      const bytes = typeof TextEncoder !== 'undefined'
        ? new TextEncoder().encode(raw)
        : Buffer.from(raw, 'utf8');
      for (let i = 0; i < bytes.length; i++) {
        h ^= bytes[i];
        h = Math.imul(h, 0x01000193) >>> 0;
      }
      return h >>> 0;
    }
    const s = raw.trim().replace(/_/g, '');
    if (!s) return 0;
    try {
      const bi = BigInt(s);
      return Number(bi & MASK32N) >>> 0;
    } catch (_) {
      const n = Number(s);
      return Number.isFinite(n) ? (n >>> 0) : 0;
    }
  }

  function parseUint64(str, mode) {
    const raw = String(str == null ? '' : str);
    if (mode === 'utf8') {
      let h = 0xcbf29ce484222325n;
      const bytes = typeof TextEncoder !== 'undefined'
        ? new TextEncoder().encode(raw)
        : Buffer.from(raw, 'utf8');
      for (let i = 0; i < bytes.length; i++) {
        h ^= BigInt(bytes[i]);
        h = (h * 0x100000001b3n) & MASK64;
      }
      return h;
    }
    const s = raw.trim().replace(/_/g, '');
    if (!s) return 0n;
    try {
      return BigInt(s) & MASK64;
    } catch (_) {
      const n = Number(s);
      return Number.isFinite(n) ? (BigInt(Math.trunc(n)) & MASK64) : 0n;
    }
  }

  /* ===================================================================== *
   * 2. Family Member Metadata & Embedded Golden KAT Prefixes              *
   * ===================================================================== */
  const MEMBERS = {
    ra64: {
      id: 'ra64',
      name: 'RA64',
      version: '1.0.0',
      wordBits: 64,
      wordsPerStep: 1,
      coordBits: 64,
      stateBytes: 32,
      stateLabel: '32 B (4 × u64: w, a, b, c)',
      outputLabel: '1 × u64 (8 B / step)',
      budgetLabel: '0-MUL core loop · 64-bit ARX + Weyl',
      roleLabel: '64-bit CPUs, AVX2 SIMD & Multi-Core Servers',
      headerPath: 'family/ra64/ra64.h',
      katPath: 'family/ra64/KAT.hex',
      defaultKey: '0x0000000000000000',
      defaultAddr: '0x9e3779b97f4a7c15',
      seed64Note: 'key = seed64, addr = 0x9E3779B97F4A7C15',
      asciiFlow: [
        '(key64,addr64) ─▶ I_2D [128b]',
        '                  │',
        '         ┌────────┴────────┐',
        '         ▼                 ▼',
        '   state {w,a,b,c}     PATH A: O',
        '         │     rotl64(a^c,29)+b',
        '         ▼',
        '   PATH B: T(S) [0-MUL]',
        '   w+=WEYL · a=b+w · b=c+b',
        '   c += rotl64(a, 17)'
      ].join('\n'),
      katExpected: {
        '0x0': [
          '685f1d5ad58ab1c1', '1a26ca4a4da7fcf5', 'eba6e0e815c74bc2', '55d60b6af9528b45',
          '912b043ff58e113c', '8ae25f42d095cac3', '84af9eee236a0163', '18a5e0166da8fca1'
        ],
        '0x1234': [
          '7e8d50ecc15dc96f', 'b3eaddd8f61f7208', 'f5afad9eae87e86d', '9437766c5c399f7f',
          'e910e1a9c6b32b4b', 'f2758b9cf08b83be', '4cb6fb599d341ca6', '7cd4d55563e099be'
        ]
      }
    },
    ra32: {
      id: 'ra32',
      name: 'RA32',
      version: '1.0.0',
      wordBits: 32,
      wordsPerStep: 1,
      coordBits: 32,
      stateBytes: 24,
      stateLabel: '24 B (u64 w + 4 × u32: a, b, c, d)',
      outputLabel: '1 × u32 (4 B / step)',
      budgetLabel: '0-MUL core loop · 64b Weyl + 128b ARX',
      roleLabel: '32-bit Scalar CPUs & AVX2 x8 Lockstep',
      headerPath: 'family/ra32/ra32.h',
      katPath: 'family/ra32/KAT.hex',
      defaultKey: '0x12345678',
      defaultAddr: '0x00000001',
      seed64Note: 'key = lo32(seed64)^0x12345678, addr = hi32(seed64)^0x1',
      asciiFlow: [
        '(key32,addr32) ─▶ I_2D [64b]',
        '                  │',
        '         ┌────────┴────────┐',
        '         ▼                 ▼',
        '   {w64,a,b,c,d}       PATH A: O',
        '         │     u=rotl(a^c,13)+b',
        '         │     q=rotl(u,17)+d',
        '         │     out = q^(q>>15)',
        '         ▼',
        '   PATH B: T(S) [0-MUL]',
        '   w+=S64 · a=b+w0 · c=d+b',
        '   b=c+rotl(w1,13) · d+=rotl(a,7)'
      ].join('\n'),
      katExpected: {
        '0x0': [
          '14c0699e', '6e0ceb7d', '46b664c8', '2a94ea1c',
          '147b4d0c', '6ba985c7', '13398cf3', 'a2a10270'
        ],
        '0x1234': [
          '9b61e7e2', 'e4e25052', 'fff408ff', '7d767168',
          'c8323b4b', '2fb3ceeb', 'bd21c7e1', '3eebf86e'
        ]
      }
    },
    ra4x32: {
      id: 'ra4x32',
      name: 'RA4x32',
      version: '1.0.0',
      wordBits: 32,
      wordsPerStep: 4,
      coordBits: 32,
      stateBytes: 24,
      stateLabel: '24 B (6 × u32: w0, w1, a, b, c, d)',
      outputLabel: '4 × u32 / uint4 (16 B / step)',
      budgetLabel: '100% 0-MUL & 0-u64 · chi + fshl + split-carry',
      roleLabel: 'Universal CPU, CUDA/ROCm GPU & WebGPU (WGSL)',
      headerPath: 'family/ra4x32/ra4x32.h',
      katPath: 'family/ra4x32/KAT.hex',
      defaultKey: '0x12345678',
      defaultAddr: '0x00000001',
      seed64Note: 'key = lo32(seed64)^0x12345678, addr = hi32(seed64)^0x1',
      asciiFlow: [
        '(key32,addr32) ─▶ I_2D [5r 0-MUL]',
        '                  │',
        '         ┌────────┴────────┐',
        '         ▼                 ▼',
        '   {w0,w1,a..d}        PATH A: O',
        '         │   x0..3─▶u0..3─▶v0..3',
        '         │   out[i]=v_i^(v_i>>15)',
        '         ▼',
        '   PATH B: T(S) [0-MUL, 0-u64]',
        '   split-carry(w0,w1) · fshl · chi'
      ].join('\n'),
      katExpected: {
        '0x0': [
          '65903c0b', 'eeba7166', '38e1ef3b', '6f07b60a',
          '61371999', '18623ff9', '6aa72855', 'f15cb879'
        ],
        '0x1234': [
          '18573487', '7aebd8cf', 'bf4b3ddf', 'bd9d3b0e',
          'e254dbcb', '71bf133d', '1833f378', 'eb0cbea5'
        ]
      }
    },
    ra32x32_vec: {
      id: 'ra32x32_vec',
      name: 'RA32x32-vec',
      version: '1.0.0',
      wordBits: 32,
      wordsPerStep: 32,
      coordBits: 32,
      stateBytes: 384,
      stateLabel: '12 B/lane × 32 lanes (s0[l], s1[l], w[l])',
      outputLabel: '32 × u32 (128 B / row step)',
      budgetLabel: '100% 0-MUL & 0-ROT · 3 vec regs · 11 ops/row',
      roleLabel: 'Rotate-Free AI Vector Units & Wide GPU Bursts',
      headerPath: 'family/ra32x32_vec/ra32x32_vec.h',
      katPath: 'family/ra32x32_vec/KAT.hex',
      defaultKey: '0x12345678',
      defaultAddr: '0x9e3779b9',
      seed64Note: 'k0 = fmix32(lo32^0x12345678), k1 = fmix32(hi32^0x9E3779B9)',
      asciiFlow: [
        '(k0,k1+l) ─▶ I_2D [0-MUL, 0-ROT]',
        '             │  (l = 0..31)',
        '       ┌─────┴──────┐',
        '       ▼            ▼',
        ' {s0,s1,w}[l]   PATH A+B [11 op]',
        '       │    s0+=w; s1+=s0',
        '       │    s0^=s1>>12; r1=s0<<3',
        '       │    s1^=r1; r1+=s1',
        '       ▼    r1+=r1<<17; r1^=>>15'
      ].join('\n'),
      katExpected: {
        '0x0': [
          '19b28b63', '5291cddf', '8ff7c67a', '74d939d4',
          'd93445ab', '4e790702', 'b8af4d2f', '8bf76cd3'
        ],
        '0x1234': [
          '28456c91', 'f05692aa', 'ec3664ad', '124506dc',
          'a56921c8', '9a86b2e9', 'cb71f3c8', '7210a595'
        ]
      }
    },
    ra32_rtl: {
      id: 'ra32_rtl',
      name: 'RA32-rtl',
      version: '1.0.0',
      wordBits: 32,
      wordsPerStep: 1,
      coordBits: 32,
      stateBytes: 32,
      stateLabel: 's_rtl, m0, cons, step_l2 (32b) + wc64, sc64 (64b)',
      outputLabel: '1 × u32 (4 B / clock)',
      budgetLabel: '100% 0-MUL · 0-DSP · 0-BRAM · 31-AND XAG core',
      roleLabel: 'FPGA & ASIC Dedicated Hardware Logic (824 LUT4)',
      headerPath: 'family/ra32_rtl/ra32_rtl.h',
      katPath: 'family/ra32_rtl/KAT.hex',
      defaultKey: '0xdeadbeef',
      defaultAddr: '0x01234567',
      seed64Note: 'key = lo32(seed64)^0xdeadbeef, addr = hi32(seed64)^0x01234567',
      asciiFlow: [
        '(key32,addr32) ─▶ SPN64 [5r SBox]',
        '                  │',
        '       ┌──────────┴────────┐',
        '       ▼                   ▼',
        ' {m0,cons,wc64..}      PATH A: O',
        '       │     a=m0^(cons<<1)',
        '       │     s=cons+a; b=s^m0',
        '       │     c0=rotl(a^>>13,11)^b',
        '       ▼     out = c0^(c0>>17)',
        ' PATH B: T(S) [0-DSP · 31-AND]',
        ' wl=lo^rotl(hi,11); wc64+=sc64'
      ].join('\n'),
      katExpected: {
        '0x0': [
          '6c20749e', 'b5531998', '5d7c888b', '9847a5ed',
          'ff60c578', '79a0d383', 'abf0ac3b', '52b01bc6'
        ],
        '0x1234': [
          'ab86c982', 'da05f687', '23e13d35', '3e255605',
          '48b2915a', '5a3506d4', 'af8f625c', '68da3c54'
        ]
      }
    }
  };

  const MEMBER_ORDER = ['ra64', 'ra32', 'ra4x32', 'ra32x32_vec', 'ra32_rtl'];

  /* ===================================================================== *
   * 3. RA64 (family/ra64/ra64.h)                                          *
   * ===================================================================== */
  const RA64_WEYL_STEP = 0x9E3779B97F4A7C15n;

  function ra64Inject2d(key64, addr64) {
    const key = u64(key64);
    const addr = u64(addr64);
    const u0 = add64(key, 0x9E3779B97F4A7C15n);
    const v0 = add64(addr, 0xBF58476D1CE4E5B9n);
    const u1Xs = u0 ^ (u0 >> 30n);
    const u1 = mul64(u1Xs, 0xBF58476D1CE4E5B9n);
    const u1Rot27 = rotl64(u1, 27);
    const v1 = add64(v0, u1Rot27);
    const v2Xs = v1 ^ (v1 >> 27n);
    const v2 = mul64(v2Xs, 0x94D049BB133111EBn);
    const v2Rot31 = rotl64(v2, 31);
    const u2 = u1 ^ v2Rot31;
    const u3Xs = u2 ^ (u2 >> 30n);
    const u3 = mul64(u3Xs, 0xD6E8FEB86659FD93n);
    const u4 = u3 ^ (u3 >> 31n);
    const v3 = v2 ^ (v2 >> 31n);
    const u4Rot23 = rotl64(u4, 23);
    const v4 = add64(v3, u4Rot23);
    return {
      key, addr, u0, v0, u1Xs, u1, u1Rot27, v1, v2Xs, v2,
      v2Rot31, u2, u3Xs, u3, u4, v3, u4Rot23, v4,
      u: u4, v: v4
    };
  }

  function ra64Init2d(key64, addr64) {
    const inj = ra64Inject2d(key64, addr64);
    const { u, v } = inj;
    const vRot21 = rotl64(v, 21);
    const bAdd = add64(vRot21, 0x6A09E667F3BCC909n);
    const b = u ^ bAdd;
    const uRot37 = rotl64(u, 37);
    const cAdd = add64(v, 0xBB67AE8584CAA73Bn);
    const c = uRot37 ^ cAdd;
    const state = { w: u, a: v, b, c };
    return {
      state,
      trace: { inj, vRot21, bAdd, uRot37, cAdd, initState: { ...state } }
    };
  }

  function ra64Seed64To2d(seed64) {
    return { key: u64(seed64), addr: RA64_WEYL_STEP };
  }

  function ra64Step(st) {
    const { w, a, b, c } = st;
    const ac = a ^ c;
    const rot29 = rotl64(ac, 29);
    const out = add64(rot29, b);
    const wNext = add64(w, RA64_WEYL_STEP);
    const aNext = add64(b, w);
    const bNext = add64(c, b);
    const aRot17 = rotl64(a, 17);
    const cNext = add64(c, aRot17);
    const nextState = { w: wNext, a: aNext, b: bNext, c: cNext };
    return {
      stateIn: { w, a, b, c },
      ac, rot29, out,
      wNext, aNext, bNext, aRot17, cNext,
      outputs: [out],
      stateOut: nextState
    };
  }

  /* ===================================================================== *
   * 4. RA32 (family/ra32/ra32.h)                                          *
   * ===================================================================== */
  const RA32_WEYL_STEP64 = 0x7F4A7C159E3779B9n;

  function ra32Inject2d(key32, addr32) {
    const key = u32(key32);
    const addr = u32(addr32);
    const u0 = add32(key, 0x9E3779B9);
    const v0 = add32(addr, 0x85EBCA6B);
    const u1Xs = u32(u0 ^ (u0 >>> 16));
    const u1 = mul32(u1Xs, 0x85EBCA6B);
    const v1Xs = u32(v0 ^ (v0 >>> 15));
    const v1 = mul32(v1Xs, 0xC2B2AE35);
    const u2 = add32(u1, v1);
    const u2Rot13 = rotl32(u2, 13);
    const v2 = u32(v1 ^ u2Rot13);
    const u3Xs = u32(u2 ^ (u2 >>> 16));
    const u3 = mul32(u3Xs, 0x27D4EB2F);
    const v3Xs = u32(v2 ^ (v2 >>> 13));
    const v3 = mul32(v3Xs, 0x165667B1);
    const u4 = u32(u3 ^ (u3 >>> 16));
    const v4 = u32(v3 ^ (v3 >>> 15));
    const u5 = add32(u4, v4);
    const u5Rot11 = rotl32(u5, 11);
    const v5 = u32(v4 ^ u5Rot11);
    return {
      key, addr, u0, v0, u1Xs, u1, v1Xs, v1, u2, u2Rot13, v2,
      u3Xs, u3, v3Xs, v3, u4, v4, u5, u5Rot11, v5,
      u: u5, v: v5
    };
  }

  function ra32Init2d(key32, addr32) {
    const inj = ra32Inject2d(key32, addr32);
    const { u, v } = inj;
    const w = pack64(v, u);
    const vRot7 = rotl32(v, 7);
    const a = add32(u, vRot7);
    const uRot13 = rotl32(u, 13);
    const bAdd = add32(uRot13, 0x6A09E667);
    const b = u32(v ^ bAdd);
    const uRot19 = rotl32(u, 19);
    const cAdd = add32(v, 0xBB67AE85);
    const c = u32(uRot19 ^ cAdd);
    const uvXor = u32(u ^ v);
    const d = add32(uvXor, 0x3C6EF372);
    const state = { w, a, b, c, d };
    return {
      state,
      trace: { inj, vRot7, uRot13, bAdd, uRot19, cAdd, uvXor, initState: { ...state } }
    };
  }

  function ra32Seed64To2d(seed64) {
    const s = u64(seed64);
    return {
      key: u32(lo32(s) ^ 0x12345678),
      addr: u32(hi32(s) ^ 0x00000001)
    };
  }

  function ra32Step(st) {
    const { w, a, b, c, d } = st;
    const w0 = lo32(w);
    const w1 = hi32(w);
    const ac = u32(a ^ c);
    const acRot13 = rotl32(ac, 13);
    const uScr = add32(acRot13, b);
    const uRot17 = rotl32(uScr, 17);
    const q = add32(uRot17, d);
    const qShr15 = q >>> 15;
    const out = u32(q ^ qShr15);

    const wNext = add64(w, RA32_WEYL_STEP64);
    const w0Next = lo32(wNext);
    const w1Next = hi32(wNext);
    const aNext = add32(b, w0);
    const w1Rot13 = rotl32(w1, 13);
    const bNext = add32(c, w1Rot13);
    const cNext = add32(d, b);
    const aRot7 = rotl32(a, 7);
    const dNext = add32(d, aRot7);
    const nextState = { w: wNext, a: aNext, b: bNext, c: cNext, d: dNext };
    return {
      stateIn: { w, w0, w1, a, b, c, d },
      ac, acRot13, uScr, uRot17, q, qShr15, out,
      wNext, w0Next, w1Next, aNext, w1Rot13, bNext, cNext, aRot7, dNext,
      outputs: [out],
      stateOut: nextState
    };
  }

  /* ===================================================================== *
   * 5. RA4x32 (family/ra4x32/ra4x32.h)                                    *
   * ===================================================================== */
  const RA4X32_WEYL_S0 = 0x9E3779B9;
  const RA4X32_WEYL_S1 = 0x7F4A7C15;

  function ra4x32Inject2d(key32, addr32) {
    const key = u32(key32);
    const addr = u32(addr32);
    let u = add32(key, 0x9E3779B9);
    let v = add32(addr, 0x85EBCA6B);
    const u0 = u, v0 = v;
    const roundSpecs = [
      { target: 'u', sShift: 7, rc: 0xC2B2AE35, tShift: 5, xShift: 15 },
      { target: 'v', sShift: 11, rc: 0x27D4EB2F, tShift: 9, xShift: 16 },
      { target: 'u', sShift: 9, rc: 0x5C85D78C, tShift: 7, xShift: 14 },
      { target: 'v', sShift: 13, rc: 0xA23F2144, tShift: 6, xShift: 15 },
      { target: 'u', sShift: 11, rc: 0x6A09E667, tShift: 5, xShift: 16 }
    ];
    const rounds = [];
    for (let idx = 0; idx < roundSpecs.length; idx++) {
      const sp = roundSpecs[idx];
      const src = sp.target === 'u' ? v : u;
      const dstIn = sp.target === 'u' ? u : v;
      const s = shlAdd32(src, src, sp.sShift);
      const mask = u32(src ^ sp.rc);
      const cArg = shlAdd32(src, s, 3);
      const mix = chi32(s, mask, cArg);
      const added = add32(dstIn, mix);
      const shl = shlAdd32(added, added, sp.tShift);
      const out = u32(shl ^ (shl >>> sp.xShift));
      if (sp.target === 'u') u = out;
      else v = out;
      rounds.push({
        round: idx + 1,
        target: sp.target,
        srcName: sp.target === 'u' ? 'v' : 'u',
        src, dstIn, s, mask, cArg, mix, added, shl, out,
        rc: sp.rc, sShift: sp.sShift, tShift: sp.tShift, xShift: sp.xShift
      });
    }
    return { key, addr, u0, v0, rounds, u, v };
  }

  function ra4x32Init2d(key32, addr32) {
    const inj = ra4x32Inject2d(key32, addr32);
    const { u, v } = inj;
    const a = add32(shlAdd32(u32(u ^ (v >>> 15)), v, 7), 0x85EBCA6B);
    const b = add32(shlAdd32(u32(v ^ (u >>> 17)), u, 9), 0xC2B2AE35);
    const c = chi32(u32(shlAdd32(a, b, 13) ^ (u >>> 9)), u, u32((v >>> 7) ^ 0x6A09E667));
    const d = chi32(u32(shlAdd32(b, a, 11) ^ (v >>> 9)), v, u32((u >>> 7) ^ 0xBB67AE85));
    const state = { w0: u, w1: v, a, b, c, d };
    return {
      state,
      trace: { inj, initState: { ...state } }
    };
  }

  function ra4x32Seed64To2d(seed64) {
    const s = u64(seed64);
    return {
      key: u32(lo32(s) ^ 0x12345678),
      addr: u32(hi32(s) ^ 0x00000001)
    };
  }

  function ra4x32Step(st) {
    const { w0, w1, a, b, c, d } = st;
    const cRot13 = rotl32(c, 13);
    const x0 = add32(a, cRot13);
    const x2 = u32(c ^ rotl32(x0, 7));
    const dRot17 = rotl32(d, 17);
    const x1 = add32(b, dRot17);
    const x3 = u32(d ^ rotl32(x1, 11));

    const u0 = add32(x0, x1);
    const u2 = add32(x2, x3);
    const u1 = u32(x1 ^ rotl32(u0, 9));
    const u3 = u32(x3 ^ rotl32(u2, 15));

    const v0 = add32(add32(u0, u3), w0);
    const v2 = add32(add32(u2, u1), w1);
    const v3 = chi32(u3, rotl32(v0, 13), fshl32(v2, v0, 5));
    const v1 = chi32(u1, rotl32(v2, 17), fshl32(v0, v2, 7));

    const out0 = u32(v0 ^ (v0 >>> 15));
    const out1 = u32(v1 ^ (v1 >>> 15));
    const out2 = u32(v2 ^ (v2 >>> 15));
    const out3 = u32(v3 ^ (v3 >>> 15));

    const w0Next = add32(w0, RA4X32_WEYL_S0);
    const cry = addCarry32(w0, RA4X32_WEYL_S0, w0Next);
    const w1Next = add32(add32(w1, RA4X32_WEYL_S1), cry);
    const aNext = add32(b, w0);
    const fshlW1B = fshl32(w1, b, 13);
    const bNext = add32(c, fshlW1B);
    const chiW0BC = chi32(w0, b, c);
    const cNext = add32(d, chiW0BC);
    const aRot7 = rotl32(a, 7);
    const chiDCB = chi32(d, c, b);
    const dNext = add32(aRot7, chiDCB);

    const nextState = { w0: w0Next, w1: w1Next, a: aNext, b: bNext, c: cNext, d: dNext };
    return {
      stateIn: { w0, w1, a, b, c, d },
      cRot13, x0, x2, dRot17, x1, x3,
      u0, u2, u1, u3,
      v0, v1, v2, v3,
      out0, out1, out2, out3,
      w0Next, cry, w1Next, aNext, fshlW1B, bNext, chiW0BC, cNext, aRot7, chiDCB, dNext,
      outputs: [out0, out1, out2, out3],
      stateOut: nextState
    };
  }

  /* ===================================================================== *
   * 6. RA32x32-vec (family/ra32x32_vec/ra32x32_vec.h)                     *
   * ===================================================================== */
  const RA32X32_LANES = 32;

  function fmix32(h0) {
    let h = u32(h0);
    h = u32(h ^ (h >>> 16));
    h = mul32(h, 0x85ebca6b);
    h = u32(h ^ (h >>> 13));
    h = mul32(h, 0xc2b2ae35);
    h = u32(h ^ (h >>> 16));
    return h;
  }

  function ra32x32VecSeed64To2d(seed64) {
    const s = u64(seed64);
    const rawKey = u32(lo32(s) ^ 0x12345678);
    const rawAddr = u32(hi32(s) ^ 0x9E3779B9);
    return {
      rawKey,
      rawAddr,
      k0: fmix32(rawKey),
      k1: fmix32(rawAddr)
    };
  }

  function ra32x32VecInitLane(k0, k1, lane) {
    let r3 = u32(k0);
    const r4In = add32(k1, lane);
    let r4 = r4In;
    let r0 = u32(r4 << 4);
    r4 = add32(r4, r0);
    const r4S1 = r4;
    let r1 = u32(r4 << 20);
    r4 = add32(r4, r1);
    const r4S2 = r4;
    r0 = r4 >>> 12;
    r4 = u32(r4 ^ r0);
    const r4S3 = r4;
    r4 = add32(r4, r3);
    const r4S4 = r4;

    r1 = u32(r4 << 4);
    r1 = add32(r1, r4);
    const r1S1 = r1;
    r0 = u32(r1 << 17);
    r1 = add32(r1, r0);
    const r1S2 = r1;
    r0 = r1 >>> 15;
    r1 = u32(r1 ^ r0);
    const r1S3 = r1;
    r0 = u32(r1 << 17);
    r0 = add32(r0, r1);
    const r0S4 = r0;
    r1 = r0 >>> 16;
    r1 = u32(r1 ^ r0);
    const r1S5 = r1;

    const w = add32(u32(r1 << 1), 1);
    r3 = add32(r3, r1);
    const r3S1 = r3;
    const r1Tail = r3 >>> 13;
    r3 = u32(r3 ^ r1Tail);
    const s0 = r3;
    const s1 = add32(r0, r1Tail);

    return {
      lane, k0: u32(k0), k1: u32(k1),
      r4In, r4S1, r4S2, r4S3, r4S4,
      r1S1, r1S2, r1S3, r0S4, r1S5,
      r3S1, r1Tail,
      w, s0, s1
    };
  }

  function ra32x32VecInit2d(key32, addr32, preMix) {
    const rawKey = u32(key32);
    const rawAddr = u32(addr32);
    const k0 = preMix ? fmix32(rawKey) : rawKey;
    const k1 = preMix ? fmix32(rawAddr) : rawAddr;
    const s0 = new Array(RA32X32_LANES);
    const s1 = new Array(RA32X32_LANES);
    const w = new Array(RA32X32_LANES);
    const laneTraces = new Array(RA32X32_LANES);
    for (let l = 0; l < RA32X32_LANES; l++) {
      const lt = ra32x32VecInitLane(k0, k1, l);
      laneTraces[l] = lt;
      s0[l] = lt.s0;
      s1[l] = lt.s1;
      w[l] = lt.w;
    }
    const state = { s0, s1, w };
    return {
      state,
      trace: {
        rawKey, rawAddr, preMix: !!preMix, k0, k1,
        laneTraces,
        initState: { s0: s0.slice(), s1: s1.slice(), w: w.slice() }
      }
    };
  }

  function ra32x32VecRowStep(st) {
    const s0Next = new Array(RA32X32_LANES);
    const s1Next = new Array(RA32X32_LANES);
    const outputs = new Array(RA32X32_LANES);
    const laneSteps = new Array(RA32X32_LANES);

    for (let l = 0; l < RA32X32_LANES; l++) {
      const s0In = st.s0[l];
      const s1In = st.s1[l];
      const wIn = st.w[l];

      const s0Add = add32(s0In, wIn);
      const s1Add = add32(s1In, s0Add);
      const r0Shr12 = s1Add >>> 12;
      const s0Out = u32(s0Add ^ r0Shr12);
      const r1Shl3 = u32(s0Out << 3);
      const s1Out = u32(s1Add ^ r1Shl3);

      const r1Mix = add32(r1Shl3, s1Out);
      const r0Shl17 = u32(r1Mix << 17);
      const r1Fold = add32(r1Mix, r0Shl17);
      const r0Shr15 = r1Fold >>> 15;
      const out = u32(r0Shr15 ^ r1Fold);

      s0Next[l] = s0Out;
      s1Next[l] = s1Out;
      outputs[l] = out;
      laneSteps[l] = {
        lane: l, s0In, s1In, wIn,
        s0Add, s1Add, r0Shr12, s0Out, r1Shl3, s1Out,
        r1Mix, r0Shl17, r1Fold, r0Shr15, out
      };
    }

    return {
      stateIn: { s0: st.s0.slice(), s1: st.s1.slice(), w: st.w.slice() },
      laneSteps,
      outputs,
      stateOut: { s0: s0Next, s1: s1Next, w: st.w.slice() }
    };
  }

  /* ===================================================================== *
   * 7. RA32-rtl (family/ra32_rtl/ra32_rtl.h)                              *
   * ===================================================================== */
  const RTL_SBOX4 = [
    0xC, 0x5, 0x6, 0xB, 0x9, 0x0, 0xA, 0xD,
    0x3, 0xE, 0xF, 0x8, 0x4, 0x7, 0x1, 0x2
  ];
  const RTL_RC64 = [
    0x9E3779B97F4A7C15n,
    0xBF58476D1CE4E5B9n,
    0x94D049BB133111EBn,
    0xD1B54A32D192ED03n,
    0x243F6A8885A308D3n,
    0x13198A2E03707344n
  ];

  function ra32RtlSpn64Eval(key32, addr32) {
    const key = u32(key32);
    const addr = u32(addr32);
    const packed = pack64(addr, key);
    let st = packed ^ RTL_RC64[0];
    const st0 = st;
    const rounds = [];
    for (let r = 0; r < 5; r++) {
      let sb = 0n;
      for (let i = 0; i < 16; i++) {
        const nib = Number((st >> BigInt(4 * i)) & 0xFn);
        sb |= BigInt(RTL_SBOX4[nib]) << BigInt(4 * i);
      }
      let wp = 0n;
      for (let i = 0; i < 64; i++) {
        const srcIdx = (17 * i + 5) & 63;
        const bit = (sb >> BigInt(srcIdx)) & 1n;
        wp |= bit << BigInt(i);
      }
      const lo = lo32(wp);
      const hi = hi32(wp);
      const lo1 = u32(lo ^ rotl32(lo, 11) ^ rotl32(lo, 22));
      const hi1 = u32(hi ^ rotl32(hi, 7) ^ rotl32(hi, 19));
      const lo2 = u32(lo1 ^ rotl32(hi1, 5));
      const hi2 = u32(hi1 ^ rotl32(lo2, 13));
      const stNext = pack64(hi2, lo2) ^ RTL_RC64[r + 1];
      rounds.push({
        round: r + 1,
        stIn: st, sb, wp, lo, hi, lo1, hi1, lo2, hi2,
        rc: RTL_RC64[r + 1],
        stOut: stNext
      });
      st = stNext;
    }
    return { key, addr, packed, st0, rounds, h0: st };
  }

  function ra32RtlInit2d(key32, addr32) {
    const spn = ra32RtlSpn64Eval(key32, addr32);
    const h0 = spn.h0;
    const kRtl = lo32(h0);
    const sRtl = u32(hi32(h0) | 1);
    const m0 = u32(rotl32(sRtl, 7) ^ kRtl);
    const cons = kRtl;
    const wc64 = pack64(u32(kRtl ^ 0x9e3779b9), sRtl);
    const sc64 = pack64(u32(rotl32(kRtl, 17) ^ 0x85ebca6b), sRtl);
    const stepL2 = u32(sRtl << 1);
    const state = { s_rtl: sRtl, m0, cons, wc64, sc64, step_l2: stepL2 };
    return {
      state,
      trace: { spn, h0, kRtl, initState: { ...state } }
    };
  }

  function ra32RtlSeed64To2d(seed64) {
    const s = u64(seed64);
    return {
      key: u32(lo32(s) ^ 0xdeadbeef),
      addr: u32(hi32(s) ^ 0x01234567)
    };
  }

  function ra32RtlStep(st) {
    const { s_rtl, m0, cons, wc64, sc64, step_l2 } = st;
    const sShl1 = u32(cons << 1);
    const a = u32(m0 ^ sShl1);
    const s = add32(cons, a);
    const wcLo = lo32(wc64);
    const wcHi = hi32(wc64);
    const wcHiRot11 = rotl32(wcHi, 11);
    const wl = u32(wcLo ^ wcHiRot11);
    const b = u32(s ^ m0);
    const u = u32(a ^ (a >>> 13));
    const uRot11 = rotl32(u, 11);
    const c0 = u32(uRot11 ^ b);
    const out = u32(c0 ^ (c0 >>> 17));

    const wlPlusS = add32(wl, s_rtl);
    const li = rotl32(u32(wlPlusS ^ cons), 13);
    const l0 = add32(wl, step_l2);
    const wc64Next = add64(wc64, sc64);
    const m0Next = add32(m0, add32(li, l0));
    const consMix = add32(add32(out, s), l0);
    const consNext = u32(cons ^ consMix);

    const nextState = {
      s_rtl, m0: m0Next, cons: consNext,
      wc64: wc64Next, sc64, step_l2
    };
    return {
      stateIn: { s_rtl, m0, cons, wc64, sc64, step_l2, wcLo, wcHi },
      sShl1, a, s, wcLo, wcHi, wcHiRot11, wl, b, u, uRot11, c0, out,
      wlPlusS, li, l0, wc64Next, m0Next, consMix, consNext,
      outputs: [out],
      stateOut: nextState
    };
  }

  /* ===================================================================== *
   * 8. Unified Multi-Family Trace Builder & Golden KAT Self-Test          *
   * ===================================================================== */
  function resolveCoords(memberId, opts) {
    const mode = (opts && opts.coordMode) || '2d';
    if (mode === 'seed64') {
      const seed64 = u64(opts.seed64 != null ? opts.seed64 : 0n);
      if (memberId === 'ra64') {
        const p = ra64Seed64To2d(seed64);
        return { mode, seed64, key: p.key, addr: p.addr, preMix: false };
      }
      if (memberId === 'ra32') {
        const p = ra32Seed64To2d(seed64);
        return { mode, seed64, key: p.key, addr: p.addr, preMix: false };
      }
      if (memberId === 'ra4x32') {
        const p = ra4x32Seed64To2d(seed64);
        return { mode, seed64, key: p.key, addr: p.addr, preMix: false };
      }
      if (memberId === 'ra32x32_vec') {
        const p = ra32x32VecSeed64To2d(seed64);
        return { mode, seed64, key: p.rawKey, addr: p.rawAddr, preMix: true };
      }
      if (memberId === 'ra32_rtl') {
        const p = ra32RtlSeed64To2d(seed64);
        return { mode, seed64, key: p.key, addr: p.addr, preMix: false };
      }
    }
    if (memberId === 'ra64') {
      return {
        mode: '2d',
        seed64: null,
        key: u64(opts.key != null ? opts.key : 0n),
        addr: u64(opts.addr != null ? opts.addr : RA64_WEYL_STEP),
        preMix: false
      };
    }
    return {
      mode: '2d',
      seed64: null,
      key: u32(opts.key != null ? opts.key : 0),
      addr: u32(opts.addr != null ? opts.addr : 1),
      preMix: memberId === 'ra32x32_vec' ? (opts.preMix !== false) : false
    };
  }

  function buildTrace(memberId, opts) {
    const meta = MEMBERS[memberId];
    if (!meta) throw new Error('Unknown RA member: ' + memberId);
    const numSteps = Math.max(1, Math.min(256, Number((opts && opts.numSteps) || 12)));
    const coords = resolveCoords(memberId, opts || {});

    let initRes;
    let stepFn;
    if (memberId === 'ra64') {
      initRes = ra64Init2d(coords.key, coords.addr);
      stepFn = ra64Step;
    } else if (memberId === 'ra32') {
      initRes = ra32Init2d(coords.key, coords.addr);
      stepFn = ra32Step;
    } else if (memberId === 'ra4x32') {
      initRes = ra4x32Init2d(coords.key, coords.addr);
      stepFn = ra4x32Step;
    } else if (memberId === 'ra32x32_vec') {
      initRes = ra32x32VecInit2d(coords.key, coords.addr, coords.preMix);
      stepFn = ra32x32VecRowStep;
    } else {
      initRes = ra32RtlInit2d(coords.key, coords.addr);
      stepFn = ra32RtlStep;
    }

    let st = initRes.state;
    const steps = [];
    const flatWords = [];
    for (let i = 0; i < numSteps; i++) {
      const s = stepFn(st);
      s.stepIndex = i + 1;
      steps.push(s);
      for (let j = 0; j < s.outputs.length; j++) {
        flatWords.push(s.outputs[j]);
      }
      st = s.stateOut;
    }

    return {
      memberId,
      meta,
      coords,
      numSteps,
      seedTrace: initRes.trace,
      steps,
      flatWords
    };
  }

  /* Generate exactly `count` canonical flat words from seed64 (matching family KAT.hex files). */
  function generateKatWords(memberId, seed64, count) {
    const meta = MEMBERS[memberId];
    const numSteps = Math.ceil(count / meta.wordsPerStep);
    const tr = buildTrace(memberId, {
      coordMode: 'seed64',
      seed64: u64(seed64),
      numSteps
    });
    return tr.flatWords.slice(0, count);
  }

  /* Evaluate K=1 / first-draw output at 2D coordinate (key, addr). */
  function eval2dK1(memberId, key, addr, preMix) {
    const tr = buildTrace(memberId, {
      coordMode: '2d',
      key,
      addr,
      preMix: preMix !== false,
      numSteps: 1
    });
    return {
      firstWord: tr.flatWords[0],
      stepOutputs: tr.steps[0].outputs,
      trace: tr
    };
  }

  /* Compute next_double() matching C header convention starting at step index (1-based). */
  function computeNextDouble(trace, stepIndex) {
    const meta = trace.meta;
    const idx0 = Math.max(0, (stepIndex || 1) - 1);
    if (meta.wordBits === 64) {
      const w64 = trace.flatWords[idx0] != null ? trace.flatWords[idx0] : trace.flatWords[0];
      return u64ToDouble(w64);
    }
    const wordStart = idx0 * meta.wordsPerStep;
    let lo = trace.flatWords[wordStart];
    let hi = trace.flatWords[wordStart + 1];
    if (lo == null || hi == null) {
      const extra = buildTrace(trace.memberId, {
        coordMode: trace.coords.mode,
        seed64: trace.coords.seed64,
        key: trace.coords.key,
        addr: trace.coords.addr,
        preMix: trace.coords.preMix,
        numSteps: Math.max(trace.numSteps, idx0 + 2)
      });
      lo = extra.flatWords[wordStart];
      hi = extra.flatWords[wordStart + 1];
    }
    return u64ToDouble(pack64(hi, lo));
  }

  /* Run embedded browser self-test across all 5 members for seed64 = 0x0 and 0x1234. */
  function runSelfTest() {
    const details = [];
    let passed = 0;
    for (const id of MEMBER_ORDER) {
      const meta = MEMBERS[id];
      const fmt = meta.wordBits === 64 ? hex64 : hex32;
      let ok = true;
      const seeds = {};
      for (const seedHex of ['0x0', '0x1234']) {
        const expected = meta.katExpected[seedHex];
        const got = generateKatWords(id, BigInt(seedHex), expected.length).map(fmt);
        let seedOk = true;
        for (let i = 0; i < expected.length; i++) {
          if (got[i] !== expected[i]) {
            seedOk = false;
            ok = false;
          }
        }
        seeds[seedHex] = { ok: seedOk, expected, got };
      }
      if (ok) passed++;
      details.push({ id, name: meta.name, ok, seeds });
    }
    return { ok: passed === MEMBER_ORDER.length, passed, total: MEMBER_ORDER.length, details };
  }

  /* ===================================================================== *
   * 9. Differential Cascade Extraction (for Diff HUD across all 5 members)*
   * ===================================================================== */
  function buildDiffCascade(traceA, traceB, stepIdx, lane) {
    const id = traceA.memberId;
    const sIdx = Math.max(0, Math.min(traceA.steps.length - 1, (stepIdx || 1) - 1));
    const stA = traceA.steps[sIdx];
    const stB = traceB.steps[sIdx];
    const rows = [];
    const push32 = (name, a, b, phase) => {
      const dx = u32(a ^ b);
      rows.push({ name, bits: 32, a: u32(a), b: u32(b), dx, popc: popc32(dx), phase });
    };
    const push64 = (name, a, b, phase) => {
      const dx = (a ^ b) & MASK64;
      rows.push({ name, bits: 64, a: u64(a), b: u64(b), dx, popc: popc64(dx), phase });
    };

    if (id === 'ra64') {
      const iA = traceA.seedTrace.inj, iB = traceB.seedTrace.inj;
      push64('key64 (input)', iA.key, iB.key, 'I_2D');
      push64('addr64 (input)', iA.addr, iB.addr, 'I_2D');
      push64('I_2D: u1 (mul1)', iA.u1, iB.u1, 'I_2D');
      push64('I_2D: v2 (mul2)', iA.v2, iB.v2, 'I_2D');
      push64('I_2D: u (out)', iA.u, iB.u, 'I_2D');
      push64('I_2D: v (out)', iA.v, iB.v, 'I_2D');
      push64('init b', traceA.seedTrace.initState.b, traceB.seedTrace.initState.b, 'Init');
      push64('init c', traceA.seedTrace.initState.c, traceB.seedTrace.initState.c, 'Init');
      push64('Step a ^ c', stA.ac, stB.ac, 'Core O');
      push64('Step out (u64)', stA.out, stB.out, 'Output');
      push64('Next w\'', stA.wNext, stB.wNext, 'Core T');
      push64('Next a\'', stA.aNext, stB.aNext, 'Core T');
      push64('Next c\'', stA.cNext, stB.cNext, 'Core T');
    } else if (id === 'ra32') {
      const iA = traceA.seedTrace.inj, iB = traceB.seedTrace.inj;
      push32('key32 (input)', iA.key, iB.key, 'I_2D');
      push32('addr32 (input)', iA.addr, iB.addr, 'I_2D');
      push32('I_2D: u2', iA.u2, iB.u2, 'I_2D');
      push32('I_2D: v2', iA.v2, iB.v2, 'I_2D');
      push32('I_2D: u (out)', iA.u, iB.u, 'I_2D');
      push32('I_2D: v (out)', iA.v, iB.v, 'I_2D');
      push32('Step u = rotl(a^c,13)+b', stA.uScr, stB.uScr, 'Core O');
      push32('Step q = rotl(u,17)+d', stA.q, stB.q, 'Core O');
      push32('Step out = q^(q>>15)', stA.out, stB.out, 'Output');
      push32('Next a\' = b+w0', stA.aNext, stB.aNext, 'Core T');
      push32('Next b\' = c+rotl(w1,13)', stA.bNext, stB.bNext, 'Core T');
      push32('Next d\' = d+rotl(a,7)', stA.dNext, stB.dNext, 'Core T');
    } else if (id === 'ra4x32') {
      const iA = traceA.seedTrace.inj, iB = traceB.seedTrace.inj;
      push32('key32 (input)', iA.key, iB.key, 'I_2D');
      push32('addr32 (input)', iA.addr, iB.addr, 'I_2D');
      for (let r = 0; r < 5; r++) {
        const rA = iA.rounds[r], rB = iB.rounds[r];
        push32('I_2D R' + (r + 1) + ' (' + rA.target + ')', rA.out, rB.out, 'I_2D');
      }
      push32('Step x0 = a+rotl(c,13)', stA.x0, stB.x0, 'Core O');
      push32('Step u0 = x0+x1', stA.u0, stB.u0, 'Core O');
      push32('Step out[0] (v0)', stA.out0, stB.out0, 'Output');
      push32('Step out[1] (v1)', stA.out1, stB.out1, 'Output');
      push32('Step out[2] (v2)', stA.out2, stB.out2, 'Output');
      push32('Step out[3] (v3)', stA.out3, stB.out3, 'Output');
      push32('Next c\' = d+chi(w0,b,c)', stA.cNext, stB.cNext, 'Core T');
    } else if (id === 'ra32x32_vec') {
      const l = Math.max(0, Math.min(31, Number(lane) || 0));
      const ltA = traceA.seedTrace.laneTraces[l];
      const ltB = traceB.seedTrace.laneTraces[l];
      const lsA = stA.laneSteps[l];
      const lsB = stB.laneSteps[l];
      push32('raw key', traceA.seedTrace.rawKey, traceB.seedTrace.rawKey, 'I_2D');
      push32('raw addr', traceA.seedTrace.rawAddr, traceB.seedTrace.rawAddr, 'I_2D');
      push32('k0 (after pre-mix)', ltA.k0, ltB.k0, 'I_2D');
      push32('k1 + l (l=' + l + ')', ltA.r4In, ltB.r4In, 'I_2D');
      push32('I_2D: w[' + l + ']', ltA.w, ltB.w, 'Init');
      push32('I_2D: s0[' + l + ']', ltA.s0, ltB.s0, 'Init');
      push32('I_2D: s1[' + l + ']', ltA.s1, ltB.s1, 'Init');
      push32('Step s0\' = (s0+w)^(s1>>12)', lsA.s0Out, lsB.s0Out, 'Core T');
      push32('Step s1\' = (s1+s0)^(s0\'<<3)', lsA.s1Out, lsB.s1Out, 'Core T');
      push32('Step r1 fold', lsA.r1Fold, lsB.r1Fold, 'Core O');
      push32('Step out[' + l + ']', lsA.out, lsB.out, 'Output');
    } else {
      const spA = traceA.seedTrace.spn, spB = traceB.seedTrace.spn;
      push32('key32 (input)', spA.key, spB.key, 'I_2D');
      push32('addr32 (input)', spA.addr, spB.addr, 'I_2D');
      for (let r = 0; r < 5; r++) {
        push64('SPN64 Round ' + (r + 1), spA.rounds[r].stOut, spB.rounds[r].stOut, 'I_2D');
      }
      push32('Step a = m0^(cons<<1)', stA.a, stB.a, 'Core O');
      push32('Step wl = lo^rotl(hi,11)', stA.wl, stB.wl, 'Core T');
      push32('Step c0 = rotl(u,11)^b', stA.c0, stB.c0, 'Core O');
      push32('Step out = c0^(c0>>17)', stA.out, stB.out, 'Output');
      push32('Next m0\' = m0+li+l0', stA.m0Next, stB.m0Next, 'Core T');
      push32('Next cons\'', stA.consNext, stB.consNext, 'Core T');
    }
    return rows;
  }

  return {
    MEMBERS,
    MEMBER_ORDER,
    MASK64,
    RA64_WEYL_STEP,
    RA32_WEYL_STEP64,
    RA4X32_WEYL_S0,
    RA4X32_WEYL_S1,
    RA32X32_LANES,
    RTL_SBOX4,
    RTL_RC64,
    u32, add32, mul32, rotl32, fshl32, shlAdd32, chi32, addCarry32,
    u64, add64, mul64, rotl64, lo32, hi32, pack64,
    popc32, popc64, hex32, hex64, bin32, bin64,
    u64ToDouble, parseUint32, parseUint64, fmix32,
    ra64Init2d, ra64Seed64To2d, ra64Step,
    ra32Init2d, ra32Seed64To2d, ra32Step,
    ra4x32Init2d, ra4x32Seed64To2d, ra4x32Step,
    ra32x32VecInit2d, ra32x32VecSeed64To2d, ra32x32VecRowStep,
    ra32RtlInit2d, ra32RtlSeed64To2d, ra32RtlStep,
    buildTrace, generateKatWords, eval2dK1, computeNextDouble,
    runSelfTest, buildDiffCascade
  };
});
