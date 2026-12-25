#!/usr/bin/env python3
"""Fail when a trademark model or manufacturer name appears in an identifier,
a key-like string or a file name under src/, tests/, tools/, cmake/ or CMakeLists.txt
(issue #80), or where the public documentation would use it as the name of one of
our own models (issue #81).

Comments and prose strings (strings with spaces) may name the originals as source
citations, e.g. "Fender 5F6-A schematic"; the plugin's own visible texts are covered
by testNeutralNamesKeepSavedState. Allowed on purpose:
  * the historical parameter IDs below (saved projects must keep loading),
  * paths into docs/reference-data (source data keeps its folder names),
  * URLs,
  * lines marked "trademark-check: allow".

Documentation (README.md, CONTEXT.md, AGENTS.md, THIRD_PARTY_NOTICES.md, docs/):
  * file names must not carry a mark,
  * Markdown headings must not name an amp or pedal mark, except inside a source
    citation of the form "(after the ...)", e.g. "## Green OD 9 (after the TS9 schematic)";
    part makers (tubes, transformers, speakers) may be cited,
  * no local machine paths (drive letters other than C:, or C:/Users).
Body text may name the originals as sources ("after the Fender AB763 schematic").
docs/reference-data/ holds source data about the originals and keeps its historical
folder and file names; it is not checked.

Usage: python tools/check_trademarks.py   (exit 0 = clean, 1 = findings)
"""
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools' / 'trademarks'))
from tm_lexer import lex, lang_of, classify, URL_RE  # noqa: E402

MARKS = [
    'fender', 'bassman', 'deluxe', 'marshall', 'jcm', 'jtm', 'bluesbreaker', 'plexi', 'vox', 'ac30',
    'topboost', 'top_boost', 'ibanez', 'tubescreamer', 'tube_screamer', 'screamer', 'ts9', 'ts808', 'boss',
    'sd1', 'superoverdrive', 'dallas', 'arbiter', 'fuzzface', 'fuzz_face', 'rangemaster', 'celestion',
    'greenback', 'vintage30', 'jensen', 'accutronics', 'tungsol', 'tung_sol', 'mullard', 'hammond',
    'ge12a', 'princeton', 'twinreverb', 'twin_reverb', 'hiwatt', 'mesaboogie', 'klon', 'ampeg', 'guitarrig', 'guitar_rig', 'champ', 'mxr', 'dunlop', 'proco', 'centaur', 'ds1',
    'tonebender', 'tone_bender', 'solasound', 'sola_sound', 'muff', 'electroharmonix', 'electro_harmonix', 'ehx',
    'sidekick', 'drivemaster', 'drive_master', 'guvnor', 'phase90', 'phase_90',
    '(?<![a-z])ce_?2(?![0-9a-z])', '(?<![a-z])dm_?2(?![0-9a-z])', 'dyna[ _]?comp',
    'uni[ _]?vibe', 'univox', 'shin[ _]?ei',
]
MARK_RE = re.compile('|'.join(MARKS), re.I)
# Parameter IDs from before the rename. They are stored in hosts' projects and
# must never change; they are historical keys, not names shown to the user.
HISTORICAL_PARAMETER_IDS = {'bassman_power', 'bassman_standby_play', 'bassman_ground', 'jcm800_model', 'pedal_ts9_mod'}
# Words that only look like marks.
NOT_MARKS = re.compile(r'klong|predicts9|(?<![a-z])boss(?:ed|ing)', re.I)
DATA_PATH = re.compile(r'reference-data|-cabinet/|\.(csv|tbl|cir)["\']?$')
ALLOW = 'trademark-check: allow'
SCOPE = ('src/', 'tests/', 'tools/', 'cmake/', 'CMakeLists.txt')
EXCLUDE = ('tools/trademarks/', 'tools/check_trademarks.py')


def hits(token: str) -> bool:
    if token in HISTORICAL_PARAMETER_IDS:
        return False
    return MARK_RE.search(NOT_MARKS.sub('', token)) is not None


def check_file(rel: str, findings: list) -> None:
    for part in rel.split('/'):
        if hits(part.replace('-', '_').replace('.', '_')):
            findings.append(f'{rel}: file name carries a trademark ({part})')
            break
    try:
        text = (ROOT / rel).read_text(encoding='utf-8')
    except (UnicodeDecodeError, FileNotFoundError):
        return
    lang = lang_of(rel)
    if lang == 'prose':
        return
    lines = text.splitlines()
    pos = 0
    for kind, seg in lex(text, lang):
        ctx = classify(kind, seg)
        start = pos
        pos += len(seg)
        if ctx not in ('code', 'key'):
            continue
        if ctx == 'key' and (DATA_PATH.search(seg) or URL_RE.search(seg)):
            continue
        for m in re.finditer(r'[A-Za-z0-9_]+', seg):
            if not hits(m.group(0)):
                continue
            line_no = text.count('\n', 0, start + m.start()) + 1
            if ALLOW in lines[line_no - 1]:
                continue
            findings.append(f'{rel}:{line_no}: {m.group(0)}')


DOC_SCOPE = ('README.md', 'CONTEXT.md', 'AGENTS.md', 'THIRD_PARTY_NOTICES.md', 'docs/')
REFERENCE_DATA = 'docs/reference-data/'
# Marks of the amps and pedals our models are modelled on. Part makers (tubes,
# transformers, speakers) may appear in doc headings as part citations.
MODEL_MARKS = [
    'fender', 'bassman', 'deluxe', 'marshall', 'jcm', 'jtm', 'bluesbreaker', 'plexi', 'vox', 'ac30',
    'topboost', 'ibanez', 'tubescreamer', 'screamer', 'ts9', 'ts808', 'boss', 'sd1', 'superoverdrive',
    'dallas', 'arbiter', 'fuzzface', 'rangemaster', 'hiwatt', 'mesaboogie', 'klon', 'ampeg', 'guitarrig', 'champ',
    'sidekick', 'drivemaster', 'guvnor', 'phase90', '(?<![a-z])ce2(?![0-9])', '(?<![a-z])dm2(?![0-9])', 'dyna[ _-]?comp',
]
MODEL_MARK_RE = re.compile('|'.join(MODEL_MARKS), re.I)
HEADING = re.compile(r'^\s{0,3}#{1,6}\s')
CITATION = re.compile(r'\(after [^)]*\)', re.I)
LOCAL_PATH = re.compile(r'(?<![A-Za-z])(?:[D-Zd-z]:[\\/]|[Cc]:[\\/]Users\b)')


def doc_hits(text: str) -> list:
    squashed = re.sub(r'[^A-Za-z0-9]', '', NOT_MARKS.sub('', text))
    return sorted({m.group(0) for m in MODEL_MARK_RE.finditer(squashed)})


def check_doc(rel: str, findings: list) -> None:
    if rel.startswith(REFERENCE_DATA):
        return  # source data about the originals, named after its sources
    for part in rel.split('/'):
        if hits(part.replace('-', '_').replace('.', '_')):
            findings.append(f'{rel}: file name carries a trademark ({part})')
            break
    if not rel.endswith('.md'):
        return
    try:
        lines = (ROOT / rel).read_text(encoding='utf-8').splitlines()
    except (UnicodeDecodeError, FileNotFoundError):
        return
    in_code = False
    for no, line in enumerate(lines, 1):
        if line.lstrip().startswith('```'):
            in_code = not in_code
            continue
        if ALLOW in line:
            continue
        if LOCAL_PATH.search(line):
            findings.append(f'{rel}:{no}: local machine path')
        if in_code or not HEADING.match(line):
            continue
        found = doc_hits(CITATION.sub('', line))
        if found:
            findings.append(f'{rel}:{no}: heading names a trademark ({", ".join(found)}); '
                            'use the neutral model name, cite the original as "(after the ...)"')


def main() -> int:
    files = subprocess.run(['git', 'ls-files', *SCOPE], cwd=ROOT, capture_output=True, text=True,
                           check=True).stdout.split('\n')
    findings: list = []
    for rel in files:
        if rel and not rel.startswith(EXCLUDE):
            check_file(rel, findings)
    docs = subprocess.run(['git', 'ls-files', *DOC_SCOPE], cwd=ROOT, capture_output=True, text=True,
                          check=True).stdout.split('\n')
    for rel in docs:
        if rel:
            check_doc(rel, findings)
    files += docs
    for f in findings:
        print(f)
    print(f'check_trademarks: {len(findings)} finding(s) in {len(files)} files')
    return 1 if findings else 0


if __name__ == '__main__':
    sys.exit(main())
