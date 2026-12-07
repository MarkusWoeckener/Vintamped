#!/usr/bin/env python3
"""Compare bench_cpu_models output against a stored baseline.

Gate: a model fails when its runner-normalised mean block time exceeds the
baseline by more than --tolerance (default 25 %). p99/max are reported only:
on shared CI runners they are dominated by scheduling noise. Without ASIO this
says nothing about live realtime safety; the Focusrite ASIO gate stays manual.
"""
import argparse
import json
import os
import sys
from pathlib import Path


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--baseline", type=Path, required=True)
    ap.add_argument("--current", type=Path, required=True)
    ap.add_argument("--tolerance", type=float, default=0.25)
    opts = ap.parse_args()

    cur = json.loads(opts.current.read_text(encoding="utf-8"))
    base = json.loads(opts.baseline.read_text(encoding="utf-8")) if opts.baseline.is_file() else None
    deadline = cur["config"]["deadline_us"]

    lines = ["### CPU per model (48 kHz / 128 / 4x, offline, CI runner)", "",
             f"Calibration: {cur['calibration_ms']:.1f} ms. Deadline reference {deadline:.0f} us "
             "(information only: no ASIO, shared runner).", "",
             "| Model | mean us | p99 us | max us | normalized | baseline | change | result |",
             "|---|---|---|---|---|---|---|---|"]
    regressions = []
    for mid, m in cur["models"].items():
        b = base["models"].get(mid) if base else None
        if not m.get("finite", True):
            verdict = "FAIL (non-finite output)"
            regressions.append(mid)
            change = ""
            bnorm = f"{b['normalized_mean']:.3f}" if b else "-"
        elif b is None:
            verdict, change, bnorm = "no baseline", "", "-"
        else:
            ratio = m["normalized_mean"] / b["normalized_mean"]
            change = f"{(ratio - 1) * 100:+.1f}%"
            bnorm = f"{b['normalized_mean']:.3f}"
            if ratio > 1 + opts.tolerance:
                verdict = f"FAIL (> +{opts.tolerance * 100:.0f}%)"
                regressions.append(mid)
            else:
                verdict = "ok"
        lines.append(f"| {m['name']} | {m['mean_us']:.1f} | {m['p99_us']:.1f} | {m['max_us']:.1f} | "
                     f"{m['normalized_mean']:.3f} | {bnorm} | {change} | {verdict} |")
    if base is None:
        lines += ["", f"No baseline at `{opts.baseline}`: results recorded only. "
                  "Copy `bench.json` from the job artifact there to enable the gate."]
    text = "\n".join(lines) + "\n"
    print(text)
    if os.environ.get("GITHUB_STEP_SUMMARY"):
        with open(os.environ["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as f:
            f.write(text)
    for mid in regressions:
        print(f"::error title=CPU regression::{mid}")
    return 1 if regressions else 0


if __name__ == "__main__":
    sys.exit(main())
