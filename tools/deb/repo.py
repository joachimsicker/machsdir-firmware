#!/usr/bin/env python3
"""apt-Paketquelle schreiben: dists/stable/main/binary-<arch>/Packages(.gz), Release, InRelease, Release.gpg.

    python3 tools/deb/repo.py public/apt

Signiert wird mit gpg (GNUPGHOME bzw. MACHSDIR_APT_KEY), wenn ein privater Schlüssel vorhanden ist."""
import gzip, hashlib, os, subprocess, sys, time
from email.utils import formatdate

apt = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else 'public/apt')
suite, comp = 'stable', 'main'
pool = os.path.join(apt, 'pool')
debs = sorted(os.path.join(d, f) for d, _, fs in os.walk(pool) for f in fs if f.endswith('.deb'))
by_arch = {}
for deb in debs:
    ctrl = subprocess.run(['dpkg-deb', '-f', deb], capture_output=True, text=True, check=True).stdout.rstrip('\n')
    arch = subprocess.run(['dpkg-deb', '-f', deb, 'Architecture'], capture_output=True, text=True, check=True).stdout.strip()
    data = open(deb, 'rb').read()
    entry = ctrl + '\n' + '\n'.join([
        'Filename: ' + os.path.relpath(deb, apt),
        'Size: %d' % len(data),
        'MD5sum: ' + hashlib.md5(data).hexdigest(),
        'SHA1: ' + hashlib.sha1(data).hexdigest(),
        'SHA256: ' + hashlib.sha256(data).hexdigest(),
    ]) + '\n'
    by_arch.setdefault(arch, []).append(entry)

files = []
for arch, entries in sorted(by_arch.items()):
    d = os.path.join(apt, 'dists', suite, comp, 'binary-' + arch)
    os.makedirs(d, exist_ok=True)
    txt = '\n'.join(entries).encode()
    open(os.path.join(d, 'Packages'), 'wb').write(txt)
    with gzip.GzipFile(os.path.join(d, 'Packages.gz'), 'wb', mtime=0) as g:
        g.write(txt)
    rel = 'Archive: %s\nComponent: %s\nArchitecture: %s\n' % (suite, comp, arch)
    open(os.path.join(d, 'Release'), 'w').write(rel)
    for name in ('Packages', 'Packages.gz', 'Release'):
        files.append(os.path.join(comp, 'binary-' + arch, name))

base = os.path.join(apt, 'dists', suite)
lines = ['Origin: machsdir', 'Label: machsdir', 'Suite: ' + suite, 'Codename: ' + suite,
         'Date: ' + formatdate(time.time(), usegmt=True), 'Architectures: ' + ' '.join(sorted(by_arch)),
         'Components: ' + comp, 'Description: machsdir – Kommandozeile, Funk-Scanner und Gerätebrücke']
for algo, key in (('md5', 'MD5Sum'), ('sha256', 'SHA256')):
    lines.append(key + ':')
    for f in files:
        b = open(os.path.join(base, f), 'rb').read()
        lines.append(' %s %8d %s' % (hashlib.new(algo, b).hexdigest(), len(b), f))
release = os.path.join(base, 'Release')
open(release, 'w').write('\n'.join(lines) + '\n')

key = os.environ.get('MACHSDIR_APT_KEY')
args = ['gpg', '--batch', '--yes'] + (['--local-user', key] if key else [])
have = subprocess.run(['gpg', '--batch', '--list-secret-keys'] + ([key] if key else []), capture_output=True, text=True).stdout.strip()
if have:
    subprocess.run(args + ['--clearsign', '-o', os.path.join(base, 'InRelease'), release], check=True)
    subprocess.run(args + ['--armor', '--detach-sign', '-o', release + '.gpg', release], check=True)
    pub = subprocess.run(['gpg', '--batch', '--export'] + ([key] if key else []), capture_output=True, check=True).stdout
    open(os.path.join(apt, 'machsdir.gpg'), 'wb').write(pub)
    asc = subprocess.run(['gpg', '--batch', '--armor', '--export'] + ([key] if key else []), capture_output=True, check=True).stdout
    open(os.path.join(apt, 'machsdir.asc'), 'wb').write(asc)
    print('✓ Paketquelle signiert:', ', '.join(sorted(by_arch)))
else:
    print('! Kein privater Schlüssel gefunden – Paketquelle NICHT signiert (GNUPGHOME / MACHSDIR_APT_KEY setzen).')
