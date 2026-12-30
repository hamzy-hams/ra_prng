#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""
Bit-exact differential verifier for visualizer/ra_family_core.js against:
  1. All five frozen Golden KAT files (family/{ra64,ra32,ra4x32,ra32x32_vec,ra32_rtl}/KAT.hex).
  2. Compiled C99 reference headers (family/*/*.h) across edge-case 2D coordinates,
     32-bit Weyl carry boundaries, multi-row vector streams, and IEEE-754 next_double().
"""
from __future__ import annotations

import json
import subprocess
import sys
import tempfile
from pathlib import Path

VIS_DIR = Path(__file__).resolve().parent
REPO_ROOT = VIS_DIR.parent
FAMILY_DIR = REPO_ROOT / "family"
CORE_JS = VIS_DIR / "ra_family_core.js"

MEMBERS = ["ra64", "ra32", "ra4x32", "ra32x32_vec", "ra32_rtl"]


def parse_kat_hex(path: Path) -> list[tuple[str, list[str]]]:
    sections: list[tuple[str, list[str]]] = []
    cur_seed: str | None = None
    cur_words: list[str] = []
    for raw in path.read_text(encoding="utf-8").splitlines():
        line = raw.strip()
        if not line:
            continue
        if line.startswith("# seed64="):
            if cur_seed is not None:
                sections.append((cur_seed, cur_words))
            cur_seed = line.split("=", 1)[1].strip()
            cur_words = []
        elif not line.startswith("#"):
            if cur_seed is None:
                raise ValueError(f"Word before # seed64= header in {path}")
            cur_words.append(line.lower())
    if cur_seed is not None:
        sections.append((cur_seed, cur_words))
    return sections


def run_node_json(js_snippet: str) -> object:
    proc = subprocess.run(
        ["node", "-e", js_snippet],
        cwd=str(REPO_ROOT),
        capture_output=True,
        text=True,
        check=False,
    )
    if proc.returncode != 0:
        raise RuntimeError(f"Node.js failed ({proc.returncode}):\n{proc.stderr}")
    return json.loads(proc.stdout)


def verify_golden_kats() -> tuple[int, int]:
    kat_spec = {}
    total_words = 0
    for member in MEMBERS:
        sections = parse_kat_hex(FAMILY_DIR / member / "KAT.hex")
        if len(sections) < 2:
            raise AssertionError(f"{member}/KAT.hex has <2 seed sections")
        kat_spec[member] = [(seed, len(words)) for seed, words in sections]
        total_words += sum(len(words) for _, words in sections)

    js = f"""
const core = require({json.dumps(str(CORE_JS))});
const spec = {json.dumps(kat_spec)};
const out = {{}};
const selfTest = core.runSelfTest();
for (const [m, secs] of Object.entries(spec)) {{
  const fmt = core.MEMBERS[m].wordBits === 64 ? core.hex64 : core.hex32;
  out[m] = secs.map(([seedHex, n]) => core.generateKatWords(m, BigInt(seedHex), n).map(fmt));
}}
console.log(JSON.stringify({{ selfTest, out }}));
"""
    res = run_node_json(js)
    assert isinstance(res, dict)
    st = res["selfTest"]
    if not st["ok"]:
        raise AssertionError(f"Embedded browser self-test failed: {st}")

    mismatches = 0
    for member in MEMBERS:
        sections = parse_kat_hex(FAMILY_DIR / member / "KAT.hex")
        got_sections = res["out"][member]
        for (seed_hex, exp_words), got_words in zip(sections, got_sections):
            for idx, (ew, gw) in enumerate(zip(exp_words, got_words)):
                if ew != gw:
                    print(
                        f"FAIL KAT {member} seed64={seed_hex} word[{idx}]: "
                        f"expected={ew} got={gw}",
                        file=sys.stderr,
                    )
                    mismatches += 1
                    if mismatches >= 10:
                        return total_words, mismatches
    return total_words, mismatches


C_DRIVER = r"""
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>

#include "ra64/ra64.h"
#include "ra32/ra32.h"
#include "ra4x32/ra4x32.h"
#include "ra32x32_vec/ra32x32_vec.h"
#include "ra32_rtl/ra32_rtl.h"

static void dump_ra64(uint64_t k, uint64_t a, int n) {
    ra64_t st;
    ra64_init_2d(&st, k, a);
    uint64_t k1 = ra64_eval_2d_k1(k, a);
    printf("RA64 %016" PRIx64 " %016" PRIx64 " K1 %016" PRIx64, k, a, k1);
    for (int i = 0; i < n; ++i) printf(" %016" PRIx64, ra64_next_u64(&st));
    printf(" DBL %.17g\n", ra64_next_double(&st));
}

static void dump_ra32(uint32_t k, uint32_t a, int n) {
    ra32_t st;
    ra32_init_2d(&st, k, a);
    uint32_t k1 = ra32_eval_2d_k1(k, a);
    printf("RA32 %08" PRIx32 " %08" PRIx32 " K1 %08" PRIx32, k, a, k1);
    for (int i = 0; i < n; ++i) printf(" %08" PRIx32, ra32_next_u32(&st));
    printf(" DBL %.17g\n", ra32_next_double(&st));
}

static void dump_ra4x32(uint32_t k, uint32_t a, int n) {
    ra4x32_t st;
    ra4x32_init_2d(&st, k, a);
    uint32_t k1 = ra4x32_eval_k1(k, a);
    printf("RA4X32 %08" PRIx32 " %08" PRIx32 " K1 %08" PRIx32, k, a, k1);
    for (int i = 0; i < n; ++i) printf(" %08" PRIx32, ra4x32_next_u32(&st));
    printf(" DBL %.17g\n", ra4x32_next_double(&st));
}

static void dump_ra32x32_vec(uint32_t k, uint32_t a, int pre_mix, int n) {
    ra32x32_vec_t st;
    uint32_t k0 = pre_mix ? ra32x32_vec_fmix32(k) : k;
    uint32_t k1 = pre_mix ? ra32x32_vec_fmix32(a) : a;
    ra32x32_vec_init_2d(&st, k0, k1);
    printf("RA32X32_VEC %08" PRIx32 " %08" PRIx32 " %d", k, a, pre_mix);
    for (int i = 0; i < n; ++i) printf(" %08" PRIx32, ra32x32_vec_next_u32(&st));
    printf(" DBL %.17g\n", ra32x32_vec_next_double(&st));
}

static void dump_ra32_rtl(uint32_t k, uint32_t a, int n) {
    ra32_rtl_t st;
    ra32_rtl_init(&st, k, a);
    printf("RA32_RTL %08" PRIx32 " %08" PRIx32, k, a);
    for (int i = 0; i < n; ++i) printf(" %08" PRIx32, ra32_rtl_next_u32(&st));
    printf(" DBL %.17g\n", ra32_rtl_next_double(&st));
}

int main(void) {
    const uint64_t cases64[][2] = {
        {0ULL, 0ULL},
        {0ULL, 0x9E3779B97F4A7C15ULL},
        {0xFFFFFFFFFFFFFFFFULL, 0xFFFFFFFFFFFFFFFFULL},
        {0xDEADBEEFCAFEBABEULL, 0x0123456789ABCDEFULL},
        {0x8000000000000000ULL, 0x7FFFFFFFFFFFFFFFULL},
        {1ULL, 0xFFFFFFFFFFFFFFFEULL}
    };
    for (size_t i = 0; i < sizeof(cases64) / sizeof(cases64[0]); ++i) {
        dump_ra64(cases64[i][0], cases64[i][1], 64);
    }

    const uint32_t cases32[][2] = {
        {0u, 0u},
        {0x12345678u, 0x00000001u},
        {0xFFFFFFFFu, 0xFFFFFFFFu},
        {0xDEADBEEFu, 0x01234567u},
        {0x80000000u, 0x7FFFFFFFu},
        {0x61C88647u, 0xFFFFFFF0u},
        {0xFFFFFFF0u, 0x00000000u}
    };
    for (size_t i = 0; i < sizeof(cases32) / sizeof(cases32[0]); ++i) {
        dump_ra32(cases32[i][0], cases32[i][1], 64);
        dump_ra4x32(cases32[i][0], cases32[i][1], 64);
        dump_ra32x32_vec(cases32[i][0], cases32[i][1], 1, 96);
        dump_ra32x32_vec(cases32[i][0], cases32[i][1], 0, 96);
        dump_ra32_rtl(cases32[i][0], cases32[i][1], 64);
    }
    return 0;
}
"""


def verify_c99_differential() -> tuple[int, int]:
    with tempfile.TemporaryDirectory() as td:
        c_path = Path(td) / "diff_driver.c"
        bin_path = Path(td) / "diff_driver"
        c_path.write_text(C_DRIVER, encoding="utf-8")
        comp = subprocess.run(
            ["gcc", "-std=c99", "-O2", f"-I{FAMILY_DIR}", str(c_path), "-o", str(bin_path)],
            capture_output=True,
            text=True,
            check=False,
        )
        if comp.returncode != 0:
            raise RuntimeError(f"gcc failed:\n{comp.stderr}")
        run_c = subprocess.run([str(bin_path)], capture_output=True, text=True, check=True)
        c_lines = [ln.strip() for ln in run_c.stdout.splitlines() if ln.strip()]

    parsed_cases = []
    for ln in c_lines:
        toks = ln.split()
        tag = toks[0]
        dbl_idx = toks.index("DBL")
        dbl_val = float(toks[dbl_idx + 1])
        if tag in ("RA64", "RA32", "RA4X32"):
            assert toks[3] == "K1"
            parsed_cases.append({
                "tag": tag,
                "key": toks[1],
                "addr": toks[2],
                "preMix": False,
                "k1": toks[4],
                "words": toks[5:dbl_idx],
                "dbl": dbl_val,
            })
        elif tag == "RA32X32_VEC":
            parsed_cases.append({
                "tag": tag,
                "key": toks[1],
                "addr": toks[2],
                "preMix": toks[3] == "1",
                "k1": None,
                "words": toks[4:dbl_idx],
                "dbl": dbl_val,
            })
        elif tag == "RA32_RTL":
            parsed_cases.append({
                "tag": tag,
                "key": toks[1],
                "addr": toks[2],
                "preMix": False,
                "k1": None,
                "words": toks[3:dbl_idx],
                "dbl": dbl_val,
            })

    js = f"""
const core = require({json.dumps(str(CORE_JS))});
const cases = {json.dumps([
    {"tag": c["tag"], "key": c["key"], "addr": c["addr"], "preMix": c["preMix"], "n": len(c["words"])}
    for c in parsed_cases
])};
const tagMap = {{
  RA64: 'ra64',
  RA32: 'ra32',
  RA4X32: 'ra4x32',
  RA32X32_VEC: 'ra32x32_vec',
  RA32_RTL: 'ra32_rtl'
}};
const results = cases.map((c) => {{
  const m = tagMap[c.tag];
  const meta = core.MEMBERS[m];
  const fmt = meta.wordBits === 64 ? core.hex64 : core.hex32;
  const key = meta.coordBits === 64 ? BigInt('0x' + c.key) : parseInt(c.key, 16) >>> 0;
  const addr = meta.coordBits === 64 ? BigInt('0x' + c.addr) : parseInt(c.addr, 16) >>> 0;
  const extraWords = meta.wordBits === 64 ? 1 : 2;
  const totalWords = c.n + extraWords;
  const numSteps = Math.ceil(totalWords / meta.wordsPerStep);
  const tr = core.buildTrace(m, {{ coordMode: '2d', key, addr, preMix: c.preMix, numSteps }});
  const words = tr.flatWords.slice(0, c.n).map(fmt);
  const k1 = fmt(core.eval2dK1(m, key, addr, c.preMix).firstWord);
  let dbl;
  if (meta.wordBits === 64) {{
    dbl = core.u64ToDouble(tr.flatWords[c.n]).value;
  }} else {{
    dbl = core.u64ToDouble(core.pack64(tr.flatWords[c.n + 1], tr.flatWords[c.n])).value;
  }}
  return {{ k1, words, dbl }};
}});
console.log(JSON.stringify(results));
"""
    js_res = run_node_json(js)
    assert isinstance(js_res, list)

    total_checks = 0
    mismatches = 0
    for c_case, j_case in zip(parsed_cases, js_res):
        if c_case["k1"] is not None:
            total_checks += 1
            if c_case["k1"] != j_case["k1"]:
                print(
                    f"FAIL K1 {c_case['tag']} ({c_case['key']},{c_case['addr']}): "
                    f"C={c_case['k1']} JS={j_case['k1']}",
                    file=sys.stderr,
                )
                mismatches += 1
        for idx, (cw, jw) in enumerate(zip(c_case["words"], j_case["words"])):
            total_checks += 1
            if cw != jw:
                print(
                    f"FAIL DIFF {c_case['tag']} ({c_case['key']},{c_case['addr']})[{idx}]: "
                    f"C={cw} JS={jw}",
                    file=sys.stderr,
                )
                mismatches += 1
                if mismatches >= 10:
                    return total_checks, mismatches
        total_checks += 1
        if abs(c_case["dbl"] - float(j_case["dbl"])) > 0.0:
            print(
                f"FAIL DBL {c_case['tag']} ({c_case['key']},{c_case['addr']}): "
                f"C={c_case['dbl']!r} JS={j_case['dbl']!r}",
                file=sys.stderr,
            )
            mismatches += 1
    return total_checks, mismatches


def main() -> int:
    kat_words, kat_bad = verify_golden_kats()
    print(f"[{'PASS' if kat_bad == 0 else 'FAIL'}] Golden KAT.hex (5/5 members): {kat_words - kat_bad}/{kat_words} words exact")
    diff_checks, diff_bad = verify_c99_differential()
    print(f"[{'PASS' if diff_bad == 0 else 'FAIL'}] C99 Differential + next_double() (5/5 members): {diff_checks - diff_bad}/{diff_checks} checks exact")
    if kat_bad or diff_bad:
        return 1
    print(f"ALL OK: {kat_words + diff_checks} total bit-exact checks, 0 mismatches.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
