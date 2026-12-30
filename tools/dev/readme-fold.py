#!/usr/bin/env python3
# Copyright (c) 2026 Joachim Sicker – machsdir.io · MIT-Lizenz
"""README kurz halten: nur die neuesten N Abschnitte „Neu in …“ offen, ältere in einem aufklappbaren Block.

Aufruf:  python3 tools/dev/readme-fold.py README.md [--keep 5]
Geht für die README von machsdir.io (Abschnitte „### Neu in 4.x“) und die Firmware-README („## Neu in 1.x“).
Mehrfach aufrufbar: neue Abschnitte oben, überzählige wandern an den Anfang des Blocks „Ältere Versionen“.
Im Inhaltsverzeichnis (Zeilen „- [Neu in …](#…)“) bleiben nur die offenen Abschnitte, dazu ein Link auf den Block.
"""
import re
import sys

START, END = '<!-- aeltere-versionen:start -->', '<!-- aeltere-versionen:end -->'


def fold(text, keep=5):
    lines = text.split('\n')
    # Ebene der Versionsabschnitte: erste Überschrift „Neu in“ außerhalb des Blocks
    lvl = None
    for ln in lines:
        m = re.match(r'^(#{2,4}) Neu in ', ln)
        if m:
            lvl = m.group(1)
            break
    if not lvl:
        return text
    sub = lvl + '#'
    has_block = START in text

    # offene Abschnitte finden: zusammenhängende Folge von „lvl Neu in“ bis zur nächsten Überschrift gleicher/höherer Ebene
    def is_head(ln, maxlen):
        m = re.match(r'^(#{1,6}) ', ln)
        return m and len(m.group(1)) <= maxlen

    first = next(i for i, ln in enumerate(lines) if ln.startswith(lvl + ' Neu in '))
    i = first
    sections = []  # (start, end)
    while i < len(lines) and lines[i].startswith(lvl + ' Neu in '):
        j = i + 1
        while j < len(lines) and not is_head(lines[j], len(lvl)) and not lines[j].startswith(START):
            j += 1
        sections.append((i, j))
        i = j
    open_end = i
    if len(sections) <= keep:
        return text
    # die neuesten N nach Versionsnummer offen lassen (in der README von machsdir.io stehen alte Versionen 2.x/3.x oben)
    def ver(sec):
        m = re.match(r'^#+ Neu in (?:machsdir-\w+ )?(\d+(?:\.\d+)*)', lines[sec[0]])
        return tuple(int(x) for x in m.group(1).split('.')) if m else (0,)
    newest = set(sorted(sections, key=ver, reverse=True)[:keep])
    over = [sec for sec in sections if sec not in newest]
    keep_secs = [sec for sec in sections if sec in newest]
    moved = []
    for a, b in over:
        chunk = lines[a:b]
        chunk[0] = sub + chunk[0][len(lvl):]  # eine Ebene tiefer
        while chunk and chunk[-1].strip() == '':
            chunk.pop()
        moved += chunk + ['']
    head_part = lines[:first]
    for a, b in keep_secs:
        head_part += lines[a:b]
    rest = lines[open_end:]
    if has_block:
        k = next(n for n, ln in enumerate(rest) if ln.strip() == START)
        # nach dem <summary>-Absatz einfügen (Zeile mit </summary> und eine Leerzeile)
        s = next(n for n in range(k, len(rest)) if '</summary>' in rest[n])
        rest = rest[:s + 2] + moved + rest[s + 2:]
        block_new = rest
        out = head_part + block_new
    else:
        title = 'Ältere Versionen'
        block = [lvl + ' ' + title, '', START, '<details>',
                 '<summary>Frühere Versionen aufklappen</summary>', ''] + moved + ['</details>', END, '']
        out = head_part + block + rest
    text = '\n'.join(out)
    # Zahl in der Zusammenfassung aktualisieren
    n_old = len(re.findall(r'^' + re.escape(sub) + r' Neu in ', text, re.M))
    text = re.sub(r'<summary>.*?</summary>', '<summary>Frühere Versionen aufklappen (%d)</summary>' % n_old, text, count=1)
    # Inhaltsverzeichnis: Einträge der verschobenen Abschnitte entfernen, Link auf den Block einmal anhängen
    open_titles = set(ln[len(lvl) + 1:].strip() for ln in text.split('\n') if ln.startswith(lvl + ' Neu in '))
    toc = []
    last_toc = -1
    for n, ln in enumerate(text.split('\n')):
        m = re.match(r'^- \[(Neu in [^\]]*)\]\(#[^)]*\)\s*$', ln)
        if m and m.group(1).strip() not in open_titles:
            continue
        if m:
            last_toc = len(toc)
        toc.append(ln)
    if last_toc >= 0 and not any('(#ältere-versionen)' in ln for ln in toc):
        toc.insert(last_toc + 1, '- [Ältere Versionen](#ältere-versionen)')
    return '\n'.join(toc)


if __name__ == '__main__':
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(1)
    keep = int(sys.argv[sys.argv.index('--keep') + 1]) if '--keep' in sys.argv else 5
    p = sys.argv[1]
    t = open(p, encoding='utf-8').read()
    n = fold(t, keep)
    if n != t:
        open(p, 'w', encoding='utf-8').write(n)
        print('README gekürzt:', p)
    else:
        print('Nichts zu tun:', p)
