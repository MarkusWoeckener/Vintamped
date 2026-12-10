"""Embed digitized numerical manufacturer data (not a measured cabinet IR)."""
from pathlib import Path
import csv
root=Path(__file__).resolve().parents[1]
with (root/'docs/reference-data/celestion-blue-response.csv').open() as f:
 rows=list(csv.reader(f))[1:]
(root/'src/dsp/convolver/OpenBackAlnicoCabinetData.h').write_text('// Generated from celestion-blue-response.csv. Source/limits: bluesbreaker-source-audit.md.\n#pragma once\n#include <array>\nnamespace dsp::convolver {\ninline constexpr std::array<std::array<double,2>,61> openBackAlnicoResponse = {{\n'+''.join('    {'+a+','+b+'},\n'for a,b in rows)+'}};\n}\n')
