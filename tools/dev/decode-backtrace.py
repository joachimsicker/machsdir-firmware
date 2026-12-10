#!/usr/bin/env python3
"""Absturz-Log eines ESP32 (Guru Meditation / Backtrace) den Funktionen der Firmware zuordnen.

Aufruf:  python3 tools/dev/decode-backtrace.py machsdir-node-heltec.elf esp-web-tools-logs.txt
Die .elf liegt im GitHub-Artefakt „machsdir-firmware-elf“ (zum selben Lauf wie die .bin).
Ohne Zusatzpakete: liest die Symboltabelle der ELF-Datei selbst. Zeigt Funktion + Abstand, keine Zeilennummern.
"""
import bisect
import hashlib
import re
import struct
import sys


def symbols(path):
    d = open(path, 'rb').read()
    if d[:4] != b'\x7fELF' or d[4] != 1:
        sys.exit('Keine 32-Bit-ELF-Datei: ' + path)
    e = '<' if d[5] == 1 else '>'
    shoff, = struct.unpack_from(e + 'I', d, 0x20)
    shentsize, shnum, shstrndx = struct.unpack_from(e + 'HHH', d, 0x2E)
    secs = [struct.unpack_from(e + 'IIIIIIIIII', d, shoff + i * shentsize) for i in range(shnum)]
    out = []
    for s in secs:
        if s[1] != 2:  # SHT_SYMTAB
            continue
        strtab = secs[s[6]]
        for off in range(s[4], s[4] + s[5], 16):
            name, value, size, info, _, _ = struct.unpack_from(e + 'IIIBBH', d, off)
            if info & 0xF != 2 or not value:  # nur Funktionen
                continue
            a = strtab[4] + name
            n = d[a:d.index(b'\0', a)].decode('utf-8', 'replace')
            out.append((value & ~1, size, n))
    out.sort()
    return out, hashlib.sha256(d).hexdigest()


def demangle(n):
    # Einfache Lesbarkeit ohne c++filt: _ZN4scan5beginERK6String -> scan::begin
    m = re.match(r'_ZN((?:\d+\w+?)+)E', n)
    if not m:
        return n
    parts, s = [], m.group(1)
    while s:
        k = re.match(r'(\d+)', s)
        if not k:
            break
        ln = int(k.group(1))
        s = s[len(k.group(1)):]
        parts.append(s[:ln])
        s = s[ln:]
    return '::'.join(parts) or n


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    syms, sha = symbols(sys.argv[1])
    starts = [x[0] for x in syms]
    log = open(sys.argv[2], encoding='utf-8', errors='replace').read()
    m = re.search(r'ELF file SHA256:\s*([0-9a-f]+)', log)
    if m:
        ok = sha.startswith(m.group(1))
        print(f'ELF passt zum Log: {"ja" if ok else "NEIN – andere Firmware als auf dem Gerät!"} ({m.group(1)} / {sha[:9]})')

    def name(a):
        i = bisect.bisect_right(starts, a) - 1
        if i < 0:
            return '?'
        v, size, n = syms[i]
        if size and a >= v + size + 4:
            return '?'
        return f'{demangle(n)}+0x{a - v:x}'

    seen = set()
    for line in log.splitlines():
        line = re.sub(r'^\[[\d:]+\]', '', line).strip()
        if line.startswith(('Guru Meditation', 'MMU', 'Core ')) or 'PC      :' in line or 'EXCVADDR' in line:
            if line in seen:
                continue
            seen.add(line)
            print(line)
            for a in re.findall(r'(?:PC|A0)\s*:\s*0x([0-9a-f]{8})', line):
                print(f'    0x{a} = {name(int(a, 16))}')
        if line.startswith('Backtrace:'):
            if line in seen:
                continue
            seen.add(line)
            print('Backtrace:')
            for a in re.findall(r'0x([0-9a-f]{8}):0x[0-9a-f]{8}', line):
                print(f'    0x{a} = {name(int(a, 16))}')


if __name__ == '__main__':
    main()
