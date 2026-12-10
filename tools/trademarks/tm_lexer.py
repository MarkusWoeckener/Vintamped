"""Split source files into (kind, text) segments: code, str, comment, prose."""
import re

URL_RE = re.compile(r'(?:https?://|www\.)[^\s"\'<>)\]`]+|\b[\w-]+(?:\.[\w-]+)*\.(?:org|com|net|uk|de|info|io)(?![\w-])(?:/[^\s"\'<>)\]`]*)?')

def lang_of(path):
    p = path.lower()
    if p.endswith(('.h', '.cpp', '.hpp', '.inc', '.in', '.c')): return 'c'
    if p.endswith('.py'): return 'py'
    if p.endswith('cmakelists.txt') or p.endswith('.cmake'): return 'cmake'
    if p.endswith('.ps1'): return 'ps1'
    if p.endswith('.json'): return 'json'
    if p.endswith(('.yml', '.yaml')): return 'yml'
    return 'prose'

def lex(text, lang):
    segs = []
    if lang == 'prose':
        return [('prose', text)]
    i, n = 0, len(text)
    buf = []
    def flush_code():
        if buf:
            segs.append(('code', ''.join(buf))); buf.clear()
    while i < n:
        c = text[i]
        two = text[i:i+2]
        if lang == 'c':
            if two == '//':
                j = text.find('\n', i); j = n if j < 0 else j
                flush_code(); segs.append(('comment', text[i:j])); i = j; continue
            if two == '/*':
                j = text.find('*/', i+2); j = n if j < 0 else j+2
                flush_code(); segs.append(('comment', text[i:j])); i = j; continue
            m = re.match(r'(?:u8|u|U|L)?R"([^()\\ ]{0,16})\(', text[i:i+24])
            if m and (i == 0 or not (text[i-1].isalnum() or text[i-1] == '_')):
                end = ')' + m.group(1) + '"'
                j = text.find(end, i + m.end()); j = n if j < 0 else j + len(end)
                flush_code(); segs.append(('str', text[i:j])); i = j; continue
            if c == '"' or (c == "'" and not (i > 0 and (text[i-1].isalnum() or text[i-1] == '_'))):
                j = i + 1
                while j < n and text[j] != c:
                    if text[j] == '\\': j += 1
                    if text[j] == '\n': break
                    j += 1
                j += 1
                flush_code(); segs.append(('str', text[i:j])); i = j; continue
        elif lang in ('py', 'cmake', 'ps1', 'yml'):
            if lang == 'ps1' and two == '<#':
                j = text.find('#>', i); j = n if j < 0 else j+2
                flush_code(); segs.append(('comment', text[i:j])); i = j; continue
            if lang == 'cmake' and text.startswith('#[[', i):
                j = text.find(']]', i); j = n if j < 0 else j+2
                flush_code(); segs.append(('comment', text[i:j])); i = j; continue
            if c == '#' and not (lang == 'yml' and i > 0 and text[i-1] not in ' \t\n'):
                j = text.find('\n', i); j = n if j < 0 else j
                flush_code(); segs.append(('comment', text[i:j])); i = j; continue
            quotes = ['"""', "'''", '"', "'"] if lang == 'py' else (['"', "'"] if lang in ('ps1', 'yml') else ['"'])
            q = next((q for q in quotes if text.startswith(q, i)), None)
            if q and not (lang == 'yml' and q == "'" and i > 0 and text[i-1].isalnum()):
                j = i + len(q)
                while j < n and not text.startswith(q, j):
                    if text[j] == '\\' and lang != 'ps1': j += 1
                    if len(q) == 1 and j < n and text[j] == '\n' and lang != 'cmake': break
                    j += 1
                j = min(n, j + len(q))
                flush_code(); segs.append(('str', text[i:j])); i = j; continue
        elif lang == 'json':
            if c == '"':
                j = i + 1
                while j < n and text[j] != '"':
                    if text[j] == '\\': j += 1
                    j += 1
                j += 1
                flush_code(); segs.append(('str', text[i:j])); i = j; continue
        buf.append(c); i += 1
    flush_code()
    assert ''.join(t for _, t in segs) == text
    return segs

def classify(kind, seg):
    """code/key -> full renames; comment/prose -> compound renames only."""
    if kind == 'str':
        inner = seg.strip('"\'')
        return 'prose' if re.search(r'\s', inner) else 'key'
    if kind == 'comment': return 'prose'
    return kind
