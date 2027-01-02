#!/usr/bin/env python3
"""Prepare this version for the fork's Homebrew repository without publishing it.

  release.py check                         the version is the same everywhere and README.homebrew.md has English notes for it
  release.py new <homebrew>                prints new=true when app.conf is newer than what that folder has, and the version
  release.py make <homebrew> <package> <repo-tool.py>
                                           puts package, notes and a copy of the source into that folder

<homebrew> is the target Homebrew repository, <package> what build.py has left in out/package."""
import json
import re
import shutil
import subprocess
import sys
from pathlib import Path
from app_config import read_app_conf

root = Path(__file__).resolve().parent.parent
APP = read_app_conf()['PackageID']
NOTES = 'README.homebrew.md'
# What the copy of the source consists of
FOLDERS = ['src', 'qml', 'tests', 'third_party', 'host', 'tools', 'ihu', 'docs']
FILES = ['build.py', 'icon.py', 'tile.png', 'preview.py', 'app.conf', 'README.md', 'README.homebrew.md',
         'LICENSE', 'LICENSE-host.txt', 'LICENSE-sdk.txt', 'NOTICE.txt']


def text(name):
    return (root/name).read_text(encoding='utf-8')


def version():
    conf = text('app.conf')
    code = re.search(r'^Version\s*=\s*(\d+)', conf, re.M)
    name = re.search(r'^VersionName\s*=\s*(\d+\.\d+\.\d+(?:-[a-z0-9-]+)?)\s*(?:;.*)?$', conf, re.M)
    if not code or not name:
        sys.exit('app.conf: no Version or VersionName')
    return int(code[1]), name[1]


def title(name):
    notes = text(NOTES)
    found = re.search(rf'^## {re.escape(name)} (?:•|—|-) ([^\n]+)\n(.*?)(?=^## |^Source code: |\Z)', notes, re.M | re.S)
    if not found or not found[2].strip():
        sys.exit(f'{NOTES}: no section "## {name} • <title>" with notes')
    return found[1].strip()


def check():
    name = version()[1]
    title(name)
    polish = [n for n, line in enumerate(text(NOTES).splitlines(), 1) if re.search('[ąćęłńóśźżĄĆĘŁŃÓŚŹŻ]', line)]
    if polish:
        sys.exit(f'{NOTES}: not in English, line {polish[0]}')
    exact = re.compile(rf'(?<![A-Za-z0-9.-]){re.escape(name)}(?![A-Za-z0-9.-])')
    for file in ('src/receiver.cpp', 'src/bluetooth.cpp', 'src/aoaprobe.h', 'qml/main.qml'):
        if len(exact.findall(text(file))) != 1:
            sys.exit(f'{file} does not say {name} exactly once')
    print(f'{name}: good')


def published(repo):
    apps = [a for a in json.loads((repo/'spappstore.json').read_text(encoding='utf-8'))['apps'] if a['id'].lower() == APP.lower()]
    return apps[0]['versionCode'] if apps else 0


def make(repo, package, tool):
    code, name = version()
    check()
    built = (package/'ManifestFile.ini').read_bytes()
    built = built.decode('utf-16' if built[:2] in (b'\xff\xfe', b'\xfe\xff') else 'utf-8', 'replace')
    pid = re.search(r'^PackageID\s*=\s*(0x[0-9A-Fa-f]+)', built, re.M)
    if name not in built or not pid or int(pid[1], 16) != int(APP, 16):
        sys.exit(f'{package} is not {APP} {name}')
    for action in (['add', repo, package, '--ihu', '3.2'], ['check', repo]):
        subprocess.check_call([sys.executable, str(tool), *map(str, action)])
    if published(repo) != code:
        sys.exit(f'{repo} does not have version {code} now')
    source = repo/'source'
    shutil.rmtree(source, ignore_errors=True)
    source.mkdir()
    for folder in FOLDERS:
        shutil.copytree(root/folder, source/folder, ignore=shutil.ignore_patterns('__pycache__', '*.pyc', '.DS_Store'))
    for file in FILES:
        shutil.copy(root/file, source)
    shutil.copy(root/NOTES, repo/'README.md')


if __name__ == '__main__':
    what, args = (sys.argv[1:2] or [''])[0], [Path(a).resolve() for a in sys.argv[2:]]
    if what == 'check' and not args:
        check()
    elif what == 'new' and len(args) == 1:
        code, name = version()
        print(f'new={str(code > published(args[0])).lower()}\nversion={name}\ntitle={name}: {title(name)}')
    elif what == 'make' and len(args) == 3:
        make(*args)
    else:
        sys.exit(__doc__)
