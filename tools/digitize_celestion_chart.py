"""Convert a traced Celestion 8-ohm frequency-response chart into a CSV.

Input: <dir>/chart-trace.csv (pixel_x,pixel_y) and <dir>/source.json (axis
calibration). The trace is the mean y of all clearly red pixels per image
column (red - max(green, blue) > 60), followed continuously from the left edge
(jump limit 14 px) so legend text and axis labels are ignored. It was taken in
the browser from the unmodified manufacturer JPEG named in source.json.

Output: <dir>/<csv_name> on the same 121-point logarithmic 20 Hz - 20 kHz grid
that Jensen publishes (docs/reference-data/bassman-cabinet), linear in
log-frequency between pixel columns. Points left of the first traced column
hold the first traced value (the first <0.6 % of a decade).

Usage: python tools/digitize_celestion_chart.py docs/reference-data/v30-cabinet
"""
import csv
import json
import math
import sys
from pathlib import Path

root = Path(__file__).resolve().parents[1]
folder = Path(sys.argv[1])
meta = json.loads((folder / "source.json").read_text())
cal = meta["axis_calibration"]
(x0, f0), (x1, f1) = cal["x_pixel_hz"]
(y0, d0), (y1, d1) = cal["y_pixel_db"]

trace = [(float(r["pixel_x"]), float(r["pixel_y"])) for r in csv.DictReader((folder / "chart-trace.csv").open())]
points = [(math.log10(f0) + (x - x0) / (x1 - x0) * math.log10(f1 / f0), d0 + (y - y0) / (y1 - y0) * (d1 - d0)) for x, y in trace]

grid = [float(r["frequency_hz"]) for r in csv.DictReader((root / "docs/reference-data/bassman-cabinet/jensen-p10q-8ohm-response.csv").open())]


def at(logf):
    if logf <= points[0][0]:
        return points[0][1]
    if logf >= points[-1][0]:
        return points[-1][1]
    for (a, va), (b, vb) in zip(points, points[1:]):
        if a <= logf <= b:
            return va + (logf - a) / (b - a) * (vb - va)
    raise ValueError(logf)


out = folder / meta["csv_name"]
with out.open("w", newline="") as f:
    f.write("frequency_hz,spl_db\n")
    for fr in grid:
        f.write(f"{fr:.10g},{at(math.log10(fr)):.4f}\n")
print(out, len(grid), "points from", len(trace), "traced columns")
