#!/usr/bin/env python3
"""Compile-time realtime check of the DSP code (src/dsp).

Reports memory allocation, locks, I/O, exceptions and first-use initialisation in code
that may run on the audio thread. It uses clang's function effect analysis: the check
copies src/ to a temporary folder, marks every `noexcept` function there as
[[clang::nonblocking]] (prepare() and constructors excepted) and compiles probe.cpp with
-Wfunction-effects. The sources in the repository are not changed.

Findings that are safe are listed with a reason in allowed.json. An entry matches by file
and a piece of the source line, so it survives line shifts.

Needs clang 20 or newer. Without one on the PATH: `pip install ziglang` (contains clang).
"""
import argparse
import importlib.util
import json
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
MIN_CLANG = 20
# The analysis does not depend on the platform; one fixed target gives the same result everywhere.
FLAGS = ["-target", "x86_64-linux-gnu", "-std=c++20", "-mavx2", "-mfma", "-fsyntax-only",
         "-Wfunction-effects", "-ferror-limit=0", "-fno-color-diagnostics"]

NOEXCEPT = re.compile(r"\bnoexcept\b(?!\s*\()")
LAMBDA = re.compile(r"\]\s*\([^()]*\)\s*(mutable\s*)?noexcept")
CONSTRUCTOR = re.compile(r"\s*(explicit\s+|constexpr\s+|inline\s+)*~?[A-Z]\w*\s*\(")
FINDING = re.compile(r"^(?P<path>.+?):(?P<line>\d+):\d+: warning: (?P<msg>.*) \[-Wfunction-effects\]$")
COMPILE_ERROR = re.compile(r"^.+?:\d+:\d+: (?:fatal )?error: (?!failed to rename)")
STATIC_NOTE = re.compile(r"^(?P<path>.+?):(?P<line>\d+):\d+: (?:warning|note): .*(?:must not have static local variables|has a static local variable)")


def find_compiler(requested):
    if requested:
        return [requested]
    clang = shutil.which("clang++")
    if clang:
        out = subprocess.run([clang, "--version"], capture_output=True, text=True).stdout
        m = re.search(r"clang version (\d+)", out)
        if m and int(m[1]) >= MIN_CLANG and "Apple" not in out:
            return [clang]
    if importlib.util.find_spec("ziglang"):
        return [sys.executable, "-m", "ziglang", "c++"]
    sys.exit(f"realtime_check: needs clang {MIN_CLANG} or newer. Install it, or run: "
             f"{sys.executable} -m pip install ziglang")


def annotate(text):
    lines = []
    for line in text.split("\n"):
        m = NOEXCEPT.search(line)
        if m and not LAMBDA.search(line) and not CONSTRUCTOR.match(line) and "= default" not in line:
            before = line[:m.start()]
            if "//" not in before and not re.search(r"\bprepare\s*\(", before):
                line = NOEXCEPT.sub("noexcept [[clang::nonblocking]]", line)
        lines.append(line)
    return "\n".join(lines)


def compile_probe(compiler, work):
    cmd = compiler + FLAGS + ["-include", str(work / "libm.h"), f"-I{work / 'src'}", f"-I{work / 'src' / 'dsp'}",
                              str(work / "probe.cpp")]
    run = subprocess.run(cmd, capture_output=True, text=True, encoding="utf-8", errors="replace")
    output = run.stderr.splitlines()
    # Not judged by the exit code: `zig c++` reports a missing object file after -fsyntax-only.
    if any(COMPILE_ERROR.match(line) for line in output):
        sys.exit("realtime_check: the probe does not compile:\n" + run.stderr[-6000:])
    return output


def drop_constexpr_statics(output):
    """clang also reports `static constexpr` locals, which need no initialisation at run time.
    Removes `static` from those lines of the copy; returns whether anything changed."""
    changed = False
    for m in filter(None, map(STATIC_NOTE.match, output)):
        path, idx = Path(m["path"]), int(m["line"]) - 1
        lines = path.read_text(encoding="utf-8").split("\n")
        fixed = re.sub(r"\bstatic\s+constexpr\b", "constexpr", lines[idx])
        if fixed != lines[idx]:
            lines[idx] = fixed
            path.write_text("\n".join(lines), encoding="utf-8", newline="\n")
            changed = True
    return changed


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--compiler", help="clang++ 20 or newer (default: from the PATH, else the ziglang package)")
    ap.add_argument("--source", type=Path, default=ROOT / "src", help="source folder to check (default: src)")
    args = ap.parse_args()
    compiler = find_compiler(args.compiler)
    allowed = json.loads((HERE / "allowed.json").read_text(encoding="utf-8"))["allowed"]

    with tempfile.TemporaryDirectory(prefix="realtime_check_") as tmp:
        work = Path(tmp).resolve()
        shutil.copytree(args.source, work / "src")
        for name in ("probe.cpp", "libm.h"):
            shutil.copy(HERE / name, work / name)
        for path in (work / "src" / "dsp").rglob("*.h"):
            path.write_text(annotate(path.read_text(encoding="utf-8")), encoding="utf-8", newline="\n")
        output = compile_probe(compiler, work)
        while drop_constexpr_statics(output):
            output = compile_probe(compiler, work)

        planted, findings, used = False, {}, set()
        for i, line in enumerate(output):
            m = FINDING.match(line)
            if not m:
                continue
            path = Path(m["path"])
            if path.name == "probe.cpp" and "push_back" in m["msg"]:
                planted = True
                continue
            rel = path.relative_to(work).as_posix() if path.is_relative_to(work) else str(path)
            source = path.read_text(encoding="utf-8").split("\n")[int(m["line"]) - 1].strip()
            hit = [k for k, a in enumerate(allowed) if a["file"] == rel and a["code"] in source]
            if hit:
                used.update(hit)
                continue
            notes = []
            for extra in output[i + 1:]:
                if ": warning: " in extra:
                    break
                if ": note: " in extra:
                    notes.append(extra.replace(str(work), "").lstrip("/\\"))
            findings[(rel, int(m["line"]), m["msg"])] = (source, notes)

    if not planted:
        sys.exit("realtime_check: the planted fault was not reported, so the analysis did not run:\n" + "\n".join(output[-20:]))
    for (rel, line, msg), (source, notes) in sorted(findings.items()):
        print(f"{rel}:{line}: {msg}\n    {source}")
        for note in notes:
            print(f"      {note}")
    for k, a in enumerate(allowed):
        if k not in used:
            print(f"note: unused entry in allowed.json: {a['file']}: {a['code']}")
    print(f"realtime_check: {len(findings)} finding(s), {len(used)} of {len(allowed)} allowed entries in use")
    return 1 if findings else 0


if __name__ == "__main__":
    sys.exit(main())
