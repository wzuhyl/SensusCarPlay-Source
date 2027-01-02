# thumb.py <built tests/thumb.cpp> <work folder>: the PNG of JPEGs that Qt writes, against Qt's own scaling
import subprocess, sys, zlib
from PySide6.QtGui import QImage, QImageWriter, QColor, QPainter, QLinearGradient
from PySide6.QtCore import Qt
tool, work = sys.argv[1:3]
def cover(w, h, grey):
    i = QImage(w, h, QImage.Format_RGB32); p = QPainter(i); g = QLinearGradient(0, 0, w, h)
    for at, c in ((0, '#d02030'), (.5, '#20c060'), (1, '#2040e0')): g.setColorAt(at, QColor(c))
    p.fillRect(i.rect(), g); p.fillRect(w//4, h//5, w//3, h//4, QColor('#f8f0c0')); p.fillRect(w//2, h//2, w//4, h//3, QColor('#101010')); p.end()
    return i.convertToFormat(QImage.Format_Grayscale8) if grey else i
def make():
    n, known = map(int, subprocess.run([tool, a, b], capture_output=True, text=True, check=True).stdout.split()); raw = open(b, 'rb').read(); assert len(raw) == n < 20000
    at = 8; packed = b''                                                       # its sums, by another hand than ours
    while at < n:
        size = int.from_bytes(raw[at:at+4], 'big'); kind = raw[at+4:at+8]; body = raw[at+8:at+8+size]
        assert zlib.crc32(kind+body) == int.from_bytes(raw[at+8+size:at+12+size], 'big'); at += 12+size; packed += body if kind == b'IDAT' else b''
    assert kind == b'IEND' and len(zlib.decompress(packed)) == 72*289
    i = QImage(b); assert (i.width(), i.height()) == (72, 72) and i.hasAlphaChannel(); return i, known
a, b = f'{work}/thumb.jpg', f'{work}/thumb.png'
for w, h, grey, progressive, quality in ((600, 600, 0, 0, 95), (600, 600, 0, 1, 95), (601, 333, 0, 0, 60), (333, 601, 0, 1, 80), (640, 640, 1, 0, 90), (1280, 1280, 0, 1, 90), (160, 160, 0, 0, 90), (100, 100, 0, 0, 90), (300, 300, 0, 0, 80), (40, 40, 0, 0, 90), (1280, 9, 0, 0, 90)):
    big = cover(w, h, grey)
    o = QImageWriter(a, b'jpeg'); o.setQuality(quality); o.setProgressiveScanWrite(bool(progressive)); assert o.write(big)
    small, known = make(); assert known
    dw, dh = max(w*52//max(w, h), 1), max(h*52//max(w, h), 1); left, top = 72-dw, 8+(52-dh)//2
    want = QImage(a).convertToFormat(QImage.Format_RGB32).scaled(dw, dh, Qt.IgnoreAspectRatio, Qt.SmoothTransformation); total = count = 0
    for y in range(72):
        for x in range(72):
            s = small.pixelColor(x, y); inside = left <= x and top <= y < top+dh
            assert s.alpha() == (255 if inside else 0)
            if inside: c = want.pixelColor(x-left, y-top); total += abs(c.red()-s.red())+abs(c.green()-s.green())+abs(c.blue()-s.blue()); count += 3
    print(w, h, progressive, round(total/count, 2)); assert total/count < (14 if progressive or min(w, h) < 200 else 5)
for bad in (b'\xff\xd8\xff\xe0'+bytes(500), b'', b'\x89PNG'):
    open(a, 'wb').write(bad); empty, known = make(); assert not known and all(not empty.pixelColor(x, y).alpha() for x in range(72) for y in range(72))
print('OK')
