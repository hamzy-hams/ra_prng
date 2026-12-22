#!/usr/bin/env python3
"""
summarize_stage_b2.py
Audits all Stage B2 PractRand JSON artifacts (0 ERROR, 0 unmatched R= lines)
and exports summary_b2_rmin.csv covering all external competitor specs and
RA B1 K=1 cross-check specs.
"""

import csv
import glob
import json
import sys
from pathlib import Path

BASE_DIR = Path(__file__).resolve().parent
sys.path.insert(0, str(BASE_DIR))
import run_stage_b2 as rb2

JSON_FILES = [
    "results_b2_tier1_corr_256MB.json",
    "results_b2_tier1_cont_1GB.json",
    "results_b2_tier1p_corr_1GB.json",
    "results_b2_tier1p_cont_4GB.json",
    "results_b2_ra_k1_1GB.json",
]

SEV_RANK = {
    "CLEAN": 0,
    "UNUSUAL": 1,
    "MILDLY_SUSP": 2,
    "SUSPICIOUS": 3,
    "VERY_SUSPICIOUS": 4,
    "FAIL": 5,
    "ERROR": 6,
}

SPEC_META = [
    ("Philox4x32", "native2d", "PHILOX_R10", 10, "FULL_REF"),
    ("Philox4x32", "native2d", "PHILOX_R7", 7, "PASS_T1"),
    ("Philox4x32", "native2d", "PHILOX_R6", 6, "LOCKED_RMIN"),
    ("Philox4x32", "native2d", "PHILOX_R5", 5, "FAIL_T1"),
    ("Philox4x32", "native2d", "PHILOX_R4", 4, "FAIL_T1"),
    ("ChaCha", "raw_rfc8439", "CHACHA_R8", 8, "FULL_FAST_REF"),
    ("ChaCha", "raw_rfc8439", "CHACHA_R6", 6, "PASS_T1"),
    ("ChaCha", "raw_rfc8439", "CHACHA_R4", 4, "LOCKED_RMIN"),
    ("ChaCha", "raw_rfc8439", "CHACHA_R3", 3, "FAIL_T1"),
    ("ChaCha", "raw_rfc8439", "CHACHA_R2", 2, "FAIL_T1"),
    ("Squares32", "ctr2d", "SQ32_CTR_R4", 4, "FULL_REF"),
    ("Squares32", "ctr2d", "SQ32_CTR_R3", 3, "LOCKED_RMIN"),
    ("Squares32", "ctr2d", "SQ32_CTR_R2", 2, "FAIL_T1_2D"),
    ("Squares32", "fmixkey_legacy", "SQ32_KEY_R4", 4, "FAIL_T1P_KEYCOL"),
    ("Squares32", "fmixkey_legacy", "SQ32_KEY_R3", 3, "FAIL_T1P_KEYCOL"),
    ("Squares32", "fmixkey_legacy", "SQ32_KEY_R2", 2, "FAIL_T1P_KEYCOL"),
    ("Squares32", "rawkey_diag", "SQ32_RAWKEY_R4", 4, "FAIL_T1_RAWKEY"),
    ("Squares32", "rawkey_diag", "SQ32_RAWKEY_R3", 3, "FAIL_T1_RAWKEY"),
    ("Squares64", "ctr2d", "SQ64_CTR_R5", 5, "FULL_REF"),
    ("Squares64", "ctr2d", "SQ64_CTR_R4", 4, "LOCKED_RMIN"),
    ("Squares64", "ctr2d", "SQ64_CTR_R3", 3, "FAIL_T1P_2D"),
    ("Squares64", "fmixkey_legacy", "SQ64_KEY_R5", 5, "FAIL_T1P_KEYCOL"),
    ("Squares64", "fmixkey_legacy", "SQ64_KEY_R4", 4, "FAIL_T1P_KEYCOL"),
    ("Squares64", "fmixkey_legacy", "SQ64_KEY_R3", 3, "FAIL_T1P_KEYCOL"),
    ("RA_C5_L2", "N256", "RA_C5_N256", 9, "RA_K1_CLEAN"),
    ("RA_C5_L2", "N32", "RA_C5_N32", 9, "RA_K1_CLEAN"),
    ("RA_C5_L2", "N4", "RA_C5_N4", 9, "RA_K1_CLEAN"),
    ("RA_C5_L2", "N1", "RA_C5_N1", 9, "RA_K1_CLEAN"),
    ("RA_C6_L2", "N256", "RA_C6_N256", 9, "RA_K1_CLEAN"),
    ("RA_C6_L2", "N32", "RA_C6_N32", 9, "RA_K1_CLEAN"),
]


def short_test(test_str: str | None) -> str:
    if not test_str:
        return ""
    return test_str.split(" (", 1)[0]


def fmt_single(row: dict | None) -> str:
    if row is None:
        return "-"
    v = row["verdict"]
    if v == "FAIL":
        return f"FAIL@{row['first_fail_label']}(2^{row['first_fail_log2']}):{short_test(row['first_fail_test'])}"
    return v


def fmt_group(rows: list[dict], include_mode: bool = False) -> str:
    if not rows:
        return "-"
    fails = [r for r in rows if r["verdict"] == "FAIL"]
    if fails:
        parts = []
        for r in sorted(fails, key=lambda x: (x["first_fail_log2"] or 99, x["mode"], x["seed"])):
            prefix = f"{r['mode']}@" if include_mode else f"s={r['seed']:#x}@"
            if include_mode and r["seed"] != 42:
                prefix = f"{r['mode']}(s={r['seed']:#x})@"
            parts.append(
                f"{prefix}{r['first_fail_label']}(2^{r['first_fail_log2']}):{short_test(r['first_fail_test'])}"
            )
        return "FAIL[" + "; ".join(parts) + "]"
    worst = max(rows, key=lambda r: SEV_RANK.get(r["verdict"], -1))
    wv = worst["verdict"]
    if include_mode:
        clean_cnt = sum(1 for r in rows if r["verdict"] == "CLEAN")
        if wv == "CLEAN":
            return f"CLEAN({len(rows)}/{len(rows)})"
        return f"{wv}(clean={clean_cnt}/{len(rows)})"
    clean_cnt = sum(1 for r in rows if r["verdict"] == "CLEAN")
    if wv == "CLEAN":
        return f"CLEAN({len(rows)}/{len(rows)})"
    return f"{wv}(clean={clean_cnt}/{len(rows)})"


def main():
    all_rows = []
    by_file = {}
    for fname in JSON_FILES:
        path = BASE_DIR / fname
        rows = json.loads(path.read_text(encoding="utf-8"))
        errs = [r for r in rows if r.get("verdict") == "ERROR"]
        if errs:
            raise RuntimeError(f"{fname} contains {len(errs)} ERROR entries")
        by_file[fname] = rows
        all_rows.extend(rows)

    unmatched = 0
    for log_path in sorted(glob.glob(str(BASE_DIR / "logs_b2" / "*.log"))):
        for line in Path(log_path).read_text(encoding="utf-8", errors="replace").splitlines():
            if "R=" in line and not rb2.ANOM_RE.match(line):
                unmatched += 1
    if unmatched:
        raise RuntimeError(f"Found {unmatched} unmatched 'R=' lines in logs_b2")

    t1_corr = {(r["spec"], r["mode"]): r for r in by_file["results_b2_tier1_corr_256MB.json"]}
    t1_cont = {r["spec"]: r for r in by_file["results_b2_tier1_cont_1GB.json"]}

    t1p_corr: dict[str, list[dict]] = {}
    for r in by_file["results_b2_tier1p_corr_1GB.json"]:
        t1p_corr.setdefault(r["spec"], []).append(r)

    t1p_cont: dict[str, list[dict]] = {}
    for r in by_file["results_b2_tier1p_cont_4GB.json"]:
        t1p_cont.setdefault(r["spec"], []).append(r)

    ra_k1: dict[str, list[dict]] = {}
    for r in by_file["results_b2_ra_k1_1GB.json"]:
        ra_k1.setdefault(r["spec"], []).append(r)

    out_csv = BASE_DIR / "summary_b2_rmin.csv"
    fieldnames = [
        "family", "variant", "spec", "rounds",
        "cont_1GB", "corr_seq_256MB", "corr_addr_256MB", "corr_bitplane_256MB",
        "corr_k1_256MB", "corr_k1_bp_256MB",
        "tier1p_corr_1GB", "tier1p_cont_4GB_3seed", "status",
    ]
    out_rows = []
    for fam, var, spec, rnd, status in SPEC_META:
        is_ra = spec.startswith("RA_")
        row = {
            "family": fam,
            "variant": var,
            "spec": spec,
            "rounds": rnd,
            "cont_1GB": fmt_single(t1_cont.get(spec)),
            "corr_seq_256MB": fmt_single(t1_corr.get((spec, "corr_seq"))),
            "corr_addr_256MB": fmt_single(t1_corr.get((spec, "corr_addr"))),
            "corr_bitplane_256MB": fmt_single(t1_corr.get((spec, "corr_bitplane"))),
            "corr_k1_256MB": fmt_single(t1_corr.get((spec, "corr_k1"))),
            "corr_k1_bp_256MB": fmt_single(t1_corr.get((spec, "corr_k1_bp"))),
            "tier1p_corr_1GB": fmt_group(ra_k1.get(spec, []), include_mode=True) if is_ra else fmt_group(t1p_corr.get(spec, []), include_mode=True),
            "tier1p_cont_4GB_3seed": fmt_group(t1p_cont.get(spec, []), include_mode=False),
            "status": status,
        }
        out_rows.append(row)

    with out_csv.open("w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=fieldnames)
        w.writeheader()
        w.writerows(out_rows)

    print(f"AUDIT OK: {len(all_rows)} runs across {len(JSON_FILES)} JSON files, 0 ERROR, 0 unmatched R= lines")
    print(f"Wrote {out_csv} ({len(out_rows)} specs)\n")
    for r in out_rows:
        print(f"{r['spec']:15s} | {r['status']:15s} | cont={r['cont_1GB']:28s} | t1p_corr={r['tier1p_corr_1GB']:42s} | t1p_cont={r['tier1p_cont_4GB_3seed']}")


if __name__ == "__main__":
    main()
