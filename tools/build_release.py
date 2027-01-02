#!/usr/bin/env python3
"""Synchronize a VoCarplay version, build and verify its USB installation bundle."""
import argparse
from dataclasses import dataclass
import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
from zipfile import ZIP_DEFLATED, ZipFile

from app_config import read_app_conf

ROOT = Path(__file__).resolve().parent.parent
VERSION_FILES = ('src/receiver.cpp', 'src/bluetooth.cpp', 'src/aoaprobe.h', 'qml/main.qml')
PART = '31667039'


@dataclass(frozen=True)
class Version:
    name: str
    code: int
    letter: str

    def validate(self):
        if not re.fullmatch(r'\d+\.\d+\.\d+(?:-[a-z0-9-]+)?', self.name) or self.code <= 0:
            raise ValueError('Invalid application version')
        if not re.fullmatch(r'[A-Z]{2}', self.letter):
            raise ValueError('VBF version must be two uppercase letters')

    def summary(self):
        return (f'当前源码构建版本为 `{self.code}` / `{self.name}`，'
                f'`{PART}` 部署型 VBF 外壳字母为 `{self.letter}`')

    def ledger_row(self):
        return f'| `{self.name}` | `{self.code}` | `{self.letter}` |'


def read_version(root=ROOT):
    config = read_app_conf(root / 'app.conf')
    letters = re.findall(r'^sw_31667039=([A-Z]{2})\s*$',
                         (root / 'tools/vbf-version.conf').read_text(encoding='utf-8'), re.M)
    if len(letters) != 1:
        raise ValueError('Missing or ambiguous 31667039 version letter')
    v = Version(config['VersionName'], int(config['Version']), letters[0])
    v.validate()
    return v


def replace_once(text, old, new, path):
    if text.count(old) != 1:
        raise ValueError(f'{path}: expected exactly one occurrence of {old}')
    return text.replace(old, new, 1)


def replace_field(text, key, value, path):
    pattern = rf'^({re.escape(key)}[ \t]*=[ \t]*)[^;\r\n]*'
    changed, n = re.subn(pattern, lambda m: m[1] + str(value), text, flags=re.M)
    if n != 1:
        raise ValueError(f'{path}: expected exactly one {key} field')
    return changed


def atomic_write(path, content):
    # Replace each file only after its complete new contents are on disk.
    temp = None
    try:
        with tempfile.NamedTemporaryFile(dir=path.parent, prefix=f'.{path.name}.', delete=False) as f:
            temp = Path(f.name)
            f.write(content)
        shutil.copymode(path, temp)
        os.replace(temp, path)
    finally:
        if temp is not None:
            temp.unlink(missing_ok=True)


def check_versions(root, version):
    exact = re.compile(rf'(?<![A-Za-z0-9.-]){re.escape(version.name)}(?![A-Za-z0-9.-])')
    for name in VERSION_FILES:
        if len(exact.findall((root / name).read_text(encoding='utf-8'))) != 1:
            raise ValueError(f'{name}: expected version {version.name} exactly once')
    for name in ('README.md', 'docs/versioning.md'):
        if (root / name).read_text(encoding='utf-8').count(version.summary()) != 1:
            raise ValueError(f'{name}: current version summary is out of date')
    if version.ledger_row() not in (root / 'docs/versioning.md').read_text(encoding='utf-8'):
        raise ValueError('Missing version ledger entry')


def synchronize(root, new, summary=None):
    old = read_version(root)
    new.validate()
    check_versions(root, old)
    if new != old and (new.name == old.name or new.code <= old.code or new.letter <= old.letter):
        raise ValueError('A new release must advance both version numbers and the VBF letter')
    if summary is not None and (not summary.strip() or any(c in summary for c in '\r\n;')):
        raise ValueError('Summary must be a single app.conf value')

    original, updated = {}, {}

    def edit(name, change):
        path = root / name
        original[path] = path.read_bytes()
        updated[path] = change(original[path].decode('utf-8')).encode('utf-8')

    def config_change(text):
        text = replace_field(text, 'Version', new.code, 'app.conf')
        text = replace_field(text, 'VersionName', new.name, 'app.conf')
        return replace_field(text, 'Summary', summary, 'app.conf') if summary is not None else text

    edit('app.conf', config_change)
    if new != old:
        edit('tools/vbf-version.conf', lambda text: replace_field(text, 'sw_31667039', new.letter, 'vbf-version.conf'))
        for name in VERSION_FILES:
            edit(name, lambda text: replace_once(text, old.name, new.name, name))
        edit('README.md', lambda text: replace_once(text, old.summary(), new.summary(), 'README.md'))

        def ledger_change(text):
            text = replace_once(text, old.summary(), new.summary(), 'docs/versioning.md')
            return replace_once(text, old.ledger_row(), new.ledger_row() + '\n' + old.ledger_row(), 'docs/versioning.md')

        edit('docs/versioning.md', ledger_change)

    written = []
    try:
        for path, content in updated.items():
            if original[path] != content:
                atomic_write(path, content)
                written.append(path)
        check_versions(root, read_version(root))
    except Exception:
        for path in reversed(written):
            atomic_write(path, original[path])
        raise
    print(f'Synchronized {new.name} ({new.code}), {PART}{new.letter}')


def release_notes(root, version):
    text = (root / 'docs/changelog.md').read_text(encoding='utf-8')
    heading = re.search(rf'^## {re.escape(version.name)}(?=[ \t（(—•]|$)[^\n]*\n', text, re.M)
    if not heading:
        raise ValueError(f'Missing changelog section for {version.name}')
    end = re.search(r'^## ', text[heading.end():], re.M)
    stop = heading.end() + end.start() if end else len(text)
    if not text[heading.end():stop].strip():
        raise ValueError(f'Empty changelog section for {version.name}')
    return text[heading.start():stop].replace('## ', '', 1).replace('`', '').strip() + '\n'


def deploy_tool(explicit, root):
    if explicit:
        paths = [Path(explicit)]
    elif os.environ.get('SENSUS_DEPLOY_VBF'):
        paths = [Path(os.environ['SENSUS_DEPLOY_VBF'])]
    else:
        paths = [root.parent / 'SPAppstore/tools/deploy-vbf.py', root / 'out/release-SPAppstore/tools/deploy-vbf.py']
    for path in paths:
        if path.is_file():
            return path.resolve()
    raise ValueError('Provide the SPAppstore deploy-vbf.py path with --deploy-vbf')


def digest(data):
    return hashlib.sha256(data).hexdigest()


def installation_text(version, config):
    return f'''{config['ApplicationName']} {version.name}
应用版本 {version.code}，应用标识 {config['PackageID']}，VBF {PART}{version.letter}

请在停车状态下安装和首次测试。先停止 VoCarplay 连接，等待仪表和音频资源归还，再退出应用界面。
如果还安装了其他 CarPlay 接收器，请停止其连接及随车启动。将 ZIP 内的 VBF 文件解压到 FAT32 U 盘的一个子目录。
打开车机 Homebrew → Repositories → Install from USB，选择 VBF 并核对应用名、版本后安装。
安装后重新连接 iPhone；已安装的 VoCarplay 可以使用同一应用标识更新。

保留上一可用版本的安装包及应用数据备份。如需回退，停车后停止连接并退出应用，使用 Homebrew 的 Apps → Manage → Versions 选择保留的上一版本，或重新部署已验证的旧 VBF。
Homebrew 保存的是上一应用版本，配对和设置等应用数据请另行备份。
若使用车机原生 VBF 更新流程，已经安装过的零件号与软件版本字母组合可能被跳过，需按版本台账重新打包。
SHA256 校验值用于确认下载和复制后的 VBF 文件完整性。
'''


def make_bundle(vbf, version, config, notes):
    payload = vbf.read_bytes()
    vbf_hash = f'{digest(payload)}  {vbf.name}\n'.encode('ascii')
    files = {vbf.name: payload, 'VBF_SHA256.txt': vbf_hash,
             '安装与回滚必读.txt': installation_text(version, config).encode('utf-8'),
             '更新说明.txt': notes.encode('utf-8')}
    bundle = vbf.with_name(vbf.stem + '_install.zip')
    with ZipFile(bundle, 'w', compression=ZIP_DEFLATED, compresslevel=9) as archive:
        for name, data in files.items():
            archive.writestr(name, data)
    with ZipFile(bundle) as archive:
        if archive.testzip() is not None or set(archive.namelist()) != set(files) or any(archive.read(n) != d for n, d in files.items()):
            raise ValueError('Installation ZIP did not match its input files')
    sums = vbf.with_name('SHA256SUMS.txt')
    sums.write_text(vbf_hash.decode('ascii') + f'{digest(bundle.read_bytes())}  {bundle.name}\n', encoding='ascii')
    return bundle, sums


def publish_artifacts(paths, output):
    # Keep the matching VBF, ZIP and hashes together if a replacement fails.
    backup = paths[0].parent / 'previous'
    backup.mkdir()
    for path in paths:
        dest = output / path.name
        if dest.exists():
            shutil.copy2(dest, backup / path.name)
    written = []
    try:
        for path in paths:
            dest = output / path.name
            os.replace(path, dest)
            written.append(dest)
    except OSError:
        for dest in reversed(written):
            previous = backup / dest.name
            if previous.exists():
                os.replace(previous, dest)
            else:
                dest.unlink()
        raise
    for dest in written:
        print(dest, flush=True)


def build_release(root, version, deploy, output, skip_build=False):
    source = read_version(root)
    version.validate()
    if (source.name, source.code) != (version.name, version.code):
        raise ValueError('Packaging version does not match the source')
    check_versions(root, source)
    config = read_app_conf(root / 'app.conf')
    notes = release_notes(root, source)
    if version.letter != source.letter:
        notes += f'\n本安装包使用 VBF 软件版本 {version.letter}。\n'
    subprocess.run([sys.executable, root / 'tools/release.py', 'check'], cwd=root, check=True)
    if not skip_build:
        subprocess.run([sys.executable, root / 'build.py'], cwd=root, check=True)
    package = root / 'out/package'
    if not (package / 'ManifestFile.ini').is_file():
        raise ValueError('Missing application build in out/package')
    output.mkdir(parents=True, exist_ok=True)
    # Stage the deployment and archive before replacing any usable local result.
    with tempfile.TemporaryDirectory(prefix='.release-', dir=output) as tmp:
        staging = Path(tmp)
        subprocess.run([sys.executable, deploy, 'pack', package, staging, '--part', PART,
                        '--sw-version', version.letter, '--app-version', version.name], cwd=root, check=True)
        generated = list(staging.glob('*.vbf'))
        if len(generated) != 1:
            raise ValueError('Expected one deployment VBF')
        vbf = staging / f'{Path(config["ViewProcess"]).stem}_v{version.name}.vbf'
        if generated[0] != vbf:
            generated[0].rename(vbf)
        subprocess.run([sys.executable, '-E', root / 'tools/verify_vbf.py', vbf, '--app-version', str(version.code),
                        '--package-id', config['PackageID'], '--sw-version', version.letter,
                        '--package-dir', package, '--deploy-vbf', deploy], cwd=root, check=True)
        bundle, sums = make_bundle(vbf, version, config, notes)
        publish_artifacts((vbf, bundle, sums), output)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--set-version', metavar='NAME', help='synchronize a new source version')
    parser.add_argument('--app-version', type=int, help='new numeric application version with --set-version')
    parser.add_argument('--sw-version', help='new VBF letter with --set-version, otherwise a packaging override')
    parser.add_argument('--summary', help='new app.conf summary with --set-version')
    parser.add_argument('--sync-only', action='store_true', help='synchronize version files without building')
    parser.add_argument('--skip-build', action='store_true', help='package the existing out/package from this version')
    parser.add_argument('--deploy-vbf', help='path to the SPAppstore deployment tool')
    parser.add_argument('--output', type=Path, help='artifact directory (default out/releases/<version>)')
    args = parser.parse_args()
    if args.set_version:
        if args.app_version is None or not args.sw_version:
            parser.error('--set-version also requires --app-version and --sw-version')
        synchronize(ROOT, Version(args.set_version, args.app_version, args.sw_version), args.summary)
    elif args.sync_only or args.app_version is not None or args.summary is not None:
        parser.error('Use --set-version to change source version metadata')
    if args.sync_only:
        return
    v = read_version()
    if args.sw_version:
        v = Version(v.name, v.code, args.sw_version)
    v.validate()
    output = args.output.resolve() if args.output else ROOT / 'out/releases' / v.name
    build_release(ROOT, v, deploy_tool(args.deploy_vbf, ROOT), output, args.skip_build)


if __name__ == '__main__':
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as e:
        sys.exit(str(e))
