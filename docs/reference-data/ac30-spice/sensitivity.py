#!/usr/bin/env python3
"""Sensitivity of the AC30 output section to its two non-sourced constants (issue #44).

For each variant a copy of src/ is made with one constexpr changed, sens_model.cpp is
built against it, and the output (192 kHz, 110 Hz sine through R9, real supply) is
compared with the unchanged model over the last 0.5 s of 1 s.

  EL84Mullard::kGridK         x0.25 and x4 (control-grid current law)
  PowerampEL84::kPrimaryCaa   50 / 100 / 400 / 800 pF (a-a shunt, 200 pF in the model)
  PowerampEL84::kPrimaryRcore 25k / 100k (a-a core loss, 50k in the model)

Run from the repository root: python3 docs/reference-data/ac30-spice/sensitivity.py
Needs g++ (C++20) and numpy.
"""
import os, shutil, subprocess, sys, tempfile
import numpy as np

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
HERE = os.path.dirname(os.path.abspath(__file__))
FS = 192000
DRIVES = [3, 10, 40, 100]

VARIANTS = {
    "ref": None,
    "gridK x0.25": ("EL84Mullard.h", "kGridK = 1.0e-3;", "kGridK = 0.25e-3;"),
    "gridK x4": ("EL84Mullard.h", "kGridK = 1.0e-3;", "kGridK = 4.0e-3;"),
    "Caa 50 pF": ("PowerampEL84.h", "kPrimaryCaa = 200.0e-12;", "kPrimaryCaa = 50.0e-12;"),
    "Caa 100 pF": ("PowerampEL84.h", "kPrimaryCaa = 200.0e-12;", "kPrimaryCaa = 100.0e-12;"),
    "Caa 400 pF": ("PowerampEL84.h", "kPrimaryCaa = 200.0e-12;", "kPrimaryCaa = 400.0e-12;"),
    "Caa 800 pF": ("PowerampEL84.h", "kPrimaryCaa = 200.0e-12;", "kPrimaryCaa = 800.0e-12;"),
    "Rcore 25k": ("PowerampEL84.h", "kPrimaryRcore = 50.0e3;", "kPrimaryRcore = 25.0e3;"),
    "Rcore 100k": ("PowerampEL84.h", "kPrimaryRcore = 50.0e3;", "kPrimaryRcore = 100.0e3;"),
}


def build(tmp, name, change):
    d = os.path.join(tmp, name.replace(" ", "_"))
    shutil.copytree(os.path.join(ROOT, "src"), os.path.join(d, "src"))
    if change:
        f = os.path.join(d, "src", "dsp", "circuits", "poweramps", change[0])
        s = open(f).read()
        assert s.count(change[1]) == 1, (name, change)
        open(f, "w").write(s.replace(change[1], change[2]))
    exe = os.path.join(d, "sens")
    subprocess.check_call(["g++", "-std=c++20", "-O2", "-I" + os.path.join(d, "src"), "-o", exe,
                           os.path.join(HERE, "sens_model.cpp")])
    return exe


def main():
    tmp = tempfile.mkdtemp()
    exes = {n: build(tmp, n, c) for n, c in VARIANTS.items()}
    out = {}
    for n, exe in exes.items():
        for a in DRIVES:
            f = os.path.join(tmp, f"{n.replace(' ', '_')}_{a}.bin")
            subprocess.check_call([exe, str(a), f, str(FS)])
            out[(n, a)] = np.fromfile(f).reshape(-1, 2)[FS // 2:]
    print("| Variant | Drive | Null vs model | Peak (model) | EL84 cathode mean (model) |")
    print("|---|---|---|---|---|")
    for n in VARIANTS:
        if n == "ref":
            continue
        for a in DRIVES:
            r, x = out[("ref", a)], out[(n, a)]
            d = x[:, 0] - r[:, 0]
            null = 20 * np.log10(np.sqrt((d ** 2).mean()) / np.sqrt((r[:, 0] ** 2).mean()))
            print(f"| {n} | {a} V | {null:.1f} dB | {abs(x[:, 0]).max():.2f} V ({abs(r[:, 0]).max():.2f}) "
                  f"| {x[:, 1].mean():.2f} V ({r[:, 1].mean():.2f}) |")
    shutil.rmtree(tmp)


if __name__ == "__main__":
    sys.exit(main())
