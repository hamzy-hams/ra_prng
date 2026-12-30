#!/usr/bin/env python3
"""
run_stage_a.py
Orchestrates PractRand Tier-1/Tier-1+ screening for Stage A
(A1: li simplification, A2: N=4->3->2->1 state floor, A3: round ablation R1..R11).

Uses -tlmin 16KB -tlmax <MAX> -tlfail by default so rapid failures record exact
log2(bytes-to-FAIL) in [14, 32] in <1s, with MemAvailable guard and atomic JSON resume.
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
TOOL = BASE_DIR / "stage_a_tool"
LOGS_DIR = BASE_DIR / "logs"

LEN_RE = re.compile(
    r"length=\s*([0-9.]+)\s*(kilobytes?|megabytes?|gigabytes?|terabytes?)\s*\(2\^(\d+)\s*bytes\)"
)
ANOM_RE = re.compile(
    r"^\s*(\S+)\s+R=\s*([+-]?[0-9.]+)\s+p\s*=\s*([^\s]+)\s+"
    r"(FAIL.*|VERY SUSPICIOUS|SUSPICIOUS|mildly suspicious|unusual)",
    re.IGNORECASE,
)


TL_RE = re.compile(r"^(\d+)(KB|MB|GB|TB)$", re.IGNORECASE)


def tl_to_log2(tl: str) -> int | None:
    m = TL_RE.match(tl.strip())
    if not m:
        return None
    val = int(m.group(1))
    if val <= 0 or (val & (val - 1)) != 0:
        return None
    unit_pw = {"KB": 10, "MB": 20, "GB": 30, "TB": 40}[m.group(2).upper()]
    return unit_pw + (val.bit_length() - 1)


def default_rng_test() -> Path:
    p1 = Path("/home/zep/Documents/research/PractRand/RNG_test")
    if p1.exists():
        return p1
    return Path.home() / "Documents/research/PractRand/RNG_test"


def classify_flags(flags: list) -> str:
    sevs = [e["sev"].upper() for e in flags]
    if any("FAIL" in s for s in sevs):
        return "FAIL"
    if any("VERY SUSPICIOUS" in s for s in sevs):
        return "VERY_SUSPICIOUS"
    if any(s == "SUSPICIOUS" for s in sevs):
        return "SUSPICIOUS"
    if any("MILDLY" in s for s in sevs):
        return "MILDLY_SUSP"
    if any("UNUSUAL" in s for s in sevs):
        return "UNUSUAL"
    return "CLEAN"


def parse_practrand_log(text: str) -> dict:
    current_log2 = None
    current_label = None
    first_fail_log2 = None
    first_fail_label = None
    first_fail_test = None
    max_log2 = None
    max_label = None
    flags_at_max = []
    all_fails = []
    stage_flags = {}
    stage_labels = {}

    for line in text.splitlines():
        m = LEN_RE.search(line)
        if m:
            val, unit, pw = m.group(1), m.group(2).rstrip("s"), int(m.group(3))
            short_u = {"kilobyte": "KB", "megabyte": "MB", "gigabyte": "GB", "terabyte": "TB"}[unit]
            current_log2 = pw
            current_label = f"{val}{short_u}"
            max_log2 = pw
            max_label = current_label
            stage_flags[pw] = []
            stage_labels[pw] = current_label
            continue
        am = ANOM_RE.match(line)
        if am and current_log2 is not None:
            tname, rval, pval, sev = am.group(1), am.group(2), am.group(3), am.group(4).strip()
            entry = {
                "log2": current_log2,
                "len": current_label,
                "test": tname,
                "R": rval,
                "p": pval,
                "sev": sev,
            }
            stage_flags[current_log2].append(entry)
            if "FAIL" in sev.upper():
                all_fails.append(entry)
                if first_fail_log2 is None:
                    first_fail_log2 = current_log2
                    first_fail_label = current_label
                    first_fail_test = f"{tname} ({sev})"

    if max_log2 is not None:
        flags_at_max = stage_flags.get(max_log2, [])

    if first_fail_log2 is not None:
        verdict = "FAIL"
    elif max_log2 is not None:
        verdict = classify_flags(flags_at_max)
    else:
        verdict = "ERROR"

    milestones = {}
    for pw in sorted(stage_flags.keys()):
        fl = stage_flags[pw]
        if pw >= 26 or any("FAIL" in e["sev"].upper() or "SUSP" in e["sev"].upper() for e in fl):
            milestones[str(pw)] = {
                "label": stage_labels[pw],
                "verdict": classify_flags(fl),
                "flag_count": len(fl),
                "flags": fl,
            }

    return {
        "verdict": verdict,
        "max_log2": max_log2,
        "max_label": max_label,
        "first_fail_log2": first_fail_log2,
        "first_fail_label": first_fail_label,
        "first_fail_test": first_fail_test,
        "fail_count": len(all_fails),
        "flags_at_max": flags_at_max,
        "milestones": milestones,
    }


def read_mem_available_kb() -> int:
    try:
        with open("/proc/meminfo", "r", encoding="utf-8") as f:
            for line in f:
                if line.startswith("MemAvailable:"):
                    return int(line.split()[1])
    except OSError:
        return 10**9
    return 10**9


def wait_for_mem_floor(mem_floor_mb: int, gate_lock: threading.Lock):
    if mem_floor_mb <= 0:
        return
    floor_kb = mem_floor_mb * 1024
    with gate_lock:
        while True:
            avail_kb = read_mem_available_kb()
            if avail_kb >= floor_kb:
                return
            print(
                f"[mem-guard] MemAvailable={avail_kb // 1024} MiB < {mem_floor_mb} MiB; waiting 5s...",
                flush=True,
            )
            time.sleep(5.0)


def build_prefix(taskset: str | None, nice: int | None) -> list[str]:
    prefix: list[str] = []
    if taskset:
        prefix.extend(["taskset", "-c", taskset])
    if nice is not None:
        prefix.extend(["nice", "-n", str(nice)])
    return prefix


def run_one(
    mode: str,
    N: str,
    spec: str,
    tlmin: str,
    tlmax: str,
    seed: int,
    tag: str,
    rng_test: Path,
    multithreaded: bool,
    taskset: str | None,
    nice: int | None,
    mem_floor_mb: int,
    gate_lock: threading.Lock,
) -> dict:
    LOGS_DIR.mkdir(parents=True, exist_ok=True)
    seed_part = f"_s{seed:08x}" if seed != 42 else ""
    suffix = f"_{tag}" if tag else ""
    log_path = LOGS_DIR / f"{mode}_N{N}_{spec}_{tlmax}{seed_part}{suffix}.log"

    wait_for_mem_floor(mem_floor_mb, gate_lock)

    prefix = build_prefix(taskset, nice)
    gen_cmd = prefix + [str(TOOL), "stream", spec, str(N), mode, str(seed)]
    pr_cmd = prefix + [str(rng_test), "stdin32", "-tlmin", tlmin, "-tlmax", tlmax, "-tlfail"]
    if multithreaded:
        pr_cmd.append("-multithreaded")

    t0 = time.monotonic()
    gen = subprocess.Popen(gen_cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    pr = subprocess.Popen(pr_cmd, stdin=gen.stdout, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    assert gen.stdout is not None
    gen.stdout.close()

    out_bytes, _ = pr.communicate()
    if gen.poll() is None:
        gen.terminate()
        try:
            gen.wait(timeout=2)
        except subprocess.TimeoutExpired:
            gen.kill()
            gen.wait()
    gen_stderr = ""
    if gen.stderr is not None:
        try:
            gen_stderr = gen.stderr.read().decode("utf-8", errors="replace").strip()
        finally:
            gen.stderr.close()

    elapsed = time.monotonic() - t0
    text = out_bytes.decode("utf-8", errors="replace")
    log_path.write_text(text, encoding="utf-8")

    parsed = parse_practrand_log(text)
    expected_log2 = tl_to_log2(tlmax)
    if parsed["verdict"] != "FAIL":
        incomplete = (
            pr.returncode != 0
            or (expected_log2 is not None and parsed["max_log2"] != expected_log2)
            or bool(gen_stderr)
        )
        if incomplete:
            parsed["verdict"] = "ERROR"
            parsed["error_detail"] = {
                "pr_rc": pr.returncode,
                "gen_rc": gen.returncode,
                "gen_stderr": gen_stderr[:200],
                "reached_log2": parsed["max_log2"],
                "expected_log2": expected_log2,
            }
    parsed.update({
        "mode": mode,
        "N": str(N),
        "spec": spec,
        "tlmin": tlmin,
        "tlmax": tlmax,
        "tag": tag,
        "seed": seed,
        "elapsed_s": round(elapsed, 2),
        "log": str(log_path.relative_to(BASE_DIR)),
    })
    return parsed


def save_atomic(out_file: Path, results: list[dict]):
    tmp = out_file.with_suffix(out_file.suffix + ".tmp")
    tmp.write_text(json.dumps(results, indent=2), encoding="utf-8")
    tmp.replace(out_file)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--specs", nargs="+", required=True)
    ap.add_argument("--ns", nargs="+", required=True)
    ap.add_argument("--modes", nargs="+", default=["cont"])
    ap.add_argument("--seeds", nargs="+", default=["42"])
    ap.add_argument("--tlmin", default="16KB")
    ap.add_argument("--tlmax", default="1GB")
    ap.add_argument("--jobs", type=int, default=2)
    ap.add_argument("--multithreaded", action="store_true")
    ap.add_argument("--taskset", default=None)
    ap.add_argument("--nice", type=int, default=None)
    ap.add_argument("--mem-floor-mb", type=int, default=1500)
    ap.add_argument("--tag", default="")
    ap.add_argument("--resume", action="store_true")
    ap.add_argument("--out", required=True)
    ap.add_argument("--rng-test", default=str(default_rng_test()))
    args = ap.parse_args()

    rng_test = Path(args.rng_test)
    if not rng_test.exists():
        raise FileNotFoundError(f"RNG_test not found at {rng_test}")
    if not TOOL.exists():
        raise FileNotFoundError(f"stage_a_tool not found at {TOOL}")

    seeds = [int(s, 0) for s in args.seeds]
    out_file = Path(args.out)
    if not out_file.is_absolute():
        out_file = BASE_DIR / out_file

    results: list[dict] = []
    done_keys = set()
    if args.resume and out_file.exists():
        loaded = json.loads(out_file.read_text(encoding="utf-8"))
        for r in loaded:
            if r.get("verdict") != "ERROR":
                results.append(r)
                done_keys.add((
                    r["mode"], str(r["N"]), r["spec"], int(r["seed"]),
                    r.get("tlmin", ""), r["tlmax"], r.get("tag", ""),
                ))

    jobs = []
    for mode in args.modes:
        for N in args.ns:
            for spec in args.specs:
                for seed in seeds:
                    key = (mode, str(N), spec, seed, args.tlmin, args.tlmax, args.tag)
                    if key not in done_keys:
                        jobs.append((mode, str(N), spec, seed))

    print(
        f"Stage A campaign: {len(jobs)} pending ({len(done_keys)} resumed) | "
        f"tl={args.tlmin}..{args.tlmax} | jobs={args.jobs} | mt={args.multithreaded} | "
        f"taskset={args.taskset} | nice={args.nice} | mem_floor={args.mem_floor_mb}MB",
        flush=True,
    )

    gate_lock = threading.Lock()
    save_lock = threading.Lock()
    t_start = time.monotonic()

    with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as ex:
        futs = [
            ex.submit(
                run_one, mode, N, spec, args.tlmin, args.tlmax, seed,
                args.tag, rng_test, args.multithreaded, args.taskset, args.nice,
                args.mem_floor_mb, gate_lock
            )
            for (mode, N, spec, seed) in jobs
        ]
        for fut in concurrent.futures.as_completed(futs):
            r = fut.result()
            with save_lock:
                results.append(r)
                save_atomic(out_file, results)
            detail = (
                f"FAIL@{r['first_fail_label']} (2^{r['first_fail_log2']}) {r['first_fail_test']}"
                if r["verdict"] == "FAIL"
                else f"{r['verdict']}@{r['max_label']} (flags={len(r['flags_at_max'])})"
            )
            print(
                f"[{r['mode']:13s} N={r['N']:3s} {r['spec']:12s} s={r['seed']:x}] "
                f"{detail} ({r['elapsed_s']}s)",
                flush=True,
            )

    save_atomic(out_file, results)
    print(f"Done in {time.monotonic() - t_start:.1f}s -> {out_file}", flush=True)


if __name__ == "__main__":
    main()
