#!/usr/bin/env python3
"""Build a cold-start (no Homebrew) installer VBF using the ZIP's own PackageID.

The car only installs third-party apps without Homebrew through an official
software-update slot.  We borrow the "SpeechDB" software part 31494215 (the
same wrapper the open-sense App Store uses): a VBF 2.5 EXE file holding
  - SpeechDB_Image   (512 B)                         -> /HDD?/...
  - HDD7\\apl\\0x<PackageID>.zip  (our app zip)        -> HDD7\\apl\\
  - HDD7\\apl\\0x5A5A0004.dat      (22 B, placeholder)
  - SD\\VERSION\\SPEECH\\V02_spDB.ver (115 B)
After the unit's own "software update" finishes and the car is powered off
and cold-booted, the IHU loads the zip from HDD7\\apl\\ and installs the app.

Usage:
  build_coldstart.py --template <31494215 wrapper vbf> --zip <package zip>
                     --version HZ --out <out.vbf> [--name SensusCar_0.14.6-alpha]

The template is any working 31494215 wrapper VBF (e.g. the App Store's
AppStore_v18.vbf).  Only the payload zip and the payload file name / version
letters are changed; everything else in the descriptor is kept as the car
has accepted it.  The payload blocks are stored with LZSS "literal" streams
(valid 0x10 streams the unit's decompressor reads); the result is larger than
a greedily compressed one but the format is identical.
"""
import argparse
import binascii
import io
import os
import re
import struct
import sys
import zipfile
import zlib

PART = "31494215"
TEMPLATE_OUTER_VERSION = "GI"     # version in the App Store wrapper we know
TEMPLATE_FILES = ["HDD_P0_PBR.img", "0x5A000003.zip", "0x5A5A0004.dat", "V02_spDB.ver"]


# ---------------------------------------------------------------- LZSS 0x10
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


def lzss_compress_literals(data):
    w = Bits()
    for c in data:
        w.put(1, 1)
        w.put(c, 8)
    w.put(0, 1)
    w.put(0, 10)                       # end marker: flag 0 + index 0
    return w.done()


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


# ---------------------------------------------------------------- VBF pieces
def header_text(part, version, checksum, description=""):
    return ("vbf_version = 2.5;\r\nheader {\r\n" + description +
            '    sw_part_number = "%s";\r\n    sw_version = "%s";\r\n    sw_part_type = EXE;\r\n'
            "    data_format_identifier = 0x10;\r\n    ecu_address = 0x1201;\r\n"
            "    file_checksum = 0x%08X;\r\n}" % (part, version, checksum))


def frame(addr, stored, raw):
    return struct.pack(">II", addr, len(stored)) + stored + struct.pack(">H", binascii.crc_hqx(raw, 0xFFFF))


def header_len(b):
    m = re.search(rb"file_checksum = 0x[0-9A-Fa-f]{8};\r\n}", b)
    if not m:
        sys.exit("bad template: no header end")
    return m.end()


def read_blocks(b, off):
    """[(addr, stored, raw)] of a VBF"""
    out = []
    p = off
    while p < len(b):
        addr, ln = struct.unpack(">II", b[p:p + 8])
        stored = b[p + 8:p + 8 + ln]
        crc = struct.unpack(">H", b[p + 8 + ln:p + 10 + ln])[0]
        if p + 10 + ln > len(b):
            sys.exit("bad template: truncated block")
        raw = lzss_decompress(stored)
        if binascii.crc_hqx(raw, 0xFFFF) != crc:
            sys.exit("bad template: block CRC16 mismatch")
        out.append((addr, stored, raw))
        p += 10 + ln
    return out


def parse_description(inner_text):
    m = re.search(r"    description = \{\r\n(.*?)\r\n    \};\r\n", inner_text, re.S)
    rows = re.findall(r'"([^"]*)"', m.group(1))
    if rows[0] != "SPA_APPLICATION":
        sys.exit("bad template: description head is %r" % rows[0])
    return "".join(rows[1:])


def split_rows(fields):
    return ["SPA_APPLICATION"] + [fields[i:i + 72] for i in range(0, len(fields), 72)]


def inner_text(rows, version):
    desc = "    description = {\r\n" + ",\r\n".join('        "%s"' % r for r in rows) + "\r\n    };\r\n"
    return header_text(PART, version, 0, desc)


def digest(data):
    return zlib.crc32(data) & 0xFFFFFFFF


# ---------------------------------------------------------------- parsing fields
def parse_fields(fields):
    """returns dict(name -> value) in order plus the list of F entries"""
    f = {}
    for kv in fields.split(","):
        if "=" not in kv:
            continue
        k, v = kv.split("=", 1)
        f.setdefault(k, v)
        f.setdefault(k + "#", []).append(v)
    return f


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--template", required=True)
    ap.add_argument("--zip", required=True)
    ap.add_argument("--version", required=True, help="two uppercase letters, e.g. HZ")
    ap.add_argument("--out", required=True)
    ap.add_argument("--name", default="SensusBridge", help="app name used in the output name")
    ap.add_argument("--app-version", default="0.14.6-alpha")
    a = ap.parse_args()

    if not re.fullmatch(r"[A-Z]{2}", a.version):
        sys.exit("--version must be two uppercase letters")
    if a.version <= TEMPLATE_OUTER_VERSION:
        sys.exit("--version must be higher than the template's %s" % TEMPLATE_OUTER_VERSION)

    tpl = open(a.template, "rb").read()
    tpl_hl = header_len(tpl)
    blocks = read_blocks(tpl, tpl_hl)
    if len(blocks) != 5:
        sys.exit("template should have 5 blocks, has %d" % len(blocks))
    inner = blocks[0][2].decode("latin-1")
    fields = parse_description(inner)
    payloads = [b[2] for b in blocks[1:]]
    # names come from the template's F entries
    names = re.findall(r",F=([^,]+),", fields)
    if len(names) != 4:
        sys.exit("template should name 4 files: %r" % names)
    ziptext = open(a.zip, "rb").read()
    with zipfile.ZipFile(io.BytesIO(ziptext)) as package:
        manifest = package.read('ManifestFile.ini')
    text = manifest.decode('utf-16') if manifest[:2] in (b'\xff\xfe', b'\xfe\xff') else manifest.decode('latin-1')
    ident = re.search(r'^PackageID\s*=\s*(0x[0-9A-Fa-f]+)', text, re.M)
    if not ident or not 0x50 <= int(ident[1], 16) <= 0xff:
        sys.exit('package ZIP has no supported PackageID')
    new_payloads = [payloads[0], ziptext, payloads[2], payloads[3]]
    zipname = "0x%08X.zip" % int(ident[1], 16)
    # ---- build descriptor
    m = re.match(r"(M=04,Z=[0-9A-F]{8},W=001,V=[0-9A-F]{12})", fields)
    if not m:
        sys.exit("template has unexpected descriptor head: %r" % fields[:80])
    head = m.group(1)
    mods = re.findall(r",(S=[0-9A-F]{2},N=[0-9A-F]{8},B=[^,]*,L=[0-9A-F]{8},A=[0-9A-F]{8},C=[0-9A-F]{8},P=[^,]*)", fields)
    if len(mods) != 4:
        sys.exit("template should have 4 modules: %d" % len(mods))
    new_mods = []
    for i, mm in enumerate(mods):
        new_mods.append(re.sub(r"L=[0-9A-F]{8}", "L=%08X" % len(new_payloads[i]), mm))
        new_mods[-1] = re.sub(r"C=[0-9A-F]{8}", "C=%08X" % digest(new_payloads[i]), new_mods[-1])
    new_head = re.sub(r"Z=[0-9A-F]{8}", "Z=%08X" % sum(len(p) for p in new_payloads), head)
    # final block offsets
    z = sum(len(p) for p in new_payloads)
    stored = [lzss_compress_literals(p) for p in new_payloads]
    # descriptor length only depends on fixed-width fields and module paths; zip name is same length as template name
    assert len(zipname) == len(names[1]), (zipname, names[1])
    # first pass inner (offsets placeholder) to get its length
    tmp_fields = (new_head + "".join("," + x for x in new_mods) + "".join(
        ",F=%s,a=%08X,l=%08X,i=%08X" % (zipname if i == 1 else names[i], 0, len(new_payloads[i]), i) for i in range(4)))
    tmp_inner = inner_text(split_rows(tmp_fields), a.version).encode("latin-1")
    pos = len(header_text(PART, a.version, 0)) + 10 + len(tmp_inner) + 8
    a_offs = []
    for s in stored:
        a_offs.append(pos)
        pos += len(s) + 10
    new_fields = (new_head + "".join("," + x for x in new_mods) + "".join(
        ",F=%s,a=%08X,l=%08X,i=%08X" % (zipname if i == 1 else names[i], a_offs[i], len(new_payloads[i]), i) for i in range(4)))
    new_inner = inner_text(split_rows(new_fields), a.version).encode("latin-1")
    if len(new_inner) != len(tmp_inner):
        sys.exit("inner length changed between passes")
    body = frame(0, lzss_compress_literals(new_inner), new_inner)
    for i in range(4):
        body += frame(0, stored[i], new_payloads[i])
    outer = header_text(PART, a.version, digest(body)).encode("latin-1")
    if len(outer) != tpl_hl:
        sys.exit("outer header length changed: %d vs %d" % (len(outer), tpl_hl))
    vbf = outer + body
    open(a.out, "wb").write(vbf)
    print("template header %d bytes; inner %d bytes; blocks %d" % (tpl_hl, len(new_inner), 5))
    print("wrote %s: %d bytes; payload zip %d bytes; letters %s" % (a.out, len(vbf), len(ziptext), a.version))
    print("file offsets: " + " ".join("%08X" % x for x in a_offs))


if __name__ == "__main__":
    main()
