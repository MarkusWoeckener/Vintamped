#!/usr/bin/env python3
"""Compare bench_cpu_models output against a stored baseline.

Gate: a steady scenario (amp preset or pedal+amp chain, at any sample rate)
fails when its runner-normalised mean block time exceeds the baseline by more
than --tolerance (default 25 %), and any scenario fails on non-finite output.
p99/max, the full-drive scenarios' blocks over the deadline and the event peaks (knob jumps, preset/pedal switches) are reported
against the block deadline and the baseline but not gated: on shared CI
runners they are dominated by scheduling noise. Without ASIO this says nothing
about live realtime safety; the Focusrite ASIO gate stays manual.
"""
import argparse
import json
import os
import sys
from pathlib import Path

EVENT_LABELS = {
    "gain_jump": "Gain",
    "tonestack_jump": "Tonestack",
    "master_jump": "Master",
    "sag_jump": "Sag",
    "preset_switch": "Preset",
    "pedal_switch": "Pedal",
}


def pct(value: float, deadline: float) -> str:
    return f"{100.0 * value / deadline:.0f}%"


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--baseline", type=Path, required=True)
    ap.add_argument("--current", type=Path, required=True)
    ap.add_argument("--tolerance", type=float, default=0.25)
    opts = ap.parse_args()

    cur = json.loads(opts.current.read_text(encoding="utf-8"))
    base = json.loads(opts.baseline.read_text(encoding="utf-8")) if opts.baseline.is_file() else None
    base_steady = (base or {}).get("steady", {})
    if base and not base_steady and "models" in base:
        # Pre-#10 baseline format: 48 kHz amp presets only, same measurement.
        base_steady = {f"48k/amp/{mid}": m for mid, m in base["models"].items()}
    base_events = (base or {}).get("events", {})
    cfg = cur["config"]

    # Oversampling per rate since the 96 kHz 2x change; older files carry one global factor.
    def os_factor(r):
        return r.get("oversampling", cfg.get("oversampling", 4))

    lines = [f"### CPU benchmark (block {cfg['block']}, oversampling on, offline, CI runner)", "",
             f"Calibration: {cur['calibration_ms']:.1f} ms. Deadlines: "
             + ", ".join(f"{tag} {r['deadline_us']:.0f} us ({os_factor(r)}x)" for tag, r in cfg["rates"].items())
             + ". Deadline figures are information only: no ASIO, shared runner. "
             f"Gate: normalised mean +{opts.tolerance * 100:.0f}% against the baseline.", ""]
    failures = []
    warnings = []

    for tag, rate in cfg["rates"].items():
        deadline = rate["deadline_us"]
        steady = {k: v for k, v in cur["steady"].items() if k.startswith(tag + "/")}
        lines += [f"#### Steady state, {tag} (deadline {deadline:.0f} us)", "",
                  "| Scenario | mean us | p99 us | max us | max/deadline | normalized | baseline | change | result |",
                  "|---|---|---|---|---|---|---|---|---|"]
        for sid, m in steady.items():
            b = base_steady.get(sid)
            bnorm = f"{b['normalized_mean']:.3f}" if b else "-"
            change = ""
            if not m.get("finite", True):
                verdict = "FAIL (non-finite output)"
                failures.append(sid)
            elif b is None:
                verdict = "no baseline"
            else:
                ratio = m["normalized_mean"] / b["normalized_mean"]
                change = f"{(ratio - 1) * 100:+.1f}%"
                if ratio > 1 + opts.tolerance:
                    verdict = f"FAIL (> +{opts.tolerance * 100:.0f}%)"
                    failures.append(sid)
                else:
                    verdict = "ok"
            if m["max_us"] > deadline:
                warnings.append(f"{sid}: max {m['max_us']:.0f} us > deadline {deadline:.0f} us")
            if m["kind"] == "amp":
                label = m["name"]
            elif m["kind"] == "hot":
                over = m.get("over_deadline")
                label = f"Full drive: {m['name']}" + (f" ({over} of {m.get('blocks', '?')} blocks over)" if over is not None else "")
            else:
                label = f"Chain: {m['name']}"
            lines.append(f"| {label} | {m['mean_us']:.1f} | {m['p99_us']:.1f} | {m['max_us']:.1f} | "
                         f"{pct(m['max_us'], deadline)} | {m['normalized_mean']:.3f} | {bnorm} | {change} | {verdict} |")
        chains = [(sid, m) for sid, m in steady.items() if m["kind"] == "chain"]
        if chains:
            sid, m = max(chains, key=lambda c: c[1]["p99_us"])
            lines += ["", f"Worst chain at {tag}: **{m['name']}**, mean {m['mean_us']:.0f} us "
                      f"({pct(m['mean_us'], deadline)}), p99 {m['p99_us']:.0f} us ({pct(m['p99_us'], deadline)}), "
                      f"max {m['max_us']:.0f} us ({pct(m['max_us'], deadline)}) of {deadline:.0f} us."]

        events = {k: v for k, v in cur.get("events", {}).items() if k.startswith(tag + "/")}
        if events:
            types = list(next(iter(events.values()))["max_us"].keys())
            lines += ["", f"#### Event peaks, {tag}: worst block within {cfg['event_window_s'] * 1000:.0f} ms "
                      f"after each event (deadline {deadline:.0f} us, not gated)", "",
                      "| Model | " + " | ".join(EVENT_LABELS.get(t, t) for t in types) + " | worst / deadline | margin us |",
                      "|---|" + "---|" * (len(types) + 2)]
            for sid, e in events.items():
                if not e.get("finite", True):
                    failures.append(sid)
                b = base_events.get(sid)
                cells = []
                for t in types:
                    v = e["max_us"][t]
                    cell = f"{v:.0f}"
                    if b and t in b.get("max_us", {}) and b["max_us"][t] > 0:
                        cell += f" ({(v / b['max_us'][t] - 1) * 100:+.0f}%)"
                    cells.append(cell)
                worst_t = max(types, key=lambda t: e["max_us"][t])
                worst = e["max_us"][worst_t]
                if worst > deadline:
                    warnings.append(f"{sid}: {worst_t} peak {worst:.0f} us > deadline {deadline:.0f} us")
                nf = " NON-FINITE" if not e.get("finite", True) else ""
                lines.append(f"| {e['name']}{nf} | " + " | ".join(cells)
                             + f" | {pct(worst, deadline)} ({EVENT_LABELS.get(worst_t, worst_t)}) | {deadline - worst:.0f} |")
            lines += ["", "Values in brackets: change against the baseline (information only)."]
        lines.append("")

    if base is None:
        lines += ["", f"No baseline at `{opts.baseline}`: results recorded only. "
                  "Copy `bench.json` from the job artifact or log there to enable the gate."]
    text = "\n".join(lines) + "\n"
    print(text)
    if os.environ.get("GITHUB_STEP_SUMMARY"):
        with open(os.environ["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as f:
            f.write(text)
    for w in warnings:
        print(f"::warning title=Over block deadline on CI runner::{w}")
    for sid in failures:
        print(f"::error title=CPU regression::{sid}")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
