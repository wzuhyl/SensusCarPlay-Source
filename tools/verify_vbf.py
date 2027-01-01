# -*- coding: utf-8 -*-
"""检查部署型 VBF 的格式、应用清单、图标与 ARM PE，按 Homebrew 自带 reader（core/util/vbf.c）的视角校验。

用法:
  python tools/verify_vbf.py <file.vbf> [--app-version N] [--package-id ID] [--deploy-vbf PATH]
                                    [--package-dir PATH] [--sw-version XX]

需要 SPAppstore 的 deploy-vbf.py；默认在旧工作区 SPAppstore/tools 下寻找，
也可用 --deploy-vbf 或环境变量 SENSUS_DEPLOY_VBF 指定。
"""
import argparse
import importlib.util
import ntpath
import os
from pathlib import Path
import re
import struct
import sys
from app_config import read_app_conf

OLD = os.environ.get("SENSUS_OLD_WORKSPACE", r"C:\Users\lusuallen\.agents-anywhere\workspaces\2026-12-26\de6ccfc0")


def in_app(folder, name):
    full = folder + "\\" + name
    seg, p = [], 0
    while p < len(full):
        while p < len(full) and full[p] in "\\/":
            p += 1
        if p >= len(full):
            break
        s = p
        while p < len(full) and full[p] not in "\\/":
            p += 1
        part = full[s:p]
        if part == ".":
            continue
        if part == "..":
            if seg:
                seg.pop()
            continue
        seg.append(part)
    if len(seg) < 5 or seg[0].upper() != "HDD3" or seg[1].upper() != "QT":
        return None
    if not seg[2].upper().startswith("0X") or len(seg[2]) != 10:
        return None
    try:
        pid = int(seg[2], 16)
    except ValueError:
        return None
    if len(seg) > 6 and seg[2].upper() == "0X000000C1" and seg[3].upper() == "DATA" and seg[4].upper() == "UPDATE" and seg[5].upper() == "APP":
        at = 6
    elif seg[3].upper() != "APP":
        return None
    else:
        at = 4
    return "/".join(seg[at:]), pid


def runs_here(data):
    if data[:2] != b"MZ":
        return False
    at = struct.unpack_from("<I", data, 60)[0]
    if at >= 0x100000 or data[at:at + 4] != b"PE\0\0":
        return False
    cpu = struct.unpack_from("<H", data, at + 4)[0]
    return cpu in (0x1C0, 0x1C2, 0x1C4)


def main():
    config = read_app_conf()
    ap = argparse.ArgumentParser()
    ap.add_argument("vbf")
    ap.add_argument("--package-id", type=lambda value: int(value, 0), default=int(config['PackageID'], 0))
    ap.add_argument("--view-process", help="历史安装包的 ViewProcessName")
    ap.add_argument("--app-version", help="期望的 ApplicationVersion（默认只打印不校验）")
    ap.add_argument("--package-dir", type=Path, help="核对部署目的路径及本次构建的每个文件")
    ap.add_argument("--sw-version", help="校验部署零件号、格式与软件版本字母")
    ap.add_argument("--deploy-vbf", default=os.environ.get("SENSUS_DEPLOY_VBF", os.path.join(OLD, "SPAppstore", "tools", "deploy-vbf.py")))
    a = ap.parse_args()

    spec = importlib.util.spec_from_file_location("dv", a.deploy_vbf)
    dv = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(dv)

    raw = open(a.vbf, "rb").read()
    hdr, fields, mods, payload = dv.check(raw)
    print("VBF: %s (%d bytes)" % (os.path.basename(a.vbf), len(raw)))
    header = {}
    for k in ("sw_part_number", "sw_version", "sw_part_type", "data_format_identifier", "ecu_address"):
        m = re.search(k + r"\s*=\s*([^;]+);", hdr)
        print("  %-24s %s" % (k, m.group(1).strip() if m else "-"))
        if m:
            header[k] = m.group(1).strip().strip('"')
    if a.sw_version:
        assert header == {
            'sw_part_number': '31667039', 'sw_version': a.sw_version, 'sw_part_type': 'EXE',
            'data_format_identifier': '0x10', 'ecu_address': '0x1201',
        }, header
    print("  modules:", [(m["P"], len(m["files"])) for m in mods])

    app, destinations = {}, {}
    it = iter(payload)
    for m in mods:
        for fname, _a, _l in m["files"]:
            data = next(it)
            dest = ntpath.normpath('\\' + m['P'] + '\\' + fname).casefold()
            assert dest not in destinations, "duplicate deployment destination " + dest
            destinations[dest] = data
            r = in_app(m["P"], fname)
            if r:
                rel, pid = r
                print("  app  0x%08X  %s" % (pid, rel))
                assert rel not in app, "duplicate app entry " + rel
                app[rel] = data
            else:
                print("  skip           %s" % fname)
    ids = set(pid for pid in [in_app(m["P"], f[0])[1] if in_app(m["P"], f[0]) else None for m in mods for f in m["files"]] if pid)
    assert ids == {a.package_id}, ids

    print("app entries: %d" % len(app))
    mf = app["ManifestFile.ini"]
    t = mf.decode("utf-16") if mf[:2] in (b"\xff\xfe", b"\xfe\xff") else mf.decode("latin-1")

    def get(key):
        m = re.search(r'^[ \t]*%s[ \t]*=[ \t]*"?([^"\r\n;]*)"?' % key, t, re.M)
        return m.group(1).strip() if m else ""

    pid = int(get("PackageID"), 16)
    print("  PackageID=%#010x name=%s version=%s view=%s build=%s" % (
        pid, get("ApplicationName"), get("ApplicationVersion"), get("ViewProcessName"),
        re.search(r'BuildVersion\s*=\s*"([^"]+)"', t).group(1) if re.search(r'BuildVersion\s*=\s*"([^"]+)"', t) else ""))
    assert pid == a.package_id
    expected_view = a.view_process
    if pid == int(config['PackageID'], 0):
        assert get("ApplicationName") == config['ApplicationName']
        assert get("PartNumber") == config['PartNumber']
        expected_view = config['ViewProcess']
        for key in ('SleepingService', 'BluetoothProcess'):
            assert config[key] in app and runs_here(app[config[key]]), config[key] + " is missing or is not an ARM PE"
    if expected_view:
        assert get("ViewProcessName") == expected_view
    assert get("ViewProcessName") in app, "view exe missing from VBF"
    assert get("IconPath") in app and get("IconPathOTA") in app, "icons missing"
    assert runs_here(app[get("ViewProcessName")]), "view exe is not an ARM PE"
    for f in (get("IconPath"), get("IconPathOTA")):
        d = app[f]
        assert d[:8] == b"\x89PNG\r\n\x1a\n", f + " is not PNG"
        print("  PNG %s %dx%d" % (f, struct.unpack(">II", d[16:24])[0], struct.unpack(">II", d[16:24])[1]))
    for k in ("ManifestFile.ini", "icon.png", "tile_icon.png", "app_pane.png"):
        print("  look PARTS %-18s %s" % (k, "found" if k in app else "-"))
    assert "ManifestFile.ini" in app and "icon.png" in app and "app_pane.png" in app
    if a.app_version:
        assert get("ApplicationVersion") == str(a.app_version), "ApplicationVersion %s != %s" % (get("ApplicationVersion"), a.app_version)
    if a.package_dir:
        built = {p.relative_to(a.package_dir).as_posix(): p.read_bytes()
                 for p in a.package_dir.rglob('*') if p.is_file()}
        assert app == built, "the VBF app files differ from the build"
        assert get('ApplicationVersion') == config['Version']
        assert get('BuildVersion') == 'v' + config['VersionName']
        base = '\\HDD3\\Qt\\0x%08X' % pid
        expected = {ntpath.normpath(base + '\\app\\' + rel).casefold(): data
                    for rel, data in built.items()}
        expected[(base + '\\data\\placeholder.txt').casefold()] = (
            'Keeps \\HDD3\\Qt\\0x%08X\\data in place.' % pid).encode()
        for kind, key in (('APPICON', 'IconPath'), ('OTAICON', 'IconPathOTA')):
            expected[('\\SD\\Qt\\%s\\0x%08X001.png' % (kind, pid)).casefold()] = built[get(key)]
        assert destinations == expected, "the VBF contains unexpected files, destinations or data"
        print("  all files and deployment destinations match the build")
    assert "ServiceProcessName" not in t
    for rel in app:
        assert rel and not rel.startswith("/") and "\\" not in rel and ".." not in rel.split("/") and ":" not in rel and len(rel) <= 180, rel
    print("OK: Homebrew would see app 0x%08X %s, %d files, manifest/icon/view all valid" % (pid, get("ApplicationName"), len(app)))


if __name__ == "__main__":
    main()
