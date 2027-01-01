"""Builds the ARM package. Needs the Python packages ziglang and PySide6. The package goes to
out/package. The last part makes a store repository of it, if repo-tool.py of
https://github.com/aaayd/SPAppstore-SampleRepo is in the folder next to this one."""
from pathlib import Path
import os, subprocess, sys, shutil, tempfile

root = Path(__file__).resolve().parent
os.chdir(root)
out = root / 'out'
out.mkdir(exist_ok=True)
os.environ.setdefault('ZIG_GLOBAL_CACHE_DIR', str(out / 'zig-cache'))
sys.dont_write_bytecode = True
from tools.app_config import read_app_conf
app = read_app_conf(root/'app.conf')
ihu = root/'ihu'
shared = root/'host'
sys.path.insert(0, str(ihu))
import toolchain

tc = toolchain.Ihu(str(ihu/'openihu'), str(out))
tc.imports('coredll', [ihu/'openihu/spec/coredll.spec', ihu/'coredll_auto.spec'])
tc.cxx_imports('qt', shared/'qt.imports')
from concurrent.futures import ThreadPoolExecutor
br = root/'third_party/bearssl'
flags = ['-I',str(br/'inc'),'-I',str(br/'src'),'-I',str(ihu/'libc'),'-w','-DBR_USE_WIN32_RAND=0','-DBR_USE_WIN32_TIME=0','-DBR_USE_UNIX_TIME=0',
         '-DBR_USE_URANDOM=0','-DBR_USE_GETENTROPY=0','-DBR_LE_UNALIGNED=0','-DBR_BE_UNALIGNED=0']
(out/'br').mkdir(exist_ok=True)
sources = [f for d in ('int','hash','kdf','mac','codec','symcipher','ec','rand','rsa') for f in sorted((br/'src'/d).glob('*.c'))]+[root/'src/crypto.c']
def compile_one(f):
    o = out/'br'/(f.stem+'.o')
    if not o.exists() or o.stat().st_mtime < f.stat().st_mtime:
        subprocess.check_call(tc.cc+tc.cflags+flags+['-c',str(f),'-o',str(o)])
    return str(o)
with ThreadPoolExecutor(8) as pool:
    objects = list(pool.map(compile_one, sources))
obj = str(out/'main.o')
# The WinCE toolchain has no stack probe; a large frame can skip its guard page.
stack_flags = ['-Wframe-larger-than=3900', '-Werror=frame-larger-than']
subprocess.check_call(tc.cxx + tc.cflags + tc.cxxflags +
                      stack_flags + ['-I', str(shared), '-I', str(br/'inc'), '-I', str(br/'src'),
                       '-I', str(ihu/'libc'), '-c', 'src/main.cpp', '-o', obj])
exe = tc.link(app['ViewProcess'],[obj]+objects,['coredll','qt'])
helper = str(out/'receiver.o')
subprocess.check_call(tc.cxx+tc.cflags+tc.cxxflags+stack_flags+['-Wall','-c','src/receiver.cpp','-o',helper])
helper = tc.link(app['SleepingService'],[helper]+objects,['coredll'])
tester = str(out/'bluetooth.o')
subprocess.check_call(tc.cxx+tc.cflags+tc.cxxflags+stack_flags+['-Wall','-c','src/bluetooth.cpp','-o',tester])
tester = tc.link(app['BluetoothProcess'],[tester],['coredll'])
sys.path.insert(0,str(root))
import icon
with tempfile.TemporaryDirectory(dir=out) as tmp:
    pkg = Path(tmp)
    shutil.copy(exe, pkg)
    shutil.copy(helper, pkg)
    shutil.copy(tester, pkg)
    for name in ['LICENSE','LICENSE-host.txt','LICENSE-sdk.txt','NOTICE.txt']:
        shutil.copy(name,pkg/(name if name.endswith('.txt') else name+'.txt'))
    shutil.copy(br/'LICENSE.txt',pkg/'LICENSE-bearssl.txt')
    (pkg/'qml').mkdir()
    for name in ['main.qml', 'problem.qml', 'devices.png']:
        shutil.copy(root/'qml'/name,pkg/'qml')
    if not icon.draw(106).save(str(pkg/'qml/logo.png')):            # 72 without the clear edge
        raise RuntimeError('logo')
    for name,size in [('icon',84),('app_pane',84),('mini',80),('tile',176)]:
        if not icon.draw(size).save(str(pkg/(name+'.png'))):
            raise RuntimeError(name)
    subprocess.check_call([sys.executable,root/'tools/ihu-manifest.py','app.conf',pkg])
    shutil.rmtree(out/'package', ignore_errors=True)
    shutil.copytree(pkg, out/'package')
    print('package:', out/'package')
    tool = root.parent/'SPAppstore-SampleRepo/repo-tool.py'
    if not tool.exists():
        sys.exit(0)
    repo = out/('repo-'+app['PackageID'])
    def run(action,*args):
        subprocess.check_call([sys.executable,tool,action,repo,*args])
    if not (repo/'spappstore.json').exists():
        run('init','--name',app['ApplicationName'])
    run('add',pkg,'--ihu','3.2')
    run('check')
