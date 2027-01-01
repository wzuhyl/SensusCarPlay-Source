"""Generate the launcher icons and the static device illustration for Qt Quick 2.0."""
from pathlib import Path
from PySide6.QtCore import QBuffer, QIODevice, QPointF, QRectF, Qt
from PySide6.QtGui import QColor, QImage, QLinearGradient, QPainter, QPainterPath, QPen, QRadialGradient


def gradient(x, y, w, h, *colors):
    brush = QLinearGradient(x, y, x+w, y+h)
    for i, color in enumerate(colors):
        brush.setColorAt(i/(len(colors)-1), QColor(color))
    return brush


def rounded(p, x, y, w, h, radius, brush):
    p.setBrush(QColor(brush) if isinstance(brush, str) else brush)
    p.drawRoundedRect(QRectF(x, y, w, h), radius, radius)


def wallpaper(p, x, y, w, h, radius):
    p.save()
    frame = QPainterPath()
    frame.addRoundedRect(QRectF(x, y, w, h), radius, radius)
    p.setClipPath(frame)
    p.translate(x, y)
    p.scale(w/100, h/100)
    p.fillRect(QRectF(0, 0, 100, 100), gradient(0, 0, 100, 100, '#1d5055', '#10333c', '#091c29'))
    light = QRadialGradient(QPointF(77, 10), 87)
    light.setColorAt(0, QColor('#8045a89d'))
    light.setColorAt(1, QColor('#0045a89d'))
    p.fillRect(QRectF(0, 0, 100, 100), light)
    p.restore()


def mark(p, x, y, scale):
    """Two V-shaped road lines and a round destination form the VoCarplay mark."""
    p.save()
    p.translate(x, y)
    p.scale(scale, scale)
    outer = QPainterPath(QPointF(-30, -22))
    outer.lineTo(-4, 22)
    outer.quadTo(0, 29, 4, 22)
    outer.lineTo(30, -22)
    inner = QPainterPath(QPointF(-15, -22))
    inner.lineTo(-2.5, -1)
    inner.quadTo(0, 3, 2.5, -1)
    inner.lineTo(15, -22)
    p.strokePath(outer, QPen(QColor('#f0fbfa'), 10, Qt.PenStyle.SolidLine, Qt.PenCapStyle.RoundCap, Qt.PenJoinStyle.RoundJoin))
    p.strokePath(inner, QPen(QColor('#6cebd1'), 8, Qt.PenStyle.SolidLine, Qt.PenCapStyle.RoundCap, Qt.PenJoinStyle.RoundJoin))
    p.setPen(QPen(QColor('#6cebd1'), 3))
    p.setBrush(Qt.BrushStyle.NoBrush)
    p.drawEllipse(QPointF(0, -22), 3.5, 3.5)
    p.restore()


def artwork(p, radius):
    wallpaper(p, 0, 0, 100, 100, radius)
    mark(p, 50, 50, 1)


def canvas(w, h):
    image = QImage(w, h, QImage.Format.Format_ARGB32_Premultiplied)
    image.fill(0)
    p = QPainter(image)
    p.setRenderHint(QPainter.RenderHint.Antialiasing)
    p.setPen(Qt.PenStyle.NoPen)
    return image, p


def car():
    # For the iPhone's screen, which rounds the corners itself.
    image, p = canvas(720, 720)
    p.scale(7.2, 7.2)
    artwork(p, 0)
    p.end()
    return image.scaled(120, 120, Qt.AspectRatioMode.IgnoreAspectRatio, Qt.TransformationMode.SmoothTransformation)


def draw(size):
    # The head unit expects 120 visible pixels in a 176 pixel tile.
    image, p = canvas(1056, 1056)
    p.translate(168, 168)
    p.scale(7.2, 7.2)
    artwork(p, 24)
    p.end()
    return image.scaled(size, size, Qt.AspectRatioMode.IgnoreAspectRatio, Qt.TransformationMode.SmoothTransformation)


def devices():
    image, p = canvas(1680, 1040)
    p.scale(4, 4)
    for x, y, w, h, r in [(4, 6, 364, 226, 31), (298, 48, 115, 208, 26)]:
        rounded(p, x, y, w, h, r, gradient(x, y, w, h, '#aabad5', '#343749', '#777f96', '#30364b'))
        rounded(p, x+2, y+2, w-4, h-4, r-2, '#0b0c12')
        wallpaper(p, x+9, y+9, w-18, h-18, r-9)
    mark(p, 165, 119, 1.65)
    mark(p, 355, 149, 0.78)
    rounded(p, 335, 62, 41, 11, 6, '#050508')
    rounded(p, 334, 238, 43, 3, 1.5, 'white')
    p.end()
    return image.scaled(420, 260, Qt.AspectRatioMode.IgnoreAspectRatio, Qt.TransformationMode.SmoothTransformation)


if __name__ == '__main__':
    folder = Path(__file__).resolve().parent/'qml'
    for path, image in [(folder/'logo.png', draw(106)), (folder/'devices.png', devices()),
                        (folder.parent/'tile.png', draw(176))]:
        if not image.save(str(path)):
            raise RuntimeError(path.name)
    buffer = QBuffer()
    buffer.open(QIODevice.OpenModeFlag.WriteOnly)
    if not car().save(buffer, 'PNG'):
        raise RuntimeError('car')
    data = buffer.data().data()
    lines = [','.join(map(str, data[i:i+32]))+',' for i in range(0, len(data), 32)]
    (folder.parent/'src/icon.h').write_text('#pragma once\n// The app\'s icon for the iPhone\'s screen, 120 x 120, a PNG. Made by icon.py.\n'
                                            'static const unsigned char CarIcon[]={\n'+'\n'.join(lines)+'\n};\n')
