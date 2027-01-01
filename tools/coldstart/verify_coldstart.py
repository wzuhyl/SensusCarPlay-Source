#!/usr/bin/env python3
"""Verify a cold-start installer VBF built by build_coldstart.py.

Checks, independently of the builder:
  - outer/inner VBF 2.5 headers and part number 31494215
  - every block frame's CRC16 and the header's CRC32 of the body
  - LZSS 0x10 streams decompress; descriptor Z/L/C/a/l/i are consistent
  - the payload zip extracts and its ManifestFile.ini is the expected app

Usage: verify_coldstart.py <file.vbf> [--package-id ID] [--app-version N]
The expected package and version default to app.conf.
"""
import argparse
import binascii
import io
from pathlib import Path
import re
import struct
import sys
import zipfile
import zlib
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from app_config import read_app_conf


class Bits:
    def __init__(self):
        self.acc = 0
        self.nb = 0
        self.out = bytearray()

    def put(self, value, n):
        self.acc = (self.acc << n) | (value & ((1 << n) - 1))
        self.nb += n
        while self.nb >= 8:
            self.out.append((self.acc >> (self.nb - 8)) & 0xFF)
            self.nb -= 8
            self.acc &= (1 << self.nb) - 1

    def done(self):
        if self.nb:
            self.out.append((self.acc << (8 - self.nb)) & 0xFF)
        return bytes(self.out)


def lzss_decompress(d):
    win, r, out = bytearray(1024), 1, bytearray()
    pos, nbits = 0, len(d) * 8

    def bits(p, n):
        i = p >> 3
        v = int.from_bytes(d[i:i + 3].ljust(3, b"\0"), "big")
        return (v >> (24 - (p & 7) - n)) & ((1 << n) - 1)
    while pos + 9 <= nbits:
        if bits(pos, 1):
            c = bits(pos + 1, 8)
            pos += 9
            out.append(c)
            win[r] = c
            r = (r + 1) & 1023
        else:
            if pos + 11 > nbits:
                break
            i = bits(pos + 1, 10)
            if i == 0:
                break
            if pos + 15 > nbits:
                raise ValueError("truncated LZSS stream")
            n = bits(pos + 11, 4) + 2
            pos += 15
            for k in range(n):
                c = win[(i + k) & 1023]
                out.append(c)
                win[r] = c
                r = (r + 1) & 1023
    return bytes(out)


def main():
    config = read_app_conf()
    ap = argparse.ArgumentParser()
    ap.add_argument("vbf")
    ap.add_argument("--package-id", default=config['PackageID'])
    ap.add_argument("--app-version", default=config['Version'])
    a = ap.parse_args()
    b = open(a.vbf, "rb").read()
    m = re.search(rb"file_checksum = 0x([0-9A-Fa-f]{8});\r\n}", b)
    hl = m.end()
    outer = b[:hl].decode("latin-1")
    body = b[hl:]
    cks = int(re.search(r'file_checksum = 0x([0-9A-Fa-f]{8})', outer).group(1), 16)
    assert cks == (zlib.crc32(body) & 0xFFFFFFFF), "outer CRC32 mismatch"
    part = re.search(r'sw_part_number = "(\d+)"', outer).group(1)
    ver = re.search(r'sw_version = "(..)"', outer).group(1)
    assert part == "31494215", "part number %s" % part
    print("outer header %d bytes, part %s, version %s, crc32 ok" % (hl, part, ver))
    blocks, p = [], 0
    while p < len(body):
        addr, ln = struct.unpack(">II", body[p:p + 8])
        stored = body[p + 8:p + 8 + ln]
        crc = struct.unpack(">H", body[p + 8 + ln:p + 10 + ln])[0]
        raw = lzss_decompress(stored)
        assert binascii.crc_hqx(raw, 0xFFFF) == crc, "block %d CRC16 mismatch" % len(blocks)
        blocks.append((p + hl, addr, stored, raw))
        p += 10 + ln
    assert p == len(body)
    print("blocks: %d; compressed streams and CRC16 ok" % len(blocks))
    inner = blocks[0][3].decode("latin-1")
    assert inner.endswith("}"), "inner header end"
    iver = re.search(r'sw_version = "(..)"', inner).group(1)
    ipart = re.search(r'sw_part_number = "(\d+)"', inner).group(1)
    assert ipart == "31494215" and iver == ver, "inner header mismatch"
    rows = re.findall(r'"([^"]*)"', re.search(r"description = \{\r\n(.*?)\r\n    \};", inner, re.S).group(1))
    assert rows[0] == "SPA_APPLICATION"
    fields = "".join(rows[1:])
    fm = re.search(r"M=(\d+),Z=([0-9A-F]{8}),W=001,V=([0-9A-F]{12})", fields)
    assert fm and int(fm.group(1)) == 4
    assert int(fm.group(2), 16) == sum(len(x[3]) for x in blocks[1:]), "Z mismatch"
    mods = re.findall(r"S=[0-9A-F]{2},N=[0-9A-F]{8},B=[^,]*,L=[0-9A-F]{8},A=[0-9A-F]{8},C=[0-9A-F]{8},P=[^,]*", fields)
    assert len(mods) == 4, "modules found: %d" % len(mods)
    fentries = re.findall(r"F=([^,]+),a=([0-9A-F]{8}),l=([0-9A-F]{8}),i=([0-9A-F]{8})", fields)
    assert len(fentries) == 4, "file entries: %d" % len(fentries)
    for i, (name, ahex, lhex, ihex) in enumerate(fentries):
        at, ln = int(ahex, 16), int(lhex, 16)
        assert int(ihex, 16) == i
        raw = blocks[i + 1][3]
        assert len(raw) == ln, "%s length" % name
        # file offsets as the car's downloader computes them: the descriptor
        # block counts with its unpacked size, every later block with its stored size
        if i == 0:
            expect = hl + 10 + len(blocks[0][3]) + 8
        else:
            expect = prev_at + len(blocks[i][2]) + 10
        assert at == expect, "%s offset %08X != %08X" % (name, at, expect)
        prev_at = at
        L = int(re.search(r"L=([0-9A-F]{8})", mods[i]).group(1), 16)
        C = int(re.search(r"C=([0-9A-F]{8})", mods[i]).group(1), 16)
        assert L == ln and C == (zlib.crc32(raw) & 0xFFFFFFFF), "%s module L/C" % name
        print("  %-24s offset %08X  length %6d  c=%08X" % (name, at, ln, C))
    zipdata = blocks[2][3]
    z = zipfile.ZipFile(io.BytesIO(zipdata))
    assert z.testzip() is None, "zip CRC error"
    names = z.namelist()
    mf = z.read("ManifestFile.ini")
    t = mf.decode("utf-16") if mf[:2] in (b"\xff\xfe", b"\xfe\xff") else mf.decode("latin-1")
    pid = re.search(r"PackageID\s*=\s*(\S+)", t).group(1)
    av = re.search(r"ApplicationVersion\s*=\s*(\d+)", t).group(1)
    exe = re.search(r"ViewProcessName\s*=\s*(\S+)", t).group(1).strip('"')
    assert pid.lower() == a.package_id.lower(), "PackageID %s" % pid
    assert fentries[1][0].lower() == (pid + '.zip').lower(), "ZIP destination does not match PackageID"
    assert av == a.app_version, "ApplicationVersion %s" % av
    import json
    info = json.loads(z.read("store.json").decode("utf-8"))
    vn = info.get("version", "")
    print("zip: %d files, PackageID %s, ApplicationVersion %s, VersionName %s, %s" % (len(names), pid, av, vn, exe))
    for req in ("ManifestFile.ini", exe, "qml/main.qml", "store.json"):
        assert req in names, "zip missing %s" % req
    print("OK: %s (%d bytes)" % (a.vbf, len(b)))


if __name__ == "__main__":
    main()
