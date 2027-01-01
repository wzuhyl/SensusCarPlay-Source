"""Icons shown by the source tree and the store package must come from icon.py.

The pictures in the source tree (tile.png, qml/logo.png, qml/devices.png) used to
drift from what build.py generates, so the preview showed an old icon while the
installed package showed another one.  This checks the pixels, not the PNG bytes.
Run on Windows/macOS/Linux with PySide6:  python tests/icons.py [package folder]
"""
import os, sys
from pathlib import Path
os.environ.setdefault('QT_QPA_PLATFORM', 'offscreen')
base = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(base))
from PySide6.QtGui import QGuiApplication, QImage
import icon

app = QGuiApplication([])

def same(path, image):
    got = QImage(str(path))
    assert not got.isNull(), path
    want = image.convertToFormat(QImage.Format.Format_ARGB32_Premultiplied)
    got = got.convertToFormat(QImage.Format.Format_ARGB32_Premultiplied)
    assert got.size() == want.size(), (path, got.size(), want.size())
    assert got.constBits() == want.constBits(), path
    return True

assert same(base/'tile.png', icon.draw(176))
assert same(base/'qml/logo.png', icon.draw(106))
# qml/devices.png is drawn by icon.devices() as well
assert same(base/'qml/devices.png', icon.devices())
# src/icon.h embeds the 120 x 120 PNG that the iPhone's CarPlay icon uses
import re, tempfile
text = (base/'src/icon.h').read_text()
values = bytes(int(x) for x in re.findall(r'\d+', text.split('{', 1)[1].split('}', 1)[0]))
with tempfile.NamedTemporaryFile(suffix='.png', delete=False) as f:
    f.write(values)
    name = f.name
try:
    assert same(name, icon.car())
finally:
    os.unlink(name)

if len(sys.argv) == 2:
    package = Path(sys.argv[1])
    for name, size in [('icon', 84), ('app_pane', 84), ('mini', 80), ('tile', 176)]:
        assert same(package/f'{name}.png', icon.draw(size))
    assert same(package/'qml/logo.png', icon.draw(106))
    assert same(package/'qml/devices.png', icon.devices())
print('OK')
