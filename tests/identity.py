"""Check that a fork build, its runtime names and its store catalog agree."""
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(root / 'tools'))
from app_config import read_app_conf

config = read_app_conf()
header = (root / 'src/appid.h').read_text(encoding='utf-8')
defines = dict(re.findall(r'^#define (APP_NAME|APP_PREFIX|APP_ID) "([^"]+)"$', header, re.M))
assert config['ApplicationName'] == defines['APP_NAME']
assert config['PackageID'] == defines['APP_ID']
assert f'APP_ARBITER_ID L"{config["PackageID"].lower()}"' in header
assert config['PackageID'] not in ('0x000000E9', '0x000000EA', '0x000000C1')
assert config['PartNumber'] != '99000233AA'
prefix = defines['APP_PREFIX']
assert config['ViewProcess'] == f'{prefix}.exe'
assert config['SleepingService'] == f'{prefix}Receiver.exe'
assert config['BluetoothProcess'] == f'{prefix}Bluetooth.exe'
catalog = json.loads((root / 'spappstore.json').read_text(encoding='utf-8'))
assert catalog['name'] == config['ApplicationName']
assert all(app['id'].upper() == config['PackageID'].upper() for app in catalog['apps'])


def check(folder):
    manifest = (folder / 'ManifestFile.ini').read_text(encoding='utf-16')
    assert f'PackageID = {config["PackageID"]}' in manifest
    assert f'ApplicationName = "{config["ApplicationName"]}"' in manifest
    assert f'PartNumber = "{config["PartNumber"]}"' in manifest
    assert f'ApplicationVersion = {config["Version"]}' in manifest
    assert f'BuildVersion = "v{config["VersionName"]}"' in manifest
    assert f'ViewProcessName = "{config["ViewProcess"]}"' in manifest
    assert f';erviceProcessName1 = "{config["SleepingService"]}"' in manifest
    assert not re.search(r'^ServiceProcessName[0-9]+\s*=', manifest, re.M)
    expected = {config[key] for key in ('ViewProcess', 'SleepingService', 'BluetoothProcess')}
    assert {p.name for p in folder.glob('*.exe') if p.is_file()} == expected
    assert json.loads((folder/'store.json').read_text(encoding='utf-8'))['version'] == config['VersionName']


if len(sys.argv) == 2:
    check(Path(sys.argv[1]))
else:
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        for name in ('ViewProcess', 'SleepingService', 'BluetoothProcess'):
            (folder / config[name]).touch()
        for name in ('app_pane.png', 'icon.png', 'mini.png', 'tile.png'):
            (folder / name).touch()
        subprocess.run([sys.executable, root/'tools/ihu-manifest.py', root/'app.conf', folder], check=True)
        check(folder)
print('OK')
