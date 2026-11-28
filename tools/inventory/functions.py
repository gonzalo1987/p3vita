"""The inventory of the game's functions in p3vita, from the marks in its sources (roadmap section 9, «Cada función
del juego, identificable en p3vita»): every function of Patrician3.exe that p3vita reproduces (`fn_XXXXXX` defined,
or `@fn 0xADDRESS` in the comment of the function that reproduces it) or leaves out on purpose (`@skip 0xADDRESS`
with its reason), where it is and what it does (the sentence of its comment).

usage: python3 tools/inventory/functions.py [SRC] [OUT]     (defaults: src, docs/functions.md)

Only the standard library. What is missing (the game's functions without any mark) needs the game's code: the call
graph's script outside the repository (re/emu/sesion5/coverage_parts.py, docs/functions.md says how).
"""
import collections
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SRC = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, 'src')
OUT = sys.argv[2] if len(sys.argv) > 2 else os.path.join(ROOT, 'docs', 'functions.md')

MARK = re.compile(r'@(fn|skip)\s+0x([0-9a-fA-F]{5,6})\b')
DEFINITION = re.compile(r'\b((?:\w+::)*fn_([0-9a-f]{6}))\s*\([^;{]*?\)\s*(?:const\s*)?(?:noexcept\s*)?\{', re.S)
DECLARATION = re.compile(r'\b((?:\w+::)*fn_([0-9a-f]{6}))\s*\([^;{]*?\)\s*(?:const\s*)?;', re.S)
# A function's head at the start of a line (not a control statement): its name before the parenthesis.
HEAD = re.compile(r'^\s*(?!(?:if|for|while|switch|return|else|case|do)\b)[A-Za-z_][\w:<>,\*&\s]*?\b([~\w:]+)\s*\(')
MEMBER = re.compile(r'^\s*(?!return\b)[A-Za-z_][\w:<>,\*&\s]*?\b(\w+)\s*(?:=|;|\[|\{)')
TEXT_MAX = 260


def comment_text(line):
    """The comment of a line (what follows its `//`), or None."""
    at = line.find('//')
    return None if at < 0 else line[at + 2:].strip()


def block_above(lines, i):
    """The comment lines right above line i (0-based), joined."""
    parts = []
    j = i - 1
    while j >= 0 and lines[j].strip().startswith('//'):
        parts.insert(0, lines[j].strip()[2:].strip())
        j -= 1
    return ' '.join(parts)


def block_around(lines, i):
    """The comment block line i is in (its lines above and below that are comments too), joined; for a code line,
    its own trailing comment and the comment lines right after it."""
    if not lines[i].strip().startswith('//'):
        parts = [comment_text(lines[i]) or '']
        j = i + 1
    else:
        j = i
        while j > 0 and lines[j - 1].strip().startswith('//'):
            j -= 1
        parts = []
    while j < len(lines) and lines[j].strip().startswith('//'):
        parts.append(lines[j].strip()[2:].strip())
        j += 1
    return ' '.join(parts), j


def sentence(text, marker=None):
    """The sentence of `text` around `marker` (the start when None), marks shown without their `@fn`/`@skip`,
    cut to TEXT_MAX characters."""
    start = 0
    if marker is not None:
        at = text.find(marker)
        if at >= 0:
            # Back to the end of the sentence before (a period and a space), forward to its own end.
            before = [m.end() for m in re.finditer(r'[.;]\s+(?=[A-Z(«@0-9])', text) if m.end() <= at]
            start = before[-1] if before else 0
    m = re.search(r'\.(\s|$)', text[start:])
    end = start + m.start() + 1 if m else len(text)
    s = text[start:end].strip()
    s = re.sub(r'@(?:fn|skip)\s+', '', s)
    s = re.sub(r'\s+', ' ', s)
    # A long list of addresses (a mark for each of a group): shown as «…».
    s = re.sub(r'0x[0-9A-Fa-f]{6}(?:(?:,| and|, and) 0x[0-9A-Fa-f]{6}){4,}', '…', s)
    if len(s) > TEXT_MAX:
        s = s[:TEXT_MAX - 1].rstrip() + '…'
    return s


def enclosing(lines, i):
    """The function line i is in or right above: the name of the definition or declaration after its comment block,
    else of the last function head above it."""
    j = i
    while j < len(lines) and lines[j].strip().startswith('//'):
        j += 1
    if lines[i].strip().startswith('//') and j < len(lines):
        # The code right after the comment: a function's head, or a member or variable declared.
        m = HEAD.match(lines[j])
        if m:
            return m.group(1)
        m = MEMBER.match(lines[j])
        if m:
            return m.group(1)
    for k in range(i, -1, -1):
        line = lines[k]
        if line and not line.startswith((' ', '\t', '#', '/', '}')):
            m = HEAD.match(line)
            if m:
                return m.group(1)
    return ''


def main():
    entries = collections.defaultdict(list)  # address -> [(kind, file:line, function, text)]
    for root, dirs, files in os.walk(SRC):
        dirs.sort()
        for name in sorted(files):
            if not name.endswith(('.cpp', '.hpp', '.inc', '.h')):
                continue
            path = os.path.join(root, name)
            rel = os.path.relpath(path, SRC).replace(os.sep, '/')
            text = open(path, encoding='utf-8', errors='replace').read()
            lines = text.split('\n')
            starts = [0]
            for line in lines:
                starts.append(starts[-1] + len(line) + 1)

            def line_of(offset):
                lo, hi = 0, len(starts) - 1
                while lo < hi:
                    mid = (lo + hi + 1) // 2
                    if starts[mid] <= offset:
                        lo = mid
                    else:
                        hi = mid - 1
                return lo

            declared = {}
            for m in DECLARATION.finditer(text):
                i = line_of(m.start())
                declared.setdefault(int(m.group(2), 16), sentence(block_above(lines, i)))
            for m in DEFINITION.finditer(text):
                i = line_of(m.start())
                a = int(m.group(2), 16)
                about = sentence(block_above(lines, i)) or declared.get(a, '')
                entries[a].append(('fn_', f'{rel}:{i + 1}', m.group(1), about))
            for i, line in enumerate(lines):
                for m in MARK.finditer(line):
                    kind, a = m.group(1), int(m.group(2), 16)
                    block, _ = block_around(lines, i)
                    marker = re.search(r'@' + kind + r'\s+0x' + m.group(2), block)
                    about = sentence(block, marker.group(0) if marker else None)
                    function = enclosing(lines, i)
                    if kind == 'fn' and function.split('::')[-1] == f'fn_{a:06x}':
                        continue  # The mark of a fn_ on its own comment: the fn_ row says it.
                    entries[a].append(('@' + kind, f'{rel}:{i + 1}', function, about))
            # Declarations in headers whose definitions are elsewhere: their comment fills a definition's empty one.
            for a, about in declared.items():
                for k, e in enumerate(entries.get(a, [])):
                    if e[0] == 'fn_' and not e[3] and about:
                        entries[a][k] = (e[0], e[1], e[2], about)
    done = {a for a, es in entries.items() if any(e[0] in ('fn_', '@fn') for e in es)}
    skipped = {a for a, es in entries.items() if a not in done}
    out = []
    out.append('# The game\'s functions in p3vita')
    out.append('')
    out.append('Generated by `tools/inventory/functions.py` from the marks in `src/` (do not edit by hand: run it again).')
    out.append('Every function of Patrician3.exe that p3vita reproduces, with where and what it does: `fn_` a function of')
    out.append('p3vita named after it, `@fn` the mark in the comment of the code of p3vita that reproduces it (also what')
    out.append('is inlined or done by structures), `@skip` left out on purpose with the reason. The sentence is its')
    out.append('comment\'s, in the language it was written in (the older code\'s in Spanish).')
    out.append('')
    out.append(f'{len(done) + len(skipped)} addresses: {len(done)} reproduced, {len(skipped)} only skipped.')
    out.append('')
    out.append('What is missing can\'t be read from the marks: `re/emu/sesion5/coverage_parts.py` (outside the repository,')
    out.append('with the game\'s disassembly) walks the game\'s call graph from the simulation\'s entries and tells, part by')
    out.append('part, what is done, skipped, only named in a comment or missing (`python coverage_parts.py p3vita/src`; with a')
    out.append('part\'s number, or `all`, the functions without a mark and where p3vita names them). See the roadmap\'s')
    out.append('section 9 and «La simulación por partes».')
    out.append('')
    out.append('| Address | Mark | Where | Function | What it does |')
    out.append('|-|-|-|-|-|')
    for a in sorted(entries):
        for kind, where, function, about in sorted(entries[a], key=lambda e: (e[0] != 'fn_', e[0], e[1])):
            about = about.replace('|', '\\|')
            out.append(f'| 0x{a:06X} | {kind} | `{where}` | {function} | {about} |')
    out.append('')
    with open(OUT, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(out))
    print(f'{OUT}: {len(done)} reproduced, {len(skipped)} skipped, {sum(len(e) for e in entries.values())} places')


if __name__ == '__main__':
    main()
