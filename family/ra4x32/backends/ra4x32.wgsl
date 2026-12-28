// SPDX-License-Identifier: Apache-2.0
//
// RA4x32 (v1.0.0-rc) — Bit-Exact WebGPU WGSL Execution Backend
// Pure 32-bit portable shader: 0-u64 (no SHADER_INT64), 0-MUL, 24 B state -> vec4<u32>/step.
// Reproduces family/ra_simt/KAT.hex bit-for-bit.

struct Ra4x32State {
    w0: u32,
    w1: u32,
    a: u32,
    b: u32,
    c: u32,
    d: u32,
};

fn ra4x32_shl_add32(x: u32, y: u32, k: u32) -> u32 {
    return x + (y << k);
}

fn ra4x32_fshl32(hi: u32, lo: u32, s: u32) -> u32 {
    return (hi << s) | (lo >> (32u - s));
}

fn ra4x32_rotl32(x: u32, s: u32) -> u32 {
    return ra4x32_fshl32(x, x, s);
}

fn ra4x32_chi(a: u32, b: u32, c: u32) -> u32 {
    return a ^ ((~b) & c);
}

fn ra4x32_inject_2d_uv(key: u32, addr: u32) -> vec2<u32> {
    var u: u32 = key + 0x9E3779B9u;
    var v: u32 = addr + 0x85EBCA6Bu;
    {
        let s: u32 = ra4x32_shl_add32(v, v, 7u);
        let vm: u32 = ra4x32_chi(s, v ^ 0xC2B2AE35u, ra4x32_shl_add32(v, s, 3u));
        u = u + vm;
        u = ra4x32_shl_add32(u, u, 5u);
        u = u ^ (u >> 15u);
    }
    {
        let s: u32 = ra4x32_shl_add32(u, u, 11u);
        let um: u32 = ra4x32_chi(s, u ^ 0x27D4EB2Fu, ra4x32_shl_add32(u, s, 3u));
        v = v + um;
        v = ra4x32_shl_add32(v, v, 9u);
        v = v ^ (v >> 16u);
    }
    {
        let s: u32 = ra4x32_shl_add32(v, v, 9u);
        let vm: u32 = ra4x32_chi(s, v ^ 0x5C85D78Cu, ra4x32_shl_add32(v, s, 3u));
        u = u + vm;
        u = ra4x32_shl_add32(u, u, 7u);
        u = u ^ (u >> 14u);
    }
    {
        let s: u32 = ra4x32_shl_add32(u, u, 13u);
        let um: u32 = ra4x32_chi(s, u ^ 0xA23F2144u, ra4x32_shl_add32(u, s, 3u));
        v = v + um;
        v = ra4x32_shl_add32(v, v, 6u);
        v = v ^ (v >> 15u);
    }
    {
        let s: u32 = ra4x32_shl_add32(v, v, 11u);
        let vm: u32 = ra4x32_chi(s, v ^ 0x6A09E667u, ra4x32_shl_add32(v, s, 3u));
        u = u + vm;
        u = ra4x32_shl_add32(u, u, 5u);
        u = u ^ (u >> 16u);
    }
    return vec2<u32>(u, v);
}

fn ra4x32_seed_2d(key: u32, addr: u32) -> Ra4x32State {
    let uv = ra4x32_inject_2d_uv(key, addr);
    let u = uv.x;
    let v = uv.y;
    let a = ra4x32_shl_add32(u ^ (v >> 15u), v, 7u) + 0x85EBCA6Bu;
    let b = ra4x32_shl_add32(v ^ (u >> 17u), u, 9u) + 0xC2B2AE35u;
    let c = ra4x32_chi(ra4x32_shl_add32(a, b, 13u) ^ (u >> 9u), u, (v >> 7u) ^ 0x6A09E667u);
    let d = ra4x32_chi(ra4x32_shl_add32(b, a, 11u) ^ (v >> 9u), v, (u >> 7u) ^ 0xBB67AE85u);
    return Ra4x32State(u, v, a, b, c, d);
}

fn ra4x32_step4(st: ptr<function, Ra4x32State>) -> vec4<u32> {
    let w0 = (*st).w0;
    let w1 = (*st).w1;
    let a = (*st).a;
    let b = (*st).b;
    let c = (*st).c;
    let d = (*st).d;

    let x0 = a + ra4x32_rotl32(c, 13u);
    let x2 = c ^ ra4x32_rotl32(x0, 7u);
    let x1 = b + ra4x32_rotl32(d, 17u);
    let x3 = d ^ ra4x32_rotl32(x1, 11u);
    let u0 = x0 + x1;
    let u2 = x2 + x3;
    let u1 = x1 ^ ra4x32_rotl32(u0, 9u);
    let u3 = x3 ^ ra4x32_rotl32(u2, 15u);
    let v0 = u0 + u3 + w0;
    let v2 = u2 + u1 + w1;
    let v3 = ra4x32_chi(u3, ra4x32_rotl32(v0, 13u), ra4x32_fshl32(v2, v0, 5u));
    let v1 = ra4x32_chi(u1, ra4x32_rotl32(v2, 17u), ra4x32_fshl32(v0, v2, 7u));
    let out = vec4<u32>(v0 ^ (v0 >> 15u), v1 ^ (v1 >> 15u), v2 ^ (v2 >> 15u), v3 ^ (v3 >> 15u));

    let w0n = w0 + 0x9E3779B9u;
    let cry = select(0u, 1u, w0n < w0);
    (*st).w0 = w0n;
    (*st).w1 = w1 + 0x7F4A7C15u + cry;
    (*st).a = b + w0;
    (*st).b = c + ra4x32_fshl32(w1, b, 13u);
    (*st).c = d + ra4x32_chi(w0, b, c);
    (*st).d = ra4x32_rotl32(a, 7u) + ra4x32_chi(d, c, b);
    return out;
}

fn ra4x32_eval_k4(key: u32, addr: u32) -> vec4<u32> {
    var st = ra4x32_seed_2d(key, addr);
    return ra4x32_step4(&st);
}
