"""Generate the launcher icons and the static device illustration for Qt Quick 2.0."""
from pathlib import Path
from PySide6.QtCore import QBuffer, QIODevice, QPointF, QRectF, Qt
from PySide6.QtGui import QBrush, QColor, QImage, QLinearGradient, QPainter, QPainterPath, QPen, QRadialGradient


def gradient(x, y, w, h, *colors):
    brush = QLinearGradient(x, y, x+w, y+h)
    for i, color in enumerate(colors):
        brush.setColorAt(i/(len(colors)-1), QColor(color))
    return brush


def rounded(p, x, y, w, h, radius, brush):
    p.setBrush(QColor(brush) if isinstance(brush, str) else brush)
    p.drawRoundedRect(QRectF(x, y, w, h), radius, radius)


def polygon(points):
    path = QPainterPath(QPointF(*points[0]))
    for x, y in points[1:]:
        path.lineTo(x, y)
    path.closeSubpath()
    return path


def panel(x, y, w, h, corner):
    return polygon([(x + corner, y), (x + w - corner, y), (x + w, y + corner),
                    (x + w, y + h - corner), (x + w - corner, y + h),
                    (x + corner, y + h), (x, y + h - corner), (x, y + corner)])


def wallpaper(p, x, y, w, h, radius):
    p.save()
    frame = QPainterPath()
    frame.addRoundedRect(QRectF(x, y, w, h), radius, radius)
    p.setClipPath(frame)
    p.translate(x, y)
    p.scale(w / 100, h / 100)
    p.fillRect(QRectF(0, 0, 100, 100), gradient(0, 0, 100, 100, '#15283c', '#071523', '#030913'))
    glow = QRadialGradient(QPointF(57, 44), 58)
    glow.setColorAt(0, QColor('#802b668e'))
    glow.setColorAt(0.52, QColor('#3a154769'))
    glow.setColorAt(1, QColor('#00154769'))
    p.fillRect(QRectF(0, 0, 100, 100), glow)

    # A restrained inset bezel reflects the edge of an illuminated display.
    p.setBrush(Qt.BrushStyle.NoBrush)
    edge = gradient(0, 0, 100, 100, '#8d427a9a', '#303e6886', '#50506591')
    p.setPen(QPen(QBrush(edge), 1.0))
    inset_radius = max(0, min(24, radius * 100 / min(w, h)) - 1.3)
    p.drawRoundedRect(QRectF(1.25, 1.25, 97.5, 97.5), inset_radius, inset_radius)
    p.restore()


def mark(p, x, y, scale):
    """Two overlapping displays with a map location pointer."""
    p.save()
    p.translate(x, y)
    p.scale(scale, scale)
    p.setPen(Qt.PenStyle.NoPen)

    # The offset lets both display silhouettes remain legible on a small launcher icon.
    rear = panel(-16, -34, 54, 48, 7)
    rear_border = gradient(-16, -34, 54, 48, '#72fff5', '#13c9ec', '#235cf5')
    p.fillPath(rear, gradient(-16, -34, 54, 48, '#13384d', '#061623'))
    p.strokePath(rear, QPen(QBrush(rear_border), 4.1, Qt.PenStyle.SolidLine,
                            Qt.PenCapStyle.FlatCap, Qt.PenJoinStyle.MiterJoin))

    p.setPen(QPen(QColor('#83b9f3ff'), 1.5, Qt.PenStyle.SolidLine, Qt.PenCapStyle.RoundCap))
    p.drawLine(QPointF(8, -24), QPointF(19, -24))
    p.setPen(Qt.PenStyle.NoPen)
    p.setBrush(QColor('#75f9ff'))
    p.drawEllipse(QPointF(27, -24), 1.8, 1.8)

    front = panel(-38, -19, 64, 58, 8)
    p.save()
    p.translate(0, 1.5)
    p.fillPath(front, QColor('#a0020914'))
    p.restore()
    p.fillPath(front, gradient(-38, -19, 64, 58, '#112a40', '#071322'))
    front_border = gradient(-38, -19, 64, 58, '#effcff', '#78deff', '#2782ff')
    p.strokePath(front, QPen(QBrush(front_border), 4.7, Qt.PenStyle.SolidLine,
                             Qt.PenCapStyle.FlatCap, Qt.PenJoinStyle.MiterJoin))

    pointer = polygon([(9, -9), (5, 27), (-5, 15), (-20, 10)])
    p.save()
    p.translate(0, 1.0)
    p.fillPath(pointer, QColor('#b0000713'))
    p.restore()
    p.fillPath(pointer, gradient(-20, -9, 29, 36, '#e9fdff', '#84f2ff', '#14b9f9'))
    face = polygon([(9, -9), (5, 27), (-5, 15)])
    p.fillPath(face, gradient(9, -9, -12, 36, '#55eaff', '#0bb7fc', '#3266ff'))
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
