#!/usr/bin/env python3
"""Neue Sprachschlüssel ans Ende von app/lang/de.php bzw. en.php anhängen.

Beispiel:
    import sys; sys.path.insert(0, 'tools/dev'); from addlang import add
    add('app/lang/de.php', {'shelly.neu': 'Text'})
    add('app/lang/en.php', {'shelly.neu': 'Text'})
Neue Texte immer in de UND en anlegen (sonst nichts).
"""


def php(v):
    return "'" + v.replace('\\', '\\\\').replace("'", "\\'") + "'"


def add(path, d):
    s = open(path, encoding='utf-8').read()
    i = s.rstrip().rfind('];')
    lines = ''.join("    %s => %s,\n" % (php(k), php(v)) for k, v in d.items())
    open(path, 'w', encoding='utf-8').write(s[:i] + lines + '];\n')
