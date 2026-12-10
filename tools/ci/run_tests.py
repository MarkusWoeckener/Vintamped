#!/usr/bin/env python3
"""Run a CI test suite from tools/ci/test_suites.json.

Each test executable is run from the repository root. An entry with "command"
runs that command (e.g. a Python check) instead of a built executable. A test passes when it
exits with code 0. Tests listed under "known_red" may fail without failing the
run; every other failure, crash or timeout fails it. A known-red test that
passes is reported so it can be removed from the list.

Known-red entries only cover the exit codes of their recorded baseline
failure (default 1); a crash, timeout or missing executable still fails.

The tests' own accuracy gates are never changed here.
"""
import argparse
import json
import os
import re
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def find_exe(build_dir: Path, name: str) -> Path:
    for cand in (build_dir / name, build_dir / f"{name}.exe"):
        if cand.is_file():
            return cand
    raise FileNotFoundError(f"{name} not found in {build_dir}")


def expand(args, ctx):
    return [a.format(**ctx) for a in args]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--suite", required=True)
    ap.add_argument("--build-dir", required=True, type=Path)
    ap.add_argument("--log-dir", default=ROOT / "ci-logs", type=Path)
    ap.add_argument("--timeout", default=900, type=int, help="seconds per test")
    opts = ap.parse_args()

    manifest = json.loads((ROOT / "tools/ci/test_suites.json").read_text(encoding="utf-8"))
    tests = manifest["suites"][opts.suite]
    known_red = manifest.get("known_red", {})
    opts.log_dir.mkdir(parents=True, exist_ok=True)

    rows = []
    unexpected = []
    for t in tests:
        name = t["name"]
        outdir = opts.log_dir / f"{name}-out"
        outdir.mkdir(exist_ok=True)
        ctx = {"outdir": str(outdir), "python": sys.executable}
        log_path = opts.log_dir / f"{name}.log"
        start = time.perf_counter()
        status = "pass"
        rc = None
        try:
            if "command" in t:  # a script instead of a built executable
                cmd = expand(t["command"], ctx)
            else:
                cmd = [str(find_exe(opts.build_dir, name))] + expand(t.get("args", []), ctx)
            with open(log_path, "w", encoding="utf-8", errors="replace") as log:
                rc = subprocess.run(cmd, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT,
                                    timeout=opts.timeout).returncode
                if rc == 0 and "post" in t:
                    log.write("\n--- post check ---\n")
                    log.flush()
                    rc = subprocess.run(expand(t["post"], ctx), cwd=ROOT, stdout=log,
                                        stderr=subprocess.STDOUT, timeout=opts.timeout).returncode
            if rc != 0:
                status = f"fail (exit {rc})"
        except subprocess.TimeoutExpired:
            rc = None
            status = f"fail (timeout {opts.timeout}s)"
        except FileNotFoundError as e:
            rc = None
            status = f"fail ({e})"
        secs = time.perf_counter() - start

        failed = status != "pass"
        entry = known_red.get(name)
        if failed and entry is not None and (
                rc not in entry.get("exit_codes", [1]) or
                ("log_match" in entry and not re.search(
                    entry["log_match"],
                    log_path.read_text(encoding="utf-8", errors="replace")))):
            status += " (not the recorded baseline failure)"
            entry = None
        if failed and entry is not None:
            verdict = "known red"
        elif failed:
            verdict = "FAIL"
            unexpected.append(name)
        elif name in known_red:
            verdict = "pass (was known red: remove from list)"
        else:
            verdict = "pass"
        rows.append((name, verdict, status, secs))
        print(f"{verdict:>10}  {name:<32} {secs:7.1f}s  {status}", flush=True)
        if verdict == "FAIL":
            print(f"::error title={name}::{status}, see {log_path.name}")
            tail = log_path.read_text(encoding="utf-8", errors="replace").splitlines()[-40:]
            print("::group::" + name + " (last 40 lines)")
            print("\n".join(tail))
            print("::endgroup::")

    summary = [f"### Suite `{opts.suite}`", "", "| Test | Result | Detail | Time |",
               "|---|---|---|---|"]
    for name, verdict, status, secs in rows:
        reason = f" ({known_red[name]['reason']})" if verdict == "known red" else ""
        summary.append(f"| `{name}` | {verdict} | {status}{reason} | {secs:.1f}s |")
    summary.append("")
    summary.append(f"Unexpected failures: {len(unexpected)}" +
                   (f" ({', '.join(unexpected)})" if unexpected else ""))
    text = "\n".join(summary) + "\n"
    if os.environ.get("GITHUB_STEP_SUMMARY"):
        with open(os.environ["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as f:
            f.write(text)
    else:
        print(text)
    return 1 if unexpected else 0


if __name__ == "__main__":
    sys.exit(main())
