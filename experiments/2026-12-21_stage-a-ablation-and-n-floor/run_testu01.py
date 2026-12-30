#!/usr/bin/env python3
"""
run_testu01.py
Orchestrates parallel TestU01 runs (smallcrush, f2_linear, crush, bigcrush)
for Stage A Tier-2 orthogonal validation, saving raw logs and atomic JSON summaries.

Standard L'Ecuyer & Simard classification:
  - FAIL:    p < 1e-10 or p > 1 - 1e-10 (including TestU01 'eps' / '1 - eps1')
  - SUSPECT: p in [1e-10, 1e-4) or (1 - 1e-4, 1 - 1e-10]
  - MILD:    p in [1e-4, 1e-3) or (1 - 1e-3, 1 - 1e-4]
  - PASS:    all p-values within [0.001, 0.999]
"""

import argparse
import concurrent.futures
import json
import re
import subprocess
import threading
import time
from pathlib import Path

BASE_DIR = Path(__file__).resolve().parent
TOOL = BASE_DIR / "stage_a_testu01"
TU_DIR = BASE_DIR / "testu01"
LOGS_DIR = TU_DIR / "logs"

SUMMARY_ROW_RE = re.compile(r"^\s*(\d+)\s+(.+?)\s{2,}(.+?)\s*$")
F2_PVAL_RE = re.compile(r"p-value of test\s*:\s*(.+?)\s*$")
F2_SEC_RE = re.compile(r"^---\s*(\[\d+/\d+\]\s+.+?)\s*---$")


def classify_pvalue(p_str: str) -> str:
    s = p_str.strip()
    if "eps" in s:
        return "FAIL"
    m_one = re.match(r"^1\s*-\s*([0-9.eE+-]+)$", s)
    if m_one:
        try:
            tail = float(m_one.group(1))
        except ValueError:
            return "MILD"
        if tail < 1e-10:
            return "FAIL"
        if tail < 1e-4:
            return "SUSPECT"
        if tail < 1e-3:
            return "MILD"
        return "PASS"
    try:
        p = float(s.split()[0])
    except ValueError:
        return "MILD"
    tail = min(p, 1.0 - p)
    if tail < 1e-10:
        return "FAIL"
    if tail < 1e-4:
        return "SUSPECT"
    if tail < 1e-3:
        return "MILD"
    return "PASS"


EXPECTED_STATS = {
    "smallcrush": 15,
    "crush": 144,
    "bigcrush": 160,
    "f2_linear": 6,
}


def parse_testu01_log(battery: str, text: str) -> dict:
    if battery == "f2_linear":
        section = "unknown"
        sec_idx: dict[str, int] = {}
        entries = []
        for line in text.splitlines():
            sm = F2_SEC_RE.match(line.strip())
            if sm:
                section = sm.group(1)
                sec_idx[section] = 0
                continue
            pm = F2_PVAL_RE.search(line)
            if pm:
                pstr = pm.group(1).strip()
                sev = classify_pvalue(pstr)
                idx = sec_idx.get(section, 0)
                sec_idx[section] = idx + 1
                if "scomp_LinearComp" in section:
                    sub = ("JumpNum", "JumpSize")[idx] if idx < 2 else f"stat#{idx}"
                    label = f"{section} ({sub})"
                else:
                    label = section if idx == 0 else f"{section} (stat#{idx})"
                entries.append({"test": label, "p": pstr, "sev": sev})
        if len(entries) != EXPECTED_STATS["f2_linear"]:
            return {
                "verdict": "ERROR",
                "total_stats": len(entries),
                "anomalies": [],
                "all_pvals": entries,
            }
        anoms = [e for e in entries if e["sev"] != "PASS"]
        sevs = {e["sev"] for e in anoms}
        if "FAIL" in sevs:
            verdict = "FAIL"
        elif "SUSPECT" in sevs:
            verdict = "SUSPECT"
        elif "MILD" in sevs:
            verdict = "MILD"
        else:
            verdict = "PASS"
        return {
            "verdict": verdict,
            "total_stats": len(entries),
            "anomalies": anoms,
            "all_pvals": entries,
        }

    # SmallCrush / Crush / BigCrush summary block
    in_summary = False
    passed_all = False
    total_stats = None
    anoms = []
    for line in text.splitlines():
        if "Summary results of" in line:
            in_summary = True
            continue
        if not in_summary:
            continue
        if "Number of statistics:" in line:
            try:
                total_stats = int(line.split(":")[1].strip())
            except ValueError:
                pass
            continue
        if "All tests were passed" in line:
            passed_all = True
            continue
        if line.strip().startswith("-----"):
            continue
        m = SUMMARY_ROW_RE.match(line)
        if m:
            idx, tname, pstr = m.group(1), m.group(2).strip(), m.group(3).strip()
            if pstr.lower() == "p-value":
                continue
            sev = classify_pvalue(pstr)
            anoms.append({"id": int(idx), "test": tname, "p": pstr, "sev": sev})

    expected = EXPECTED_STATS.get(battery)
    if not in_summary or (expected is not None and total_stats != expected) or (not passed_all and not anoms):
        return {"verdict": "ERROR", "total_stats": total_stats or 0, "anomalies": anoms}
    if passed_all and not anoms:
        verdict = "PASS"
    else:
        sevs = {e["sev"] for e in anoms}
        if "FAIL" in sevs:
            verdict = "FAIL"
        elif "SUSPECT" in sevs:
            verdict = "SUSPECT"
        elif "MILD" in sevs:
            verdict = "MILD"
        else:
            verdict = "PASS"
    return {
        "verdict": verdict,
        "total_stats": total_stats or 0,
        "anomalies": anoms,
    }


def save_atomic(out_file: Path, results: list[dict]):
    out_file.parent.mkdir(parents=True, exist_ok=True)
    tmp = out_file.with_suffix(out_file.suffix + ".tmp")
    tmp.write_text(json.dumps(results, indent=2), encoding="utf-8")
    tmp.replace(out_file)


def run_one(battery: str, spec: str, N: str, mode: str, bitorder: str, seed: int) -> dict:
    LOGS_DIR.mkdir(parents=True, exist_ok=True)
    seed_part = f"_s{seed:08x}" if seed != 42 else ""
    log_path = LOGS_DIR / f"{battery}_{spec}_N{N}_{mode}_{bitorder}{seed_part}.log"
    cmd = [str(TOOL), battery, spec, str(N), mode, bitorder, str(seed)]
    t0 = time.monotonic()
    proc = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    elapsed = time.monotonic() - t0
    log_path.write_text(proc.stdout, encoding="utf-8")
    parsed = parse_testu01_log(battery, proc.stdout)
    if proc.returncode != 0:
        parsed["verdict"] = "ERROR"
    parsed.update({
        "battery": battery,
        "spec": spec,
        "N": str(N),
        "mode": mode,
        "bitorder": bitorder,
        "seed": seed,
        "elapsed_s": round(elapsed, 2),
        "log": str(log_path.relative_to(BASE_DIR)),
    })
    return parsed


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--battery", required=True, choices=["smallcrush", "crush", "bigcrush", "f2_linear"])
    ap.add_argument("--specs", nargs="+", required=True)
    ap.add_argument("--ns", nargs="+", required=True)
    ap.add_argument("--modes", nargs="+", default=["cont"])
    ap.add_argument("--bitorders", nargs="+", default=["normal"])
    ap.add_argument("--seeds", nargs="+", default=["42"])
    ap.add_argument("--jobs", type=int, default=2)
    ap.add_argument("--resume", action="store_true")
    ap.add_argument("--out", required=True)
    args = ap.parse_args()

    seeds = [int(s, 0) for s in args.seeds]
    out_file = Path(args.out)
    if not out_file.is_absolute():
        out_file = TU_DIR / out_file

    results: list[dict] = []
    done_keys = set()
    if args.resume and out_file.exists():
        for r in json.loads(out_file.read_text(encoding="utf-8")):
            if r.get("verdict") != "ERROR":
                results.append(r)
                done_keys.add((r["battery"], r["spec"], str(r["N"]), r["mode"], r["bitorder"], int(r["seed"])))

    jobs = []
    for spec in args.specs:
        for N in args.ns:
            for mode in args.modes:
                for bo in args.bitorders:
                    for seed in seeds:
                        key = (args.battery, spec, str(N), mode, bo, seed)
                        if key not in done_keys:
                            jobs.append((args.battery, spec, str(N), mode, bo, seed))

    print(f"TestU01 [{args.battery}]: {len(jobs)} pending ({len(done_keys)} resumed) | jobs={args.jobs}", flush=True)
    save_lock = threading.Lock()
    t_start = time.monotonic()

    with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as ex:
        futs = [ex.submit(run_one, *j) for j in jobs]
        for fut in concurrent.futures.as_completed(futs):
            r = fut.result()
            with save_lock:
                results.append(r)
                save_atomic(out_file, results)
            anoms = r.get("anomalies", [])
            anom_str = ", ".join(f"{a['test']}={a['p']}({a['sev']})" for a in anoms[:3])
            if len(anoms) > 3:
                anom_str += f" (+{len(anoms)-3} more)"
            print(
                f"[{r['battery']:10s} {r['spec']:10s} N={r['N']:3s} {r['mode']:8s} {r['bitorder']:8s} s={r['seed']:x}] "
                f"{r['verdict']:7s} (stats={r['total_stats']}, anoms={len(anoms)}) {anom_str} ({r['elapsed_s']}s)",
                flush=True,
            )

    save_atomic(out_file, results)
    print(f"Done in {time.monotonic() - t_start:.1f}s -> {out_file}", flush=True)


if __name__ == "__main__":
    main()
