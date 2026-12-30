#!/usr/bin/env python3
"""
run_stage_c.py
Orchestrates PractRand Tier-1 & Tier-2 screening for Stage C
(C0..C4 x N in {4, 8, 16, 32, 64, 256}) across multi-cycle regimes
(cont, corr_seq, corr_addr, corr_bitplane) with optional multi-seed,
-multithreaded, taskset/nice pinning, RAM-floor guard, and incremental
JSON checkpointing + resume.

Usage:
  python3 run_stage_c.py --wave 1 --tlmax 1GB --workers 3
  python3 run_stage_c.py --modes cont --ns 4 256 --cands C0 C1 C2 C3 \
      --seeds 42 --tlmin 64MB --tlmax 64GB --workers 3 --multithreaded \
      --taskset 2-7 --nice 19 --mem-floor-mb 2200 --resume --out out.json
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
TOOL = BASE_DIR / "stage_c_tool"
LOGS_DIR = BASE_DIR / "logs"

CANDS = ["C4", "C3", "C2", "C1", "C0", "C5", "C6"]
CAND_ORDER = ["C0", "C1", "C2", "C3", "C4", "C5", "C6"]
CAND_LABELS = {
    "C0": "C0 (swap)",
    "C1": "C1 (ro-L)",
    "C2": "C2 (Weyl32)",
    "C3": "C3 (ring4)",
    "C4": "C4 (dead-L)",
    "C5": "C5 (Weyl128)",
    "C6": "C6 (Weyl256)",
}
N_LIST = [4, 8, 16, 32, 64, 256]

LEN_RE = re.compile(
    r"length=\s*([0-9.]+)\s*(kilobytes?|megabytes?|gigabytes?|terabytes?)\s*\(2\^(\d+)\s*bytes\)"
)
ANOM_RE = re.compile(
    r"^\s*(\S+)\s+R=\s*([+-]?[0-9.]+)\s+p\s*=\s*([^\s]+)\s+"
    r"(FAIL.*|VERY SUSPICIOUS|SUSPICIOUS|mildly suspicious|unusual)",
    re.IGNORECASE,
)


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
        if pw >= 28:
            fl = stage_flags[pw]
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
    prefix = []
    if taskset:
        prefix.extend(["taskset", "-c", taskset])
    if nice is not None:
        prefix.extend(["nice", "-n", str(nice)])
    return prefix


def run_one(
    mode: str,
    N: int,
    cand: str,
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
    log_path = LOGS_DIR / f"{mode}_N{N}_{cand}_{tlmax}{seed_part}{suffix}.log"

    wait_for_mem_floor(mem_floor_mb, gate_lock)

    prefix = build_prefix(taskset, nice)
    gen_cmd = prefix + [str(TOOL), "stream", cand, str(N), mode, str(seed)]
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

    elapsed = time.monotonic() - t0
    text = out_bytes.decode("utf-8", errors="replace")
    log_path.write_text(text, encoding="utf-8")

    parsed = parse_practrand_log(text)
    parsed.update({
        "mode": mode,
        "N": N,
        "cand": cand,
        "tlmax": tlmax,
        "seed": seed,
        "elapsed_s": round(elapsed, 2),
        "log": str(log_path.relative_to(BASE_DIR)),
    })
    return parsed


def build_jobs(
    wave: int,
    tlmax: str,
    modes_override=None,
    n_override=None,
    cands_override=None,
    seeds_override=None,
):
    cands = cands_override if cands_override else CANDS
    ns = n_override if n_override else N_LIST
    seeds = [int(s, 0) for s in seeds_override] if seeds_override else [42]
    if modes_override:
        modes = modes_override
    elif wave == 1:
        modes = ["cont", "corr_seq"]
    elif wave == 2:
        modes = ["corr_addr", "corr_bitplane"]
    else:
        raise ValueError(f"Unknown wave: {wave}")

    jobs = []
    for mode in modes:
        for seed in seeds:
            for N in ns:
                for cand in cands:
                    jobs.append((mode, N, cand, tlmax, seed))
    return jobs


def sort_results(results: list[dict]):
    results.sort(
        key=lambda r: (
            r["mode"],
            r.get("seed", 42),
            -r["N"],
            CAND_ORDER.index(r["cand"]) if r["cand"] in CAND_ORDER else 99,
        )
    )


def save_atomic(out_file: Path, results: list[dict]):
    sort_results(results)
    tmp_file = out_file.with_suffix(out_file.suffix + ".tmp")
    tmp_file.write_text(json.dumps(results, indent=2), encoding="utf-8")
    tmp_file.replace(out_file)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--wave", type=int, default=1)
    ap.add_argument("--tlmin", default="64KB")
    ap.add_argument("--tlmax", default="1GB")
    ap.add_argument("--workers", type=int, default=3)
    ap.add_argument("--modes", nargs="*", default=None)
    ap.add_argument("--ns", nargs="*", type=int, default=None)
    ap.add_argument("--cands", nargs="*", default=None)
    ap.add_argument("--seeds", nargs="*", default=None)
    ap.add_argument("--rng-test", default=None)
    ap.add_argument("--multithreaded", action="store_true")
    ap.add_argument("--taskset", default=None)
    ap.add_argument("--nice", type=int, default=None)
    ap.add_argument("--mem-floor-mb", type=int, default=0)
    ap.add_argument("--resume", action="store_true")
    ap.add_argument("--out", default=None)
    ap.add_argument("--tag", default="")
    args = ap.parse_args()

    rng_test = Path(args.rng_test) if args.rng_test else default_rng_test()
    if not rng_test.exists():
        raise FileNotFoundError(f"RNG_test not found at {rng_test}")

    out_file = Path(args.out) if args.out else (BASE_DIR / f"results_wave{args.wave}.json")
    all_jobs = build_jobs(args.wave, args.tlmax, args.modes, args.ns, args.cands, args.seeds)

    results = []
    done_keys = set()
    if args.resume and out_file.exists():
        try:
            existing = json.loads(out_file.read_text(encoding="utf-8"))
            for r in existing:
                if r.get("verdict") != "ERROR":
                    k = (r["mode"], r["N"], r["cand"], r["tlmax"], r.get("seed", 42))
                    done_keys.add(k)
                    results.append(r)
        except (OSError, json.JSONDecodeError):
            results = []
            done_keys = set()

    pending_jobs = [j for j in all_jobs if j not in done_keys]
    total_jobs = len(all_jobs)
    done = len(done_keys)
    print(
        f"Stage C PractRand runner: {total_jobs} jobs ({len(pending_jobs)} pending, {done} resumed), "
        f"tlmin={args.tlmin}, tlmax={args.tlmax}, workers={args.workers}, "
        f"mt={args.multithreaded}, taskset={args.taskset}, nice={args.nice}, "
        f"mem_floor_mb={args.mem_floor_mb}",
        flush=True,
    )
    t_start = time.monotonic()
    gate_lock = threading.Lock()
    save_lock = threading.Lock()

    if pending_jobs:
        with concurrent.futures.ThreadPoolExecutor(max_workers=args.workers) as ex:
            fut_map = {
                ex.submit(
                    run_one,
                    m, n, c, args.tlmin, t, s, args.tag,
                    rng_test, args.multithreaded, args.taskset, args.nice,
                    args.mem_floor_mb, gate_lock,
                ): (m, n, c, t, s)
                for (m, n, c, t, s) in pending_jobs
            }
            for fut in concurrent.futures.as_completed(fut_map):
                res = fut.result()
                with save_lock:
                    results.append(res)
                    done += 1
                    save_atomic(out_file, results)
                if res["verdict"] == "FAIL":
                    status = f"FAIL @ {res['first_fail_label']} (2^{res['first_fail_log2']}) [{res['first_fail_test']}]"
                else:
                    nf = len(res["flags_at_max"])
                    status = f"{res['verdict']} @ {res['max_label']} (2^{res['max_log2']}, flags={nf})"
                seed_str = f" s=0x{res['seed']:08x}" if res["seed"] != 42 else ""
                print(
                    f"[{done:02d}/{total_jobs:02d}] {res['mode']:13s} N={res['N']:3d} {res['cand']}{seed_str} "
                    f"-> {status} ({res['elapsed_s']:.1f}s)",
                    flush=True,
                )
    else:
        save_atomic(out_file, results)

    total_s = time.monotonic() - t_start
    print(f"\nDone {len(results)} jobs in {total_s:.1f}s -> {out_file.name}", flush=True)

    # Print compact matrix per (mode, seed)
    pairs = sorted(set((r["mode"], r.get("seed", 42)) for r in results))
    present_cands = [c for c in CAND_ORDER if any(r["cand"] == c for r in results)]
    for mode, seed in pairs:
        s_lbl = f"seed={seed}" if seed == 42 else f"seed=0x{seed:08x}"
        print(f"\n=== Matrix: {mode} ({s_lbl}, tlmax={args.tlmax}) ===")
        hdr = [f"{'N':>4s}"] + [f"{CAND_LABELS.get(c, c):>14s}" for c in present_cands]
        line = " | ".join(hdr)
        print(line)
        print("-" * len(line))
        by_key = {
            (r["N"], r["cand"]): r
            for r in results
            if r["mode"] == mode and r.get("seed", 42) == seed
        }
        for N in [256, 64, 32, 16, 8, 4]:
            if not any((N, c) in by_key for c in present_cands):
                continue
            row = [f"{N:4d}"]
            for c in present_cands:
                r = by_key.get((N, c))
                if r is None:
                    row.append(f"{'-':>14s}")
                elif r["verdict"] == "FAIL":
                    row.append(f"{'FAIL 2^' + str(r['first_fail_log2']):>14s}")
                else:
                    tag_v = "OK" if r["verdict"] == "CLEAN" else r["verdict"][:5]
                    row.append(f"{tag_v + ' >2^' + str(r['max_log2']):>14s}")
            print(" | ".join(row))


if __name__ == "__main__":
    main()
