#!/usr/bin/env python3
"""One-shot, reproducible rename for issue #80 (trademark names out of code and file names).

Run from the repository root on the commit before #80:  python tools/trademarks/rename_trademarks.py
It is purely mechanical:
  1. a few context edits where one brand word has two meanings (pre-edits below),
  2. token renames from rename_rules.py: in code and in key-like strings (no spaces)
     every listed identifier is renamed; in comments, prose strings and docs only
     compound identifiers and file names are renamed, so source citations such as
     "Fender 5F6-A schematic" stay as they are,
  3. `git mv` of every file whose name carries a renamed token.
Parameter IDs (saved projects), URLs, paths into docs/reference-data and lines marked
"trademark-check: allow" are never touched.
"""
import re
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from tm_lexer import lex, lang_of, classify, URL_RE  # noqa: E402
from rename_rules import rename, BARE, GENERIC, EXPLICIT  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
ALLOW = 'trademark-check: allow'
FULL_DIRS = ('src/', 'tests/', 'tools/', 'cmake/')
FULL_FILES = ('CMakeLists.txt',)
SKIP = re.compile(r'^(\.scratch/|docs/releases/|tools/trademarks/|tools/check_trademarks\.py$)|'
                  r'^docs/reference-data/.*\.(json|csv)$|\.(png|wav|pdf|bin|f32|jpg)$')
DATA_PATH = re.compile(r'reference-data|-cabinet/|\.(csv|tbl|cir)["\']?$')
# Paths into docs/ keep their (historical) folder and data file names.
DOCS_PATH = re.compile(r'[\w./\\:-]*(?:reference-data|docs[/\\])[\w./\\:*-]*')

PRE_EDITS = [
    ('src/dsp/circuits/ToneStack.h', r'ToneStackType::Bluesbreaker\b', 'ToneStackType::BritKT66'),
    ('src/dsp/circuits/ToneStack.h', r'(?m)^    Bluesbreaker,   //', '    BritKT66,       //'),
    ('src/dsp/circuits/preamps/BluesbreakerPreamp.h', r'ToneStackType::Bluesbreaker\b', 'ToneStackType::BritKT66'),
    ('src/dsp/circuits/RigEnums.h', r'(?m)^    Bassman5F6A = Tweed5F6A,\n', ''),
    ('tests/test_ui_and_presets.cpp', r'(?m)^(    const juce::StringArray marks\{.*|\s+"Bluesbreaker", "TS9".*|\s+"Rangemaster", "Greenback".*)$',
     r'\1 // trademark-check: allow'),
]
_BRAND_WORDS = {t.lower() for t in BARE} | {re.sub(r'\W', '', p.split('|')[0]).lower() for p, *_ in GENERIC}


CODE_TOKENS = set()


def collect_code_tokens(files):
    for f in files:
        if not (f.startswith(FULL_DIRS) or f in FULL_FILES):
            continue
        try:
            text = (ROOT / f).read_text(encoding='utf-8')
        except (UnicodeDecodeError, FileNotFoundError):
            continue
        for kind, seg in lex(text, lang_of(f)):
            if classify(kind, seg) in ('code', 'key'):
                CODE_TOKENS.update(re.findall(r'[A-Za-z0-9_]+', seg))
        CODE_TOKENS.add(Path(f).name.partition('.')[0])


def is_compound(tok: str) -> bool:
    """True for identifiers/file stems; False for a plain brand word such as 'Bassman'."""
    return tok not in BARE and tok.lower() not in _BRAND_WORDS


def rename_text(text: str, mode: str, lang: str) -> str:
    out = []
    for line in text.splitlines(keepends=True):
        if ALLOW in line:
            out.append(('raw', line))
        else:
            out.append(('txt', line))
    # Lex the whole file (comments/strings can span lines), then splice allowed lines back.
    allowed = {i: l for i, (k, l) in enumerate(out) if k == 'raw'}
    segs = lex(text, lang)
    res = []
    for kind, seg in segs:
        ctx = classify(kind, seg) if mode == 'full' else 'prose'
        if ctx == 'key' and (DATA_PATH.search(seg) or URL_RE.search(seg)):
            res.append(seg)
            continue
        res.append(_rename_seg(seg, ctx))
    new = ''.join(res)
    if allowed:
        lines = new.splitlines(keepends=True)
        if len(lines) == len(out):
            for i, l in allowed.items():
                lines[i] = l
            new = ''.join(lines)
        else:
            raise RuntimeError('line count changed in a file with allow markers')
    return new


def _rename_seg(seg: str, ctx: str) -> str:
    masked = []
    pos = 0
    spans = list(URL_RE.finditer(seg))
    if ctx == 'prose':
        spans += list(DOCS_PATH.finditer(seg))
    spans.sort(key=lambda m: m.start())
    for m in spans:
        if m.start() < pos:
            continue
        masked.append((pos, m.start(), True))
        masked.append((m.start(), m.end(), False))
        pos = m.end()
    masked.append((pos, len(seg), True))

    def tok_sub(m):
        tok = m.group(0)
        if ctx in ('code', 'key'):
            new = rename(tok, ctx)
        else:
            src = m.string
            nxt = src[m.end():m.end() + 4]
            prv = src[m.start() - 1:m.start()]
            if nxt[:1] in ('-', '/') or prv == '-':
                return tok  # data folder / file name like ge12ax7/ge12ax7-3.png
            if tok not in CODE_TOKENS:
                return tok  # only names that exist in code are followed into prose
            new = rename(tok, 'key') if (is_compound(tok) or re.match(r'\.(h|cpp|py)\b', nxt)) else None
        return new or tok
    parts = []
    for a, b, active in masked:
        parts.append(re.sub(r'[A-Za-z0-9_]+', tok_sub, seg[a:b]) if active else seg[a:b])
    return ''.join(parts)


def new_path(path: str) -> str:
    parts = path.split('/')
    stem, dot, ext = parts[-1].partition('.')
    n = rename(stem, 'key')
    if n:
        parts[-1] = n + dot + ext
    return '/'.join(parts)


def main() -> int:
    files = subprocess.run(['git', 'ls-files'], cwd=ROOT, capture_output=True, text=True, check=True).stdout.split('\n')
    files = [f for f in files if f and not SKIP.search(f)]
    for path, pat, rep in PRE_EDITS:
        p = ROOT / path
        t = p.read_text(encoding='utf-8')
        t2, n = re.subn(pat, rep, t)
        if n == 0:
            print(f'pre-edit did not match: {path}: {pat}', file=sys.stderr)
            return 1
        p.write_text(t2, encoding='utf-8', newline='')
    collect_code_tokens(files)
    changed = 0
    for f in files:
        p = ROOT / f
        try:
            raw = p.read_bytes()
            text = raw.decode('utf-8')
        except (UnicodeDecodeError, FileNotFoundError):
            continue
        mode = 'full' if (f.startswith(FULL_DIRS) or f in FULL_FILES) else 'prose'
        new = rename_text(text, mode, lang_of(f) if mode == 'full' else 'prose')
        if new != text:
            p.write_bytes(new.encode('utf-8'))
            changed += 1
    moved = 0
    for f in files:
        if not f.startswith(FULL_DIRS):
            continue
        n = new_path(f)
        if n != f:
            subprocess.run(['git', 'mv', f, n], cwd=ROOT, check=True)
            moved += 1
    print(f'{changed} files edited, {moved} files renamed')
    return 0


if __name__ == '__main__':
    sys.exit(main())
