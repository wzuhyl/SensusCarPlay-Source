"""Version synchronization and installation archive roundtrip without building ARM."""
from pathlib import Path
import hashlib
import os
import shutil
import sys
from tempfile import TemporaryDirectory
from unittest.mock import patch
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / 'tools'))
import build_release as release
from app_config import read_app_conf


def following(version):
    a, b = (ord(c) - ord('A') for c in version.letter)
    a, b = divmod(a * 26 + b + 1, 26)
    return release.Version(version.name + '-test', version.code + 1, chr(a + 65) + chr(b + 65))


def snapshot(root, files):
    return {name: (root / name).read_bytes() for name in files}


def versions():
    files = ('app.conf', 'tools/vbf-version.conf', 'README.md', 'docs/versioning.md', *release.VERSION_FILES)
    with TemporaryDirectory() as tmp:
        root = Path(tmp)
        for name in files:
            path = root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(ROOT / name, path)
        old = release.read_version(root)
        new = following(old)
        release.synchronize(root, new, 'Release packaging test')
        assert release.read_version(root) == new
        assert read_app_conf(root / 'app.conf')['Summary'] == 'Release packaging test'
        assert old.ledger_row() in (root / 'docs/versioning.md').read_text(encoding='utf-8')
        assert new.ledger_row() in (root / 'docs/versioning.md').read_text(encoding='utf-8')
        before = snapshot(root, files)
        release.synchronize(root, new, 'Release packaging test')
        assert snapshot(root, files) == before

        # A longer prerelease name with this version as its prefix is stale too.
        path = root / release.VERSION_FILES[0]
        path.write_bytes(before[release.VERSION_FILES[0]].replace(new.name.encode(), (new.name + '-extra').encode()))
        try:
            release.check_versions(root, new)
        except ValueError:
            pass
        else:
            raise AssertionError('A mismatched source version was accepted')
        path.write_bytes(before[release.VERSION_FILES[0]])

        try:
            release.synchronize(root, old)
        except ValueError:
            pass
        else:
            raise AssertionError('Version regression was accepted')
        assert snapshot(root, files) == before

        # A partial multi-file update must restore the previous source/version.
        original_write = release.atomic_write
        calls = 0

        def fail_once(path, data):
            nonlocal calls
            calls += 1
            if calls == 3:
                raise OSError('simulated write failure')
            original_write(path, data)

        with patch.object(release, 'atomic_write', fail_once):
            try:
                release.synchronize(root, following(new))
            except OSError:
                pass
            else:
                raise AssertionError('Expected the simulated partial write to fail')
        assert snapshot(root, files) == before


def bundle():
    version = release.read_version(ROOT)
    config = read_app_conf(ROOT / 'app.conf')
    notes = release.release_notes(ROOT, version)
    assert notes.startswith(version.name) and '\n## ' not in notes
    with TemporaryDirectory() as tmp:
        vbf = Path(tmp) / f'VoCarplay_v{version.name}.vbf'
        vbf.write_bytes(b'deployment test\0' * 100)
        archive, sums = release.make_bundle(vbf, version, config, notes)
        expected = hashlib.sha256(vbf.read_bytes()).hexdigest()
        with ZipFile(archive) as z:
            assert set(z.namelist()) == {vbf.name, 'VBF_SHA256.txt', '安装与回滚必读.txt', '更新说明.txt'}
            assert z.read(vbf.name) == vbf.read_bytes()
            assert z.read('VBF_SHA256.txt').decode() == f'{expected}  {vbf.name}\n'
            assert version.name in z.read('安装与回滚必读.txt').decode()
            assert z.read('更新说明.txt').decode() == notes
        assert sums.read_text().splitlines() == [f'{expected}  {vbf.name}',
            f'{hashlib.sha256(archive.read_bytes()).hexdigest()}  {archive.name}']


def publication():
    with TemporaryDirectory() as tmp:
        output = Path(tmp)
        staging = output / 'staging'
        staging.mkdir()
        paths = tuple(staging / name for name in ('test.vbf', 'test.zip', 'SHA256SUMS.txt'))
        for path in paths:
            path.write_bytes(b'new')
        # Simulate failure after replacing both an existing and a new artifact.
        (output / paths[0].name).write_bytes(b'old vbf')
        (output / paths[2].name).write_bytes(b'old checksums')
        real_replace = os.replace

        def fail_sums(src, dest):
            if src == paths[2]:
                raise PermissionError('simulated locked checksums')
            real_replace(src, dest)

        with patch.object(release.os, 'replace', fail_sums):
            try:
                release.publish_artifacts(paths, output)
            except PermissionError:
                pass
            else:
                raise AssertionError('Expected failed artifact publication')
        assert (output / paths[0].name).read_bytes() == b'old vbf'
        assert not (output / paths[1].name).exists()
        assert (output / paths[2].name).read_bytes() == b'old checksums'


versions()
bundle()
publication()
print('Release version synchronization, rollback and verified ZIP: OK')
