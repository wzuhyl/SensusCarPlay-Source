"""Desktop Qt 6 preview. With --test: presses the buttons and saves pictures of each state in out/."""
import os, sys
from pathlib import Path
testing = '--test' in sys.argv
if testing:
    os.environ['QT_QPA_PLATFORM'] = 'offscreen'
from PySide6.QtCore import QUrl, QPoint, Qt, QPointF, Q_ARG, QMetaObject
from PySide6.QtGui import QGuiApplication
from PySide6.QtQuick import QQuickView, QQuickItem
from PySide6.QtTest import QTest
base = Path(__file__).resolve().parent
if testing:
    (base/'out').mkdir(exist_ok=True)
app = QGuiApplication([])
view = QQuickView()
view.setColor('#03090f')
problems = []
view.engine().warnings.connect(lambda w: problems.extend(x.toString() for x in w))
view.setSource(QUrl.fromLocalFile(str(base/'qml/main.qml')))
root = view.rootObject()
if not root:
    sys.exit(1)
calls = []
root.probe.connect(calls.append)
view.show()
if not testing:
    sys.exit(app.exec())
good = dict(running=2, ms=70000, step=6, problem=0, wall=1, shownToPhone=1, phone=1, asked=200, joined=2, paired=1, verified=1, chip=1, session=1, offers=1, live=1,
            mainPictures=1234, mainWidth=748, mainHeight=856, mapPictures=456, mapWidth=640, mapHeight=480, exported=1, now=0, playing=0, mainError=0, mapDecoder=0, mapDrawn=450, mapDisplay=0, soundKind=1, sounded=99, saving=0,
            carHas=1, carKnown=1, carAny=1, carRecorded=1, carUnitFuel=0, carFuelTenths=0, carNowTenths=0, carUnitSpeed=0, carUnitDist=0, carAvgFuel=68, carAvgSpeed=42, carFuelNow=55, carReach=520, carOpen=0, carTyres=0)
states = {
    'start': dict(),
    'plug': dict(running=1, ms=9000, step=2, wall=1, shownToPhone=1),
    'call': dict(running=1, ms=19000, step=3, wall=1, shownToPhone=1, phone=1, asked=1),
    'good': good,
    'bad': dict(running=2, ms=180000, step=6, wall=5, shownToPhone=65536+100, phone=1, asked=404, joined=1, verified=2, chip=65536, offers=2, exported=2, mainError=130, mapDecoder=65666),
    'play': dict(running=1, ms=20000, step=5, wall=1, shownToPhone=1, phone=1, asked=200, joined=1, verified=1, chip=1, session=1, offers=1, live=1, now=1, playing=1),
}
home_calls = {'start': [1], 'plug': [3], 'call': [3], 'good': [1], 'bad': [1], 'play': None}
def find(item, name):
    for child in item.childItems():
        if child.objectName() == name:
            return child
        hit = find(child, name)
        if hit:
            return hit
def press(name):
    b = find(root, name)
    # Scroll only when the target sits inside a Flickable (the test tab scrolls at worst-case);
    # ordinary pages keep the exact old click path.
    p = b
    while p is not None:
        parent = p.parentItem()
        if parent is not None and parent.property('contentY') is not None and parent.property('contentHeight') is not None:
            y = b.mapToItem(parent, QPointF(b.width()/2, b.height()/2)).y()
            height = parent.height()
            if y < 8 or y > height - 8:
                top = max(0.0, min(parent.property('contentHeight') - height, parent.property('contentY') + (y - height/2)))
                parent.setProperty('contentY', top)
                QTest.qWait(10)
            break
        p = parent
    p = b.mapToItem(root, QPointF(b.width()/2, b.height()/2)).toPoint()
    QTest.mouseClick(view, Qt.LeftButton, Qt.NoModifier, p)
def setstate(state):
    for key in good:
        root.setProperty(key, state.get(key, 0))
    QTest.qWait(60)
root.setProperty('nativeHost', 1); root.setProperty('activePane', 1); root.setProperty('stickReady', 1)
for key, value in zip(('full', 'placeX', 'placeY', 'placeWidth', 'placeHeight'), (1, 10, 56, 748, 856)):
    root.setProperty(key, value)

# ---- simple page (default, for ordinary users) ----
assert not root.property('eng')
for name, state in states.items():
    setstate(state)
    assert view.grabWindow().save(str(base/f'out/simple-{name}.png'))
    assert find(root, 'simplePage').property('visible') == (name != 'play'), name
    for obj in ('homeTitle', 'homeDesc'):
        item = find(root, obj)
        assert item.property('text') and item.width() <= 652 + 1, (name, obj, item.width())
    if home_calls[name] is None:
        continue                                   # the phone picture covers the page while playing
    hb = find(root, 'homeButton')
    for t in hb.childItems():
        assert not t.property('text') or t.width() < hb.width()-16, (name, t.property('text'), t.width())
    calls.clear(); press('homeButton'); assert calls == home_calls[name], (name, calls)
    calls.clear(); press('homeSave'); assert calls == [2], (name, calls)

# car card: values from the car, and the difference from the recorded normal state
setstate(states['good'])
assert find(root, 'carCard').isVisible()
assert find(root, 'carMetric0').property('text') == '520 km', find(root, 'carMetric0').property('text')
assert find(root, 'carMetric1').property('text') == '6.8 L/100km', find(root, 'carMetric1').property('text')
assert find(root, 'carMetric2').property('text') == '55 L/100km', find(root, 'carMetric2').property('text')
assert find(root, 'carOpen').property('text') == '门 / 窗：全部关闭', find(root, 'carOpen').property('text')
assert find(root, 'carTyre').property('text') == '胎压：正常', find(root, 'carTyre').property('text')
assert find(root, 'carNote').property('text') == '车辆状态正常'
# fuel may come from CarSignal in tenths or whole units; the range is a whole number (as in Lysview's Car.qml).
# The trip computer's average speed is not on the card: 1.0.21 jumps between 4 and 200+ km/h.
for avg_fuel, fuel_unit, fuel_text, now_fuel, now_tenths, now_text in (
        (7, 0, '7 L/100km', 55, 0, '55 L/100km'),
        (68, 0, '6.8 L/100km', 44, 0, '44 L/100km'),
        (25, 2, '25 mpg', 30, 0, '30 mpg'),
        (250, 2, '25.0 mpg', 250, 0, '250 mpg')):
    root.setProperty('carAvgFuel', avg_fuel); root.setProperty('carUnitFuel', fuel_unit)
    root.setProperty('carFuelNow', now_fuel); root.setProperty('carNowTenths', now_tenths)
    root.setProperty('carAvgSpeed', 231); root.setProperty('carUnitSpeed', 0)   # must not reach the card
    QTest.qWait(20)
    assert find(root, 'carMetric1').property('text') == fuel_text, find(root, 'carMetric1').property('text')
    assert find(root, 'carMetric2').property('text') == now_text, find(root, 'carMetric2').property('text')
# AppSettingLib gives tenths in the shown unit; seven tenths must not become 7, and each fuel unit is converted in C++
for avg_fuel, now_fuel, fuel_unit, fuel_text, now_text in ((7, 7, 0, '0.7 L/100km', '0.7 L/100km'),
        (68, 90, 0, '6.8 L/100km', '9.0 L/100km'), (147, 111, 1, '14.7 km/L', '11.1 km/L'),
        (415, 314, 2, '41.5 mpg', '31.4 mpg'), (346, 261, 3, '34.6 mpg (US)', '26.1 mpg (US)')):
    root.setProperty('carAvgFuel', avg_fuel); root.setProperty('carUnitFuel', fuel_unit); root.setProperty('carFuelTenths', 1)
    root.setProperty('carFuelNow', now_fuel); root.setProperty('carNowTenths', 1)
    QTest.qWait(20)
    assert find(root, 'carMetric1').property('text') == fuel_text, find(root, 'carMetric1').property('text')
    assert find(root, 'carMetric2').property('text') == now_text, find(root, 'carMetric2').property('text')
setstate(states['good'])
for key, value in dict(carOpen=3, carTyres=2).items():
    root.setProperty(key, value)
QTest.qWait(30)
assert find(root, 'carOpen').property('text') == '门 / 窗：左前门、右前门未关', find(root, 'carOpen').property('text')
assert find(root, 'carTyre').property('text') == '胎压：右前轮胎压力需检查', find(root, 'carTyre').property('text')
assert '不一致' in find(root, 'carNote').property('text')
view.grabWindow().save(str(base/'out/simple-car-warn.png'))
setstate(states['start'])
assert find(root, 'carMetric0').property('text') == '—' and find(root, 'carNote').property('text') == '未收到车辆数据'
# no stick: the save link on the simple page is disabled and does not react
root.setProperty('stickReady', 0); QTest.qWait(20)
assert find(root, 'homeSave').property('enabled') is False
calls.clear(); press('homeSave'); assert calls == [], calls
root.setProperty('stickReady', 1); QTest.qWait(20)

# ---- settings page: general / driver display / test tabs; sound routes and driver display ----
setstate(states['start'])
root.setProperty('showSettings', False); root.setProperty('settingsTab', 0); QTest.qWait(20)
calls.clear(); press('tabSettingsTap'); QTest.qWait(40)
assert root.property('showSettings') is True and find(root, 'settingsPage').property('visible')
assert not find(root, 'tabBar').property('visible') and not find(root, 'homeChipBox').property('visible')
assert not find(root, 'settingsDisconnect').property('visible')
root.setProperty('running', 1); root.setProperty('blue', 0); QTest.qWait(20)
assert find(root, 'settingsDisconnect').property('visible')
assert [find(root, f'audioRoute{i}').property('routeValue') for i in range(3)] == [0, 1, 2]
for name, want in (('audioRoute0', 15), ('audioRoute1', 16), ('audioRoute2', 17)):
    calls.clear(); press(name); assert calls == [want], (name, calls)
# how far the music is lowered while navigation speaks: four choices, the default is standard
assert find(root, 'audioDuckLabel').property('text') == '导航播报时压低媒体音量'
root.setProperty('audioDuck', 2); QTest.qWait(20)
assert find(root, 'audioDuck0').property('color') != find(root, 'audioDuck2').property('color')
for name, want in (('audioDuck0', 25), ('audioDuck1', 26), ('audioDuck2', 27), ('audioDuck3', 28)):
    calls.clear(); press(name); assert calls == [want], (name, calls)
view.grabWindow().save(str(base/'out/settings-general.png'))
for idx in (0, 1, 2):
    root.setProperty('theme', idx); QTest.qWait(20)
    calls.clear(); press(f'themeOption{idx}'); assert calls == [19 + idx], (idx, calls)
assert root.property('carPlayTheme') == 0
for idx in (0, 1, 2):
    root.setProperty('carPlayTheme', idx); QTest.qWait(20)
    calls.clear(); press(f'carPlayThemeOption{idx}'); assert calls == [32 + idx], (idx, calls)
root.setProperty('carPlayTheme', 0)
for tab, width in (('settingsTab0', None), ('settingsTab1', None), ('settingsTab2', None)):
    t = find(root, tab).childItems()[0]
    assert t.property('text') and t.width() < find(root, tab).width(), tab
calls.clear(); press('settingsDashEntry'); QTest.qWait(30)
assert root.property('settingsTab') == 1 and find(root, 'dashTab').property('visible')
view.grabWindow().save(str(base/'out/settings-dash.png'))
assert root.property('mapSide') == 3 and root.property('mapSize') == 3
for idx in (0, 1, 2):
    root.setProperty('mapView', idx); QTest.qWait(20)
    calls.clear(); press(f'mapViewOption{idx}'); assert calls == [256 + idx], (idx, calls)
    b = find(root, f'mapViewOption{idx}'); assert b.childItems()[0].property('paintedWidth') < b.width() - 8, (idx, b.childItems()[0].property('paintedWidth'), b.width())
root.setProperty('mapView', 0); QTest.qWait(20)
for idx in (0, 1, 2, 3):
    root.setProperty('mapSide', idx); QTest.qWait(20)
    calls.clear(); press(f'mapSideOption{idx}'); assert calls == [256 + 16 + idx], (idx, calls)
root.setProperty('mapView', 2); root.setProperty('mapSide', 1); QTest.qWait(20)
calls.clear(); press('mapSideOption2'); assert calls == [256 + 16 + 2], calls
assert find(root, 'mapSideOption2').property('opacity') == 1, find(root, 'mapSideOption2').property('opacity')
root.setProperty('mapView', 1); QTest.qWait(20)
calls.clear(); press('mapSideOption1'); assert calls == [], calls
assert find(root, 'mapSideOption1').property('opacity') < 1, find(root, 'mapSideOption1').property('opacity')
assert find(root, 'mapViewOption3') is None
root.setProperty('mapView', 0)
dash = find(root, 'dashScroll')
assert dash.property('contentHeight') > dash.height()
dash.setProperty('contentY', dash.property('contentHeight') - dash.height()); QTest.qWait(40)
for idx in (0, 1, 2, 3):
    root.setProperty('mapSize', idx); QTest.qWait(20)
    calls.clear(); press(f'mapSizeOption{idx}'); assert calls == [256 + 48 + idx], (idx, calls)
for zoom, name, want in ((5, 'mapZoomIn', 256 + 64 + 6), (5, 'mapZoomOut', 256 + 64 + 4)):
    root.setProperty('mapZoom', zoom); QTest.qWait(20)
    calls.clear(); press(name); assert calls == [want], (name, calls)
dots = find(root, 'mapZoomDots')
assert all(find(root, f'mapZoomDot{i}') is not None for i in range(11)) and find(root, 'mapZoomDot11') is None
root.setProperty('mapZoom', 5); QTest.qWait(20)
assert find(root, 'mapZoomDot5').childItems()[0].property('color') != find(root, 'mapZoomDot4').childItems()[0].property('color')
calls.clear(); press('mapZoomDot2'); assert calls == [256 + 64 + 2], calls
root.setProperty('mapZoom', 10); QTest.qWait(20)
calls.clear(); press('mapZoomIn'); assert calls == [], calls
root.setProperty('mapZoom', 0); QTest.qWait(20)
calls.clear(); press('mapZoomOut'); assert calls == [], calls
root.setProperty('mapZoom', 5)
dash.setProperty('contentY', 0); QTest.qWait(40)
for eta, want in ((1, 256 + 32), (0, 256 + 32 + 1)):
    root.setProperty('mapEta', eta); QTest.qWait(20)
    calls.clear(); press('mapEtaSwitch'); assert calls == [want], (eta, calls)
assert root.property('mapSong') == 2
for idx in range(3):
    calls.clear(); press(f'mapSongOption{idx}'); assert calls == [256 + 80 + idx], (idx, calls)
calls.clear(); press('settingsReset'); assert calls == [256, 275, 289, 307, 325, 338], calls
assert find(root, 'settingsReset').mapToItem(root, QPointF(0, 0)).y() > 700
assert find(root, 'settingsNote').width() < root.width() - 72 - 100
root.setProperty('mapView', 0); root.setProperty('mapSide', 3); root.setProperty('mapEta', 1); root.setProperty('mapSize', 3); root.setProperty('mapZoom', 5); QTest.qWait(20)
dash.setProperty('contentY', 0)
calls.clear(); press('settingsTab0'); QTest.qWait(30)
assert root.property('settingsTab') == 0
assert any(c.property('text') == '地图 + 导航 · 960 × 720 · 标准 · 到达时间开' for c in find(root, 'settingsDashEntry').childItems()), [c.property('text') for c in find(root, 'settingsDashEntry').childItems()]
calls.clear(); press('settingsDone'); QTest.qWait(30)
assert root.property('showSettings') is False and root.property('settingsTab') == 0
calls.clear(); press('tabSettingsTap'); QTest.qWait(30)
calls.clear(); press('settingsTab2'); QTest.qWait(30)
assert root.property('settingsTab') == 2 and root.property('showSettings') is True and root.property('eng') is False
assert find(root, 'engPage').property('visible') and find(root, 'settingsTabBar').property('visible'), 'test tab must keep the tab bar'
for name in ('aoaButton', 'carlifeButton', 'button3', 'engLogButton'):
    assert find(root, name) is not None, name
assert find(root, 'button3').childItems()[0].property('text') == '无线测试', find(root, 'button3').childItems()[0].property('text')
# the test tab stays inside settings: switching tabs works from it and comes back to it
calls.clear(); press('settingsTab0'); QTest.qWait(20)
assert root.property('settingsTab') == 0 and find(root, 'generalSettings').property('visible') and not find(root, 'engPage').property('visible')
calls.clear(); press('settingsTab2'); QTest.qWait(20)
assert root.property('settingsTab') == 2 and find(root, 'engPage').property('visible') and find(root, 'settingsTabBar').property('visible')
# the live log covers only the test tab; the tab bar stays reachable and the log comes back
calls.clear(); press('engLogButton'); QTest.qWait(20)
assert find(root, 'engLogPage').property('visible') and find(root, 'settingsTabBar').property('visible')
calls.clear(); press('engLogBack'); QTest.qWait(20)
assert not find(root, 'engLogPage').property('visible')
calls.clear(); press('settingsDone'); QTest.qWait(30)
assert root.property('showSettings') is False and root.property('settingsTab') == 0 and root.property('eng') is False
assert find(root, 'simplePage').property('visible')

# hidden entry: four taps on the version do nothing, the fifth opens the engineering page
setstate(states['start'])
for _ in range(4):
    press('engEntry'); QTest.qWait(20)
assert root.property('eng') is False
press('engEntry'); QTest.qWait(40)
assert root.property('eng') is True, 'hidden engineering entry did not open'
assert root.property('settingsTab') == 2 and find(root, 'settingsTabBar').property('visible')
assert find(root, 'engPage').property('visible') and not find(root, 'simplePage').property('visible')
assert view.grabWindow().save(str(base/'out/eng-enter.png'))

# ---- widened test tab: 3-column status grid, full-width controls, fixed bottom bar ----
root.setProperty('aoaState', 0); root.setProperty('aoaStage', 0); root.setProperty('stickReady', 1); root.setProperty('exported', 0)
root.setProperty('running', 0); root.setProperty('blue', 0); QTest.qWait(20)
page = find(root, 'engPage'); scroll = find(root, 'testScroll'); grid = find(root, 'statusGrid'); bar = find(root, 'engButtons')
assert (page.x(), page.y(), page.width(), page.height()) == (36, 164, 676, 692), (page.x(), page.y(), page.width(), page.height())
assert (scroll.x(), scroll.y(), scroll.width(), scroll.height()) == (0, 0, 676, 616), (scroll.width(), scroll.height())
assert (grid.width(), grid.height()) == (676, 168), (grid.width(), grid.height())
for i in range(9):
    cell = find(root, f'row{i}').parentItem()
    assert (cell.width(), cell.height(), cell.x(), cell.y()) == (220, 52, (i % 3) * 228, (i // 3) * 58), (i, cell.width(), cell.height(), cell.x(), cell.y())
    assert find(root, f'row{i}').width() == 192, i
assert (find(root, 'autoSwitch').width(), find(root, 'autoSwitch').height()) == (224, 54)
assert (find(root, 'button4').x(), find(root, 'button4').width(), find(root, 'button4').height()) == (236, 440, 54)
for j, name in enumerate(('carNormal', 'aoaButton', 'carlifeButton', 'engLogButton')):
    b = find(root, name)
    assert (b.x(), b.width(), b.height()) == (j * 172, 160, 54), (name, b.x(), b.width(), b.height())
for j, name in enumerate(('tileSwitch', 'fpsSwitch')):
    b = find(root, name)
    assert (b.x(), b.width(), b.height()) == (j * 344, 332, 56), (name, b.x(), b.width(), b.height())
assert (bar.y(), bar.width(), bar.height()) == (626, 676, 56), (bar.y(), bar.width(), bar.height())
for j in range(4):
    b = find(root, f'button{j}')
    assert (b.x(), b.width(), b.height()) == (j * 172, 160, 56), (j, b.x(), b.width(), b.height())
# worst-case text grows the body only: the bar stays put, the body scrolls, and all controls sit above the fold
root.setProperty('autoStart', 1); root.setProperty('stickReady', 0); root.setProperty('aoaState', 0); QTest.qWait(30)
bar_y = bar.mapToItem(root, 0, 0).y(); scroll_y = scroll.mapToItem(root, 0, 0).y()
for name in ('autoSwitch', 'button4', 'carNormal', 'aoaButton', 'carlifeButton', 'engLogButton', 'tileSwitch', 'fpsSwitch'):
    b = find(root, name); top = b.mapToItem(root, 0, 0).y()
    assert top >= scroll_y and top + b.height() <= scroll_y + scroll.height(), (name, top, b.height())
assert scroll.property('clip') is True and scroll.property('contentWidth') == 676
assert scroll.property('interactive') == (scroll.property('contentHeight') > scroll.height())
assert scroll.property('contentHeight') >= 560, scroll.property('contentHeight')
max_y = max(0, scroll.property('contentHeight') - scroll.height())
scroll.setProperty('contentY', max_y); QTest.qWait(30)
assert bar.mapToItem(root, 0, 0).y() == bar_y, 'bottom bar must not scroll'
assert abs(scroll.property('contentY') - max_y) < 0.5, (scroll.property('contentY'), max_y)
lic = find(root, 'licenseNote')
assert lic.mapToItem(root, 0, 0).y() + lic.height() <= scroll_y + scroll.height() + 0.5, 'license must be reachable by scrolling'
scroll.setProperty('contentY', 0); QTest.qWait(30)
root.setProperty('autoStart', 0); root.setProperty('stickReady', 1); root.setProperty('aoaState', 0); QTest.qWait(20)

# ---- 1.0.0 features in engineering mode: start with the car, copy screen programs ----
root.setProperty('autoStart', 0); root.setProperty('autoFailed', 0); root.setProperty('libraries', 0); QTest.qWait(20)
assert find(root, 'autoNote').property('text')
calls.clear(); press('autoSwitch'); assert calls == [7], calls
root.setProperty('autoStart', 1); QTest.qWait(20)
calls.clear(); press('autoSwitch'); assert calls == [8], calls
root.setProperty('autoStart', 0); QTest.qWait(20)
calls.clear(); press('button4'); assert calls == [6], calls
for af in (1, 2):
    root.setProperty('autoFailed', af); QTest.qWait(20); assert find(root, 'autoNote').property('text')
root.setProperty('autoFailed', 0); QTest.qWait(20)
root.setProperty('libraries', 1); root.setProperty('libraryCount', 10); root.setProperty('libraryDone', 4); root.setProperty('libraryCopying', 1); QTest.qWait(20)
assert '4' in find(root, 'button4').childItems()[0].property('text'), find(root, 'button4').childItems()[0].property('text')
calls.clear(); press('button4'); assert calls == [], calls
calls.clear(); press('homeButton'); assert calls == [], calls
root.setProperty('libraries', 2); root.setProperty('libraryKept', 10); QTest.qWait(20)
assert '10' in find(root, 'button4').childItems()[0].property('text')
assert view.grabWindow().save(str(base/'out/eng-library.png'))
root.setProperty('libraries', 0); QTest.qWait(20)
calls.clear(); press('carNormal'); assert calls == [11], calls
root.setProperty('carKnown', 0); QTest.qWait(20)
assert find(root, 'carNormalNote').property('text')
assert find(root, 'tileSwitch').isVisible()
root.setProperty('resizeEnabled', 0); QTest.qWait(20)
calls.clear(); press('tileSwitch'); assert calls == [23], calls
root.setProperty('resizeEnabled', 1); QTest.qWait(20)
calls.clear(); press('tileSwitch'); assert calls == [24], calls
root.setProperty('resizeEnabled', 0); QTest.qWait(20)
calls.clear(); press('fpsSwitch'); assert calls == [29], calls
root.setProperty('fpsBadge', 1); QTest.qWait(20)
root.setProperty('fpsBadge', 0); QTest.qWait(20)
calls.clear(); press('aoaButton'); assert calls == [12], calls
for sts, stg in ((1, 0), (1, 1), (1, 2), (1, 3), (1, 4), (2, 5), (3, 5), (0, 0)):
    root.setProperty('aoaState', sts); root.setProperty('aoaStage', stg); QTest.qWait(20)
    assert find(root, 'aoaNote').property('text'), (sts, stg)
    if sts == 1:
        calls.clear(); press('aoaButton'); assert calls == [], calls
root.setProperty('aoaState', 1); root.setProperty('aoaStage', 2); QTest.qWait(20)
assert 'AOA' in find(root, 'aoaButton').childItems()[0].property('text')
assert view.grabWindow().save(str(base/'out/eng-aoa.png'))
root.setProperty('aoaState', 0); QTest.qWait(20)
# AOA probe does not need a stick: the report stays on the unit until a stick is fitted.
root.setProperty('aoaState', 0); root.setProperty('aoaStage', 0); root.setProperty('exported', 0)
root.setProperty('stickReady', 0); root.setProperty('running', 0); root.setProperty('blue', 0); QTest.qWait(20)
assert find(root, 'stickNote').isVisible() and '无 U盘' in find(root, 'stickNote').property('text')
assert '不需要 U 盘' in find(root, 'aoaNote').property('text'), find(root, 'aoaNote').property('text')
calls.clear(); press('aoaButton'); assert calls == [12], calls          # works without a USB stick
# no stick: saving is refused on both pages and the button says why
assert find(root, 'button1').childItems()[0].property('text') == '保存日志'
calls.clear(); press('button1'); assert calls == [2], calls          # the main process refuses: nothing to write to
root.setProperty('aoaState', 2); root.setProperty('aoaStage', 5); root.setProperty('exported', 0); QTest.qWait(20)
assert '插 U 盘才能落盘' in find(root, 'aoaNote').property('text'), find(root, 'aoaNote').property('text')
assert view.grabWindow().save(str(base/'out/eng-aoa-nostick.png'))
root.setProperty('stickReady', 1); QTest.qWait(20)
assert '已连' in find(root, 'stickNote').property('text')
assert find(root, 'button1').childItems()[0].property('text') == '保存日志到手机'
calls.clear(); press('button1'); assert calls == [2], calls
root.setProperty('exported', 1); root.setProperty('exportState', 1); root.setProperty('savedCount', 2); QTest.qWait(20)
assert find(root, 'button1').childItems()[0].property('text') == '已存 2 处', find(root, 'button1').childItems()[0].property('text')
assert '日志已写入 2 个存储位置' in find(root, 'aoaNote').property('text'), find(root, 'aoaNote').property('text')
root.setProperty('exported', 3); root.setProperty('exportState', 3); QTest.qWait(20)
assert find(root, 'button1').childItems()[0].property('text') == '保存失败·重试'
assert '存储位置不可写' in find(root, 'aoaNote').property('text'), find(root, 'aoaNote').property('text')
root.setProperty('exported', 0); root.setProperty('exportState', 0); root.setProperty('savedCount', 0); root.setProperty('aoaState', 0); QTest.qWait(20)
root.setProperty('running', 1); root.setProperty('aoaState', 0); QTest.qWait(20)
calls.clear(); press('aoaButton'); assert calls == [], calls
assert '请先断开' in find(root, 'aoaNote').property('text'), find(root, 'aoaNote').property('text')
assert view.grabWindow().save(str(base/'out/eng-aoa-busy.png'))
root.setProperty('running', 0); root.setProperty('stickReady', 1); root.setProperty('exported', 0); QTest.qWait(20)
root.setProperty('carKnown', 1); root.setProperty('carRecorded', 0); QTest.qWait(20)

# ---- engineering mode: the former full interface ----
for name, state in states.items():
    setstate(state)
    assert view.grabWindow().save(str(base/f'out/{name}-full.png'))
    calls.clear()
    if name == 'play':
        root.setProperty('showSettings', False); QTest.qWait(20)
        a, b = QPoint(10+100, 56+200), QPoint(10+300, 56+500)
        QTest.mousePress(view, Qt.LeftButton, Qt.NoModifier, a); QTest.mouseMove(view, b); QTest.qWait(30); QTest.mouseRelease(view, Qt.LeftButton, Qt.NoModifier, b)
        told = [((c & 1023), c >> 10 & 1023, c >> 20) for c in calls]
        assert told[0] == (100, 200, 17) and told[-1] == (300, 500, 16) and (300, 500, 19) in told, told
        root.setProperty('showSettings', True); QTest.qWait(20)
        continue
    press('button0'); press('button1')
    assert calls == {'start': [1, 2], 'plug': [3, 2], 'call': [3, 2], 'good': [1, 2], 'bad': [1, 2]}[name], (name, calls)
    calls.clear(); press('button2'); first = list(calls); view.grabWindow().save(str(base/f'out/{name}-sure.png'))
    press('button2'); assert not first and calls == ([] if state.get('running') == 1 else [4]), (name, first, calls)
    calls.clear(); press('button3'); assert calls == ([] if state.get('running') == 1 else [5]), (name, calls)
    for blue, step in [(1, 1), (1, 2), (1, 4)]+[(1, i) for i in (7, 8, 9)]+[(2, i) for i in range(1, 10)]+[(3, 2)] if name == 'start' else []:
        root.setProperty('blue', blue); root.setProperty('blueStep', step); root.setProperty('far', 0 if blue == 2 and step < 9 else (0, 2, 7)[step % 3]); QTest.qWait(20)
        calls.clear(); press('button0'); press('button1'); press('button3'); assert calls == [1, 2, 5], (blue, step, calls)
        if step in (2, 7, 8, 9): view.grabWindow().save(str(base/f'out/bluetooth-{blue}-{step}.png'))
    if name in ('call', 'good'):    # without a cable: the receiver works at the same time
        root.setProperty('blueStep', 9); root.setProperty('knocks', 1); root.setProperty('blue', 1 if name == 'call' else 2); QTest.qWait(20)
        calls.clear(); press('button0'); press('button3'); assert calls == [1, 5], (name, calls)
        view.grabWindow().save(str(base/f'out/air-{name}.png'))
    root.setProperty('blue', 0)
    root.setProperty('wiped', 2); QTest.qWait(20)
    for b in ('button0', 'button1', 'button2', 'button3'):
        for t in find(root, b).childItems():
            assert not t.property('text') or t.width() < find(root, b).width()-8, (name, t.property('text'), t.width())
    root.setProperty('wiped', 0)
    for i in range(9):
        row = find(root, f'row{i}')
        assert row.property('text') and row.width() < 470, (name, i, row.property('text'), row.width())

# back to the simple page from the test tab
setstate(states['start'])
calls.clear(); press('settingsDone'); QTest.qWait(40)
assert root.property('eng') is False and find(root, 'simplePage').property('visible') and not find(root, 'engPage').property('visible')
assert not calls
view.grabWindow().save(str(base/'out/eng-back.png'))

# ---- tile card ----
for key, value in zip(('full', 'placeX', 'placeY', 'placeWidth', 'placeHeight'), (0, 10, 200, 748, 397)):
    root.setProperty(key, value)
for name, state in states.items():
    setstate(state)
    assert view.grabWindow().save(str(base/f'out/{name}-tile.png'))
view.grabWindow().save(str(base/'out/live-tile.png'))
assert find(root, 'tileIcon').property('visible')
# The open tile as the car gives it: in the upper 179 the unit draws the name and icon itself
for key, value in dict(placeX=10, placeY=379, placeWidth=748, placeHeight=397, banner=179).items():
    root.setProperty(key, value)
QTest.qWait(40)
assert not find(root, 'tileIcon').property('visible')
assert find(root, 'tileCard').isVisible() and find(root, 'tileOpen').isVisible()
view.grabWindow().save(str(base/'out/tile-banner.png'))
root.setProperty('banner', 0); root.setProperty('placeY', 200); root.setProperty('placeHeight', 397); QTest.qWait(40)
assert find(root, 'tileIcon').property('visible')
asked = []
root.wantsFullScreen.connect(lambda: asked.append(1))
# The tile without a live picture: a touch opens the whole screen. The phone hears nothing of it.
calls.clear(); assert root.property('playing') == 1; QTest.mouseClick(view, Qt.LeftButton, Qt.NoModifier, QPoint(300, 240))
assert asked == [1] and not calls, (asked, calls)
asked.clear(); QTest.mouseClick(view, Qt.LeftButton, Qt.NoModifier, QPoint(400, 398)); assert asked == [1] and not calls; asked.clear()
root.setProperty('playing', 0)
QTest.mouseClick(view, Qt.LeftButton, Qt.NoModifier, QPoint(300, 240))
assert asked == [1] and not problems, (asked, problems)
assert find(root, 'fingers').property('enabled') is False
# The open tile with the live picture: a 66-line title in one row, the picture 504 lines from 72 lines below the radio's title top
for key, value in dict(full=0, placeX=10, placeY=379, placeWidth=748, placeHeight=397, banner=179,
                       tileVideo=1, videoWidth=748, videoHeight=504, videoY=-107, playing=1, deviceName='', musicTitle='').items():
    root.setProperty(key, value)
QTest.qWait(40)
header = find(root, 'header')
assert header.isVisible() and (header.x(), header.y(), header.width(), header.height()) == (10, 200, 748, 72), (header.x(), header.y(), header.height())
assert find(root, 'logoField').width() == 72 and find(root, 'logo').width() == 44
assert find(root, 'headerText').property('text') == 'VoCarplay' and find(root, 'headerText').property('font').pixelSize() == 32
root.setProperty('deviceName', 'iPhone 的 CarPlay'); QTest.qWait(20)
assert find(root, 'headerText').property('text') == 'iPhone 的 CarPlay'
carplay = find(root, 'carplay')
at = carplay.mapToItem(root, QPointF(0, 0))
assert carplay.isVisible() and at.y() == 272 and carplay.height() == 504, (at.y(), carplay.height())
assert not find(root, 'tileCard').isVisible() and find(root, 'logo').isVisible()
# In the open tile the live picture takes the touches and maps them to its 504 lines: a swipe scrolls CarPlay, not the car's pages
assert find(root, 'fingers').property('enabled') is True
calls.clear()
assert QMetaObject.invokeMethod(find(root, 'fingers'), 'tell', Qt.DirectConnection,
                                Q_ARG('QVariant', [{'pointId': 2, 'x': 374.0, 'y': 252.0}]), Q_ARG('QVariant', 1))
assert QMetaObject.invokeMethod(find(root, 'fingers'), 'tell', Qt.DirectConnection,
                                Q_ARG('QVariant', [{'pointId': 2, 'x': 374.0, 'y': 252.0}]), Q_ARG('QVariant', 0))
assert calls == [0x1000000 + 374 + 252 * 1024 + 0x100000, 0x1000000 + 374 + 252 * 1024], calls
# 标题栏现在可以点按全屏；画面区域内的触摸仍交给投屏，不触发全屏请求
asked.clear(); QTest.mouseClick(view, Qt.LeftButton, Qt.NoModifier, QPoint(300, 320))
assert not asked, asked
root.setProperty('full', 1); QTest.qWait(20)
assert find(root, 'fingers').property('enabled') is True
root.setProperty('full', 0); QTest.qWait(20)
assert find(root, 'fingers').property('enabled') is True
assert view.grabWindow().save(str(base/'out/live-tile-title.png'))

# ---- app page / minimized tile / disconnect states (CPO contract) ----
for key, value in dict(nativeHost=1, full=0, appHome=1, showSettings=False, activePane=1,
                       running=1, now=1, session=1, playing=1, tileVideo=1, step=3,
                       solving=0, saving=0, problem=0, blue=0, live=0,
                       placeX=10, placeY=379, placeWidth=748, placeHeight=397, banner=179,
                       videoWidth=748, videoHeight=504, videoY=-107).items():
    if key != 'solving':
        root.setProperty(key, value)
QTest.qWait(40)
assert find(root, 'tileCard').isVisible() and not find(root, 'carplay').isVisible()
assert not find(root, 'simplePage').isVisible() and not find(root, 'settingsPage').isVisible()
assert '应用界面需全屏打开' in root.property('tileDesc'), root.property('tileDesc')
assert root.property('tileButton') == '打开全屏  ›', root.property('tileButton')
# full screen app page: H stays
root.setProperty('full', 1); QTest.qWait(30)
assert find(root, 'simplePage').isVisible() and not find(root, 'settingsPage').isVisible()
assert root.property('homeTitle') == 'CarPlay 正在运行', root.property('homeTitle')
assert root.property('homeButtonText') == '返回 CarPlay'
# cable lost while in app page: stays H and shows disconnected
root.setProperty('now', 0); root.setProperty('playing', 0); root.setProperty('tileVideo', 0); QTest.qWait(30)
assert find(root, 'simplePage').isVisible()
assert root.property('homeTitle') == '已断开', root.property('homeTitle')
assert root.property('homeChip') == '等待重连', root.property('homeChip')
assert '重新插好' in root.property('homeDesc'), root.property('homeDesc')
assert root.property('homeButtonText') == '重新连接', root.property('homeButtonText')
calls.clear(); press('homeButton'); assert calls == [1], calls
# A receiver that still owns vehicle resources must keep reconnect disabled.
root.setProperty('step', 7); root.setProperty('problem', 7); QTest.qWait(30)
assert root.property('restoringResources') and root.property('homeTitle') == '正在恢复原车资源'
assert '请停车重启车机' in root.property('homeDesc')
assert root.property('homeButtonText') == '正在停止'
calls.clear(); press('homeButton'); assert not calls, calls
root.setProperty('step', 6); root.setProperty('problem', 0)
# receiver ended: reconnect button and guide
root.setProperty('running', 2); root.setProperty('live', 1); QTest.qWait(30)
assert root.property('homeTitle') == '已断开', root.property('homeTitle')
assert root.property('homeButtonText') == '重新连接', root.property('homeButtonText')
assert root.property('guide').startswith('已断开。'), root.property('guide')
# projection loses the phone: full screen shows the disconnected page, not black or a frozen frame
root.setProperty('running', 1); root.setProperty('now', 0); root.setProperty('appHome', 0)
root.setProperty('session', 1); root.setProperty('step', 3); root.setProperty('playing', 0)
root.setProperty('tileVideo', 0); root.setProperty('full', 1); QTest.qWait(30)
assert find(root, 'simplePage').isVisible() and root.property('homeTitle') == '已断开'
assert root.property('homeChip') == '等待重连', root.property('homeChip')
# car Home from settings: the minimized tile shows the card, never an empty pane
root.setProperty('now', 1); root.setProperty('running', 1); root.setProperty('playing', 1)
root.setProperty('tileVideo', 1); root.setProperty('full', 0); root.setProperty('showSettings', True)
root.setProperty('appHome', 0); QTest.qWait(40)
assert find(root, 'tileCard').isVisible() and not find(root, 'settingsPage').isVisible()
assert not find(root, 'carplay').isVisible()
assert find(root, 'header').isVisible()
root.setProperty('trackSettings', 1)
calls.clear(); root.setProperty('showSettings', False); QTest.qWait(20)
assert 31 in calls, calls
calls.clear(); root.setProperty('showSettings', True); QTest.qWait(20)
assert 30 in calls, calls
root.setProperty('trackSettings', 0)
root.setProperty('full', 1); QTest.qWait(20)
assert find(root, 'settingsPage').isVisible() and not find(root, 'simplePage').isVisible()
root.setProperty('showSettings', False); QTest.qWait(20)
# live tile in the minimized state asks for the whole screen when touched
root.setProperty('full', 0); root.setProperty('appHome', 1); root.setProperty('now', 1)
root.setProperty('playing', 1); root.setProperty('tileVideo', 1); QTest.qWait(30)
assert find(root, 'tileCard').isVisible() and not find(root, 'carplay').isVisible()
asked.clear(); QTest.mouseClick(view, Qt.LeftButton, Qt.NoModifier, QPoint(200, 300)); QTest.qWait(20)
assert asked, 'tile click must request full screen'
print('OK')
