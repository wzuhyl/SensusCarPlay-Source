"""A pretended iPhone for tests/host.cpp, with the 'cryptography' package and plistlib as the second opinion.
usage: phone.py <host program> <work folder>"""
import hashlib, os, plistlib, socket, struct, subprocess, sys, threading, time
from cryptography.hazmat.primitives.asymmetric import x25519, ed25519, padding
from cryptography.hazmat.primitives.asymmetric.utils import Prehashed
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes
from cryptography.hazmat.primitives.ciphers.aead import ChaCha20Poly1305
from cryptography.hazmat.primitives.kdf.hkdf import HKDF
from cryptography.exceptions import InvalidTag
import re
host, work = sys.argv[1:3]
zoom = bool(os.environ.get('CLUSTER_ZOOM'))
recovery = bool(os.environ.get('RECOVER_EVENTS'))
map_url = 'maps:/car/instrumentcluster?showETA=yes&maneuverLayout=topAligned&showSpeedLimit=no'
map_size = '800x600' if zoom else '960x720'
HOME, KIND = ('127.0.0.1', socket.AF_INET) if os.environ.get('FOUR') else ('::1', socket.AF_INET6)    # FOUR: over IPv4, as through the car's hotspot
raw = lambda k: k.public_bytes(serialization.Encoding.Raw, serialization.PublicFormat.Raw)
sha = lambda *p: hashlib.sha512(b''.join(p)).digest()
hkdf = lambda key, salt, info: HKDF(hashes.SHA512(), 32, salt.encode(), info.encode()).derive(key)
label = lambda s: b'\0\0\0\0' + s.encode()
N = int(re.search(r'N_HEX\[\] = "(\w+)"', open(os.path.join(os.path.dirname(__file__), '../src/crypto.c')).read()).group(1), 16)
def tlv(*items):
    o = b''
    for t, v in items:
        while True:
            o += bytes([t, min(len(v), 255)]) + v[:255]; last, v = len(v) >= 255, v[255:]
            if not v: break
    return o
def untlv(b):
    o, i, last = {}, 0, None
    while i < len(b):
        t, n = b[i], b[i+1]; v = b[i+2:i+2+n]; i += 2+n
        o[t] = o[t]+v if last == t else v
        last = t if n == 255 else None
    return o
class Line:
    def __init__(s, port):
        s.s = socket.create_connection((HOME, port)); s.s.settimeout(8); s.k = None; s.box = s.plain = b''; s.cseq = 0
    def on(s, write, read): s.k = (ChaCha20Poly1305(write), ChaCha20Poly1305(read)); s.i = s.o = 0
    def send(s, b, pieces=0):
        if s.k:
            o = b''
            for i in range(0, len(b), 0x4000):
                part = b[i:i+0x4000]; h = struct.pack('<H', len(part)); o += h + s.k[0].encrypt(struct.pack('<IQ', 0, s.o), part, h); s.o += 1
            b = o
        for i in range(0, len(b), pieces or len(b)): s.s.sendall(b[i:i+(pieces or len(b))]); pieces and time.sleep(.001)
    def more(s):
        d = s.s.recv(65536)
        if not d: raise EOFError
        if not s.k: s.plain += d; return
        s.box += d
        while len(s.box) >= 2:
            n = struct.unpack('<H', s.box[:2])[0]
            if len(s.box) < 18+n: break
            s.plain += s.k[1].decrypt(struct.pack('<IQ', 0, s.i), s.box[2:18+n], s.box[:2]); s.i += 1; s.box = s.box[18+n:]
    def message(s):
        while b'\r\n\r\n' not in s.plain: s.more()
        h, s.plain = s.plain.split(b'\r\n\r\n', 1); h = h.decode().split('\r\n'); f = dict(x.split(': ', 1) for x in h[1:])
        n = int(f.get('Content-Length', 0))
        while len(s.plain) < n: s.more()
        b, s.plain = s.plain[:n], s.plain[n:]
        return h[0], f, b
    def ask(s, method, path, body=b'', want=200, pieces=0):
        s.cseq += 1
        if isinstance(body, dict): body = plistlib.dumps(body, fmt=plistlib.FMT_BINARY)
        s.send(f'{method} {path} RTSP/1.0\r\nCSeq: {s.cseq}\r\nContent-Length: {len(body)}\r\n\r\n'.encode()+body, pieces)
        h, f, b = s.message()
        assert h.startswith(f'RTSP/1.0 {want} ') and f['CSeq'] == str(s.cseq), (method, path, h)
        return plistlib.loads(b) if f.get('Content-Type', '').endswith('plist') else b
me, my_id = ed25519.Ed25519PrivateKey.generate(), b'5F2B7A10-0000-4000-8000-00000000ABCD'
def pair(l, code='3939', forge=False):
    m2 = untlv(l.ask('POST', '/pair-setup', tlv((6, b'\1'), (0, b'\0')), pieces=7)); assert m2[6] == b'\2'
    a, pad = int.from_bytes(os.urandom(32), 'big'), lambda n: n.to_bytes(384, 'big')
    A, B = pow(5, a, N), int.from_bytes(m2[3], 'big')
    H = lambda *p: int.from_bytes(sha(*p), 'big')
    k, x, u = H(pad(N), pad(5)), H(m2[2], sha(b'Pair-Setup:', code.encode())), H(pad(A), pad(B))
    S = pow((B-k*pow(5, x, N)) % N, a+u*x, N); K = sha(S.to_bytes((S.bit_length()+7)//8, 'big'))
    M = sha(bytes(p ^ q for p, q in zip(sha(pad(N)), sha(b'\5'))), sha(b'Pair-Setup'), m2[2], pad(A), pad(B), K)
    m4 = untlv(l.ask('POST', '/pair-setup', tlv((6, b'\3'), (3, pad(A)), (4, M))))
    if code != '3939': assert m4 == {6: b'\4', 7: b'\2'}; return
    assert m4 == {6: b'\4', 4: sha(pad(A), M, K)}
    key = ChaCha20Poly1305(hkdf(K, 'Pair-Setup-Encrypt-Salt', 'Pair-Setup-Encrypt-Info'))
    sig = me.sign(hkdf(K, 'Pair-Setup-Controller-Sign-Salt', 'Pair-Setup-Controller-Sign-Info')+my_id+raw(me.public_key()))
    if forge: sig = bytes([sig[0] ^ 1])+sig[1:]
    m6 = untlv(l.ask('POST', '/pair-setup', tlv((6, b'\5'), (5, key.encrypt(label('PS-Msg05'), tlv((1, my_id), (3, raw(me.public_key())), (10, sig)), b'')))))
    if forge: assert m6 == {6: b'\6', 7: b'\2'}; return
    assert m6[6] == b'\6'
    s = untlv(key.decrypt(label('PS-Msg06'), m6[5], b''))
    ed25519.Ed25519PublicKey.from_public_bytes(s[3]).verify(s[10], hkdf(K, 'Pair-Setup-Accessory-Sign-Salt', 'Pair-Setup-Accessory-Sign-Info')+s[1]+s[3])
    return s[1], s[3]
def verify(l, car, stranger=False):
    e = x25519.X25519PrivateKey.generate()
    m2 = untlv(l.ask('POST', '/pair-verify', tlv((6, b'\1'), (3, raw(e.public_key()))))); assert m2[6] == b'\2'
    z = e.exchange(x25519.X25519PublicKey.from_public_bytes(m2[3])); key = ChaCha20Poly1305(hkdf(z, 'Pair-Verify-Encrypt-Salt', 'Pair-Verify-Encrypt-Info'))
    s = untlv(key.decrypt(label('PV-Msg02'), m2[5], b'')); assert s[1] == car[0]
    ed25519.Ed25519PublicKey.from_public_bytes(car[1]).verify(s[10], m2[3]+car[0]+raw(e.public_key()))
    who = ed25519.Ed25519PrivateKey.generate() if stranger else me
    m4 = untlv(l.ask('POST', '/pair-verify', tlv((6, b'\3'), (5, key.encrypt(label('PV-Msg03'), tlv((1, my_id), (10, who.sign(raw(e.public_key())+my_id+m2[3]))), b'')))))
    if stranger: assert m4 == {6: b'\4', 7: b'\2'}; return
    assert m4 == {6: b'\4'}
    l.on(hkdf(z, 'Control-Salt', 'Control-Write-Encryption-Key'), hkdf(z, 'Control-Salt', 'Control-Read-Encryption-Key'))
    return z
def auth(l):
    e = x25519.X25519PrivateKey.generate(); mine = raw(e.public_key())
    b = l.ask('POST', '/auth-setup', b'\1'+mine); theirs = b[:32]; n = struct.unpack('>I', b[32:36])[0]
    assert b[36:36+n] == open(work+'/data/cert.p7b', 'rb').read(); m = struct.unpack('>I', b[36+n:40+n])[0]; sig = b[40+n:]; assert m == len(sig) == 128
    z = e.exchange(x25519.X25519PublicKey.from_public_bytes(theirs)); d = lambda s: hashlib.sha1(s+z).digest()[:16]
    sig = Cipher(algorithms.AES(d(b'AES-KEY')), modes.CTR(d(b'AES-IV'))).decryptor().update(sig)
    pub = serialization.load_pem_private_key(open(work+'/data/key.pem', 'rb').read(), None).public_key()
    pub.verify(sig, hashlib.sha1(theirs+mine).digest(), padding.PKCS1v15(), Prehashed(hashes.SHA1()))
def picture(size):
    f = work+f'/{size}.mp4'
    subprocess.check_call(['ffmpeg', '-v', 'error', '-y', '-f', 'lavfi', '-i', f'testsrc=size={size}:rate=10:duration=1', '-pix_fmt', 'yuv420p', '-c:v', 'libx264', '-profile:v', 'high', f])
    b = open(f, 'rb').read(); i = b.index(b'avcC'); box = b[i-4:i-4+struct.unpack('>I', b[i-4:i])[0]]
    p = subprocess.check_output(['ffprobe', '-v', 'error', '-show_entries', 'packet=pos,size', '-of', 'csv=p=0', f]).decode().split()
    return box, [b[int(q):int(q)+int(s)] for s, q in (x.strip(',').split(',') for x in p)]
canvas = 748                                               # the same width in both layouts: 504 lines keep the phone's own scale
def config(height, body=b'', x=0):
    header = bytearray(128)
    struct.pack_into('<IB', header, 0, len(body), 1)
    struct.pack_into('<ff', header, 16, canvas, 856)
    struct.pack_into('<ffff', header, 32, x, 0, 748 if height == 856 else canvas, height)
    return header + body
def stream(port, z, id, size, spoil=False):
    s = socket.create_connection((HOME, port)); key = ChaCha20Poly1305(hkdf(z, f'DataStream-Salt{id}', 'DataStream-Output-Encryption-Key'))
    box, pics = picture(size); head = lambda n, op: struct.pack('<IB', n, op)+os.urandom(123)
    seq = 0
    def send_pictures(prefix=b''):
        nonlocal seq
        b = prefix
        for i, p in enumerate(pics):
            h = head(len(p)+16, 0); c = key.encrypt(struct.pack('<IQ', 0, seq), p, h); seq += 1
            if spoil: b += h+bytes(16)+c[16:]
            b += h+c
            if i == 2: b += head(0, 2)
        for i in range(0, len(b), 1500): s.sendall(b[i:i+1500])
    send_pictures(head(len(box)-8, 1)+box[8:] if spoil else config(856, box[8:]))
    return s, len(pics), send_pictures
if zoom:
    with open(work+'/data/map-view', 'wb') as settings:
        settings.write(b'DABCH')   # the former AMap preset with 800x600, migrated to the standard scene, two steps closer
try: os.remove(work+'/data/radio-tile')
except FileNotFoundError: pass
prog = subprocess.Popen([host, work+'/data', '60'], stdout=subprocess.PIPE, text=True)
map_stop = threading.Event()
map_thread = None
map_error = []
try:
    port = 0
    while not port:
        t = prog.stdout.readline(); assert t; port = int(t.split()[1]) if t.startswith('port') else 0
    junk = Line(port); junk.s.sendall(b'\0'*20000)
    try: assert not junk.s.recv(10)
    except ConnectionResetError: pass
    l = Line(port); l.ask('OPTIONS', '*'); l.ask('SETUP', '/1', {}, 470); l.ask('POST', '/auth-setup', b'x', 500)
    assert pair(l, '1234') is None and pair(l, forge=True) is None
    car = pair(l); verify(l, car, stranger=True); l.s.close()
    # A second visit: paired already, everything on one line.
    l = Line(port); info = l.ask('GET', '/info', {'qualifier': ['txtAirPlay']}); auth(l); z = verify(l, car); info2 = l.ask('GET', '/info'); assert info == info2
    d = {x['type']: x for x in info['displays']}
    tile = bool(os.environ.get('LIVE_TILE'))
    assert info['nightMode'] is bool(zoom)
    for which, live in ((110, tile), (111, False)):
        screen = d[which]
        assert screen['uiAppearanceMode'] == screen['mapAppearanceMode'] == int(bool(zoom))
        if which == 111: assert screen['nightMode'] is bool(zoom)
        assert screen['initialViewArea'] == 0 and screen['adjacentViewAreas'] == ([1] if live else [])
        assert len(screen['viewAreas']) == (2 if live else 1)
        if which == 110:
            assert all(v['viewAreaTransitionControl'] == live for v in screen['viewAreas'])
    if tile:
        for i, (height, top) in enumerate(((856, 0), (504, 0))):
            area = d[110]['viewAreas'][i]
            assert area['safeArea']['drawUIOutsideSafeArea'] is False      # true takes the round corners away
            for rect, y in ((area, 0), (area['safeArea'], top)):
                assert (rect['originXPixels'], rect['originYPixels'], rect['widthPixels'], rect['heightPixels']) == (0, y, canvas, height-y)
    a = d[111]['viewAreas'][0]['safeArea']; assert (a['originXPixels'], a['originYPixels'], a['widthPixels'], a['heightPixels']) == ((215, 45, 370, 470) if zoom else (258, 54, 444, 564)), a
    assert (d[110]['widthPixels'], d[110]['heightPixels']) == (canvas, 856)
    assert (d[111]['widthPixels'], d[111]['heightPixels']) == tuple(map(int, map_size.split('x'))) and d[111]['initialURL'] == map_url
    assert d[111]['properties'] == ['Instrument Cluster'] and d[111]['features'] == 0 and d[111]['maxFPS'] == 30
    assert (d[111]['widthPhysical'], d[111]['heightPhysical']) == ((127, 96) if zoom else (165, 124))
    assert {'altScreen', 'viewAreas'} <= set(info['extendedFeatures'])
    assert all(x['audioOutputFormats'] == 0x800 for x in info['audioFormats'] if x['type'] == 101)    # of several the phone takes the lowest
    assert info['features'] == 0x6144540380 and info['modes']['appStates'][1]['speechMode'] == -1.0 and len(info['audioFormats']) == 8 and all(x['type'] < 102 and x['audioOutputFormats'] < 0x1000 for x in info['audioFormats']) and len(info['hidDevices'][0]['hidDescriptor']) == 109
    icon = info['oemIcons'][0]; assert info['oemIconVisible'] is True and info['oemIconLabel'] == 'VoCarplay' and icon['imageData'][:4] == b'\x89PNG' and struct.unpack('>II', icon['imageData'][16:24]) == (120, 120) == (icon['widthPixels'], icon['heightPixels'])
    l.ask('SETUP', 'rtsp://x/1', b'nope', 400); l.ask('SETUP', '/1', b'bplist00'+b'\xff'*60, 400)
    t = socket.socket(KIND, socket.SOCK_DGRAM); t.bind((HOME, 0)); t.settimeout(5)
    s = l.ask('SETUP', '/1', {'timingPort': t.getsockname()[1], 'features': ['viewAreas', 'altScreen'], 'name': 'Private Name', 'keepAliveLowPower': True}, pieces=11)
    assert 'altScreen' in s['enabledFeatures'] and s['keepAlivePort']
    q, a = t.recvfrom(99); assert len(q) == 32 and q[1] == 210 and a[1] == s['timingPort']; now = 0xEE00000012345678
    t.sendto(bytes([128, 211, 0, 7])+bytes(4)+q[24:]+struct.pack('>QQ', now, now), a)
    time.sleep(.2); t.sendto(bytes([128, 210, 0, 7])+bytes(20)+b'ABCDEFGH', a)
    while True:
        r = t.recv(99)
        if r[1] == 211: break
    x, y = struct.unpack('>QQ', r[16:]); assert r[8:16] == b'ABCDEFGH' and 0 <= x-now < 1 << 32 and y >= x, (hex(x), hex(now))
    def answerClock():      # the phone answers the clock every second, also during the long pauses below
        try:
            while True:
                q, a = t.recvfrom(99)
                if len(q) == 32 and q[1] == 210:
                    t.sendto(bytes([128, 211, 0, 7]) + bytes(4) + q[24:] + struct.pack('>QQ', now, now), a)
        except OSError:
            pass
    threading.Thread(target=answerClock, daemon=True).start()
    e = Line(s['eventPort']); e.on(hkdf(z, 'Events-Salt', 'Events-Read-Encryption-Key'), hkdf(z, 'Events-Salt', 'Events-Write-Encryption-Key'))
    big = 17293822569102704642
    m = l.ask('SETUP', '/1', {'streams': [{'type': 110, 'streamConnectionID': big}]})['streams'][0]
    l.ask('RECORD', '/1')
    said = [e.message() for _ in range(6)]; assert all(x[0] == 'POST /command RTSP/1.0' for x in said)
    commands = [plistlib.loads(x[2]) for x in said]
    assert [x['type'] for x in commands] == ['showUI', 'setNightMode', 'updateViewArea', 'forceKeyFrame', 'setNightMode', 'uiAppearanceUpdate']
    assert commands[0]['params'] == {'uuid': d[111]['uuid'], 'url': map_url}
    def map_theme(dark):
        return {'type': 'setNightMode', 'params': {'uuid': d[111]['uuid'], 'nightMode': dark}}
    def main_theme(dark):
        return [{'type': 'setNightMode', 'params': {'nightMode': dark}},
                {'type': 'uiAppearanceUpdate', 'params': {'uuid': d[110]['uuid'], 'appearanceMode': int(dark), 'appearanceSetting': 0}}]
    assert commands[1] == map_theme(bool(zoom)) and commands[4:] == main_theme(bool(zoom))
    assert commands[2]['params'] == {'uuid': d[111]['uuid'], 'viewAreaIndex': 0, 'animationDurationMillis': 0, 'adjacentViewAreas': []}
    map_replies = set()
    def acknowledge(headers, status=200):
        seq = headers['CSeq']
        map_replies.add(int(seq))
        e.send(f"RTSP/1.0 {status} Reply\r\nCSeq: {seq}\r\n\r\n".encode())
    for _, headers, _ in said:
        acknowledge(headers)
    e.ask('POST', '/command', {'type': 'x'})
    # Another verified control line can inspect the receiver, but it cannot mutate
    # the currently owned streams or playback state.
    other = Line(port)
    verify(other, car)
    other.ask('SETUP', '/1', {'streams': [{'type': 110, 'streamConnectionID': 42}]}, 455)
    other.ask('TEARDOWN', '/1', {'streams': [{'type': 110}]}, 455)
    other.ask('RECORD', '/1', want=455)
    other.ask('POST', '/command', {'type': 'duckAudio'}, 455)
    other.ask('POST', '/feedback', want=455)
    other.s.close()
    s1, main_frames, send_main = stream(m['dataPort'], z, big, f'{canvas}x856')
    n1 = main_frames
    def layout(height):
        s1.sendall(config(height))
        send_main()
        return main_frames
    said = []
    deferred = []
    expected_theme = main_theme(not zoom) + [map_theme(not zoom)]
    changed_theme, accepted_theme = [], []
    refused_appearance = False
    while len(said) < 12 or len(accepted_theme) < 3:
        _, headers, body = e.message()
        cmd = plistlib.loads(body)
        if cmd['type'] in ('setNightMode', 'uiAppearanceUpdate'):
            changed_theme.append(cmd)
            if zoom and cmd == expected_theme[1] and not refused_appearance:
                refused_appearance = True
                acknowledge(headers, 400)
            else:
                accepted_theme.append(cmd)
                acknowledge(headers)
        else:
            deferred.append(int(headers['CSeq']))
            said.append(cmd)
    assert changed_theme == expected_theme + ([expected_theme[1]] if zoom else []), changed_theme
    at = lambda b: (b[1], b[2] | b[3] << 8, b[4] | b[5] << 8)
    touches = [x['hidReport'] for x in said if x['type'] == 'hidSendReport' and x['uuid'] == '2a2a2a2a' and len(x['hidReport']) == 12]
    # The first finger alone, exactly as before: reports where the second one is not down and at the origin.
    fingers = [at(b) for b in touches if b[6:] == bytes([1, 0, 0, 0, 0, 0])]
    assert fingers[:3] == [(1, 100, 200), (1, 310, 510), (0, 310, 510)] and {'type': 'forceKeyFrame', 'params': {'uuid': d[110]['uuid']}} in said, said
    # Both fingers down at once: the second one carries its own place.
    both = [b for b in touches if b[1] == 1 and b[7] == 1]
    assert both and (both[0][8] | both[0][9] << 8, both[0][10] | both[0][11] << 8) == (600, 400), both
    keys = [x['hidReport'] for x in said if x['type'] == 'hidSendReport' and x['uuid'] == '2a2a2a2c']; assert keys == [b'\3', b'\0', b'\4', b'\0', b'\5', b'\0'], keys
    m = l.ask('SETUP', '/1', {'streams': [{'type': 111, 'streamConnectionID': 7}, {'type': 100, 'audioType': 'media', 'audioFormat': 0x800, 'streamConnectionID': 9}, {'type': 130}]})['streams']
    assert [x['type'] for x in m] == [111, 100] and m[1]['streamConnectionID'] == 9
    s2, map_frames, send_map = stream(m[0]['dataPort'], z, 7, map_size, spoil=True)
    n2 = map_frames
    # The other scenarios exercise themes, zoom, layouts and audio for many
    # seconds. A connected navigation app continues sending valid pictures
    # during these pauses. Keep their map stream alive independently of the
    # main/control traffic; the isolated watchdog tests exercise a stalled map.
    s2.settimeout(2)
    def map_stream():
        global n2
        try:
            while not map_stop.wait(1):
                send_map()
                n2 += map_frames
        except OSError as error:
            map_error.append(error)
    map_thread = threading.Thread(target=map_stream, daemon=True)
    map_thread.start()
    def next_map_command(status=200):
        head, headers, body = e.message()
        assert head == 'POST /command RTSP/1.0'
        cmd = plistlib.loads(body)
        acknowledge(headers, status)
        assert cmd['params']['uuid'] == d[111]['uuid'], cmd
        return cmd
    for _ in range(3):
        assert next_map_command() == commands[0]
        assert next_map_command() == map_theme(not zoom)
        assert next_map_command() == commands[2]
    if zoom:
        # The saved scale was advertised with the viewport, so only later live changes
        # send relative commands. Changing the scene itself waits for a reconnect.
        pending=work+'/data/map-view.next'
        with open(pending, 'wb') as settings:
            settings.write(b'BDACJ2A3')
        os.replace(pending, work+'/data/map-view')
        # A refused step is retried in the same direction; it cannot advance the acknowledged scale.
        assert next_map_command(400) == {'type': 'changeMapZoomLevel', 'params': {'uuid': d[111]['uuid'], 'zoomDirection': 0}}
        for _ in range(2):
            assert next_map_command() == {'type': 'changeMapZoomLevel', 'params': {'uuid': d[111]['uuid'], 'zoomDirection': 0}}
        pending_display = next(x for x in l.ask('GET', '/info')['displays'] if x['type'] == 111)
        assert pending_display['initialURL'] == map_url and pending_display['widthPhysical'] == 127
        # Returning to the negotiated scale reverses those steps without re-opening the map scene.
        with open(pending, 'wb') as settings:
            settings.write(b'ADBCH2C3')
        os.replace(pending, work+'/data/map-view')
        for _ in range(2):
            assert next_map_command() == {'type': 'changeMapZoomLevel', 'params': {'uuid': d[111]['uuid'], 'zoomDirection': 1}}
        current = next(x for x in l.ask('GET', '/info')['displays'] if x['type'] == 111)
        assert current['initialURL'] == map_url and current['widthPhysical'] == 127 and current['heightPhysical'] == 96
    if tile:
        uuid = d[110]['uuid']
        scenario = os.getenv('LIVE_TILE')
        def reply(seq=None, status=200):
            cseq = '' if seq is None else f'CSeq: {seq}\r\n'
            e.send(f"RTSP/1.0 {status} Reply\r\n{cseq}\r\n".encode())
        def update(index, allow_key=False):
            while True:
                head, headers, body = e.message()
                assert head == 'POST /command RTSP/1.0'
                cmd = plistlib.loads(body)
                seq = int(headers['CSeq'])
                if allow_key and cmd == {'type': 'forceKeyFrame', 'params': {'uuid': uuid}}:
                    reply(seq)
                    continue
                assert cmd == {'type': 'updateViewArea', 'params': {
                    'uuid': uuid, 'viewAreaIndex': index, 'adjacentViewAreas': [1-index], 'animationDurationMillis': 10}}, cmd
                return seq
        def settle():
            e.ask('POST', '/command', {'type': 'x'})
            time.sleep(.15)  # the simulated renderer also has to see the new picture
        def request(params):
            l.ask('POST', '/command', {'type': 'requestViewArea', 'params': params})
        # The radio moved to its tile with both streams running and both fingers down.
        for remaining in (1, 0):
            report = plistlib.loads(e.message()[2])
            assert report['type'] == 'hidSendReport' and report['uuid'] == '2a2a2a2a'
            assert report['hidReport'][1] + report['hidReport'][7] == remaining
        first = update(1)                             # radio initiated; no dock press
        reply(900, 400)                               # unrelated and malformed numbers cannot consume a slot
        reply('bad')
        reply(deferred[1])                            # out of order, followed by delayed HID and key frame replies
        for i in range(deferred[0], first):
            if i != deferred[1] and i not in map_replies: reply(None, 400 if i == deferred[0] else 200)
        if scenario == 'geometry':
            n1 += layout(505)                         # changed rectangle, unchanged coded dimensions, no ACK
            time.sleep(2.8)
        else:
            reply()                                   # the phone omits CSeq
            n1 += layout(504)
        settle()
        request({'uuid': d[111]['uuid'], 'viewAreaIndex': 0})
        request({'uuid': uuid})
        request({'uuid': uuid, 'viewAreaIndex': 9})
        request({'uuid': uuid, 'viewAreaIndex': 0})
        reply(update(0))
        n1 += layout(856)
        settle()
        # CN returns to its own app page; the host asserts the radio did not change its rectangle.
        request({'uuid': uuid, 'viewAreaIndex': 1})
        settle()
        # A later swipe by the radio is a separate, real resize.
        open(work+'/data/radio-tile', 'w').close()
        last = update(1)
        if scenario == 'early':
            reply(last)
            n1 += layout(504)
            settle()
            # The phone follows an early expansion, but the radio cancels it this time.
            request({'uuid': uuid, 'viewAreaIndex': 0})
            reply(update(0))
            n1 += layout(856)
            reply(update(1, allow_key=True))          # recover the actual tile, not the requested whole screen
            n1 += layout(504)
            settle()
        else:
            if scenario == 'timeout':
                reply(last)                            # ACK with the old (whole) VideoConfig still in force
            elif scenario == 'silent':
                s1.sendall(config(504, x=float('nan')) + config(504, x=1))  # no ACK, invalid geometry
            elif scenario == 'render':
                reply(last)
                n1 += layout(504)                      # picture arrives but the renderer stays on the old layout
            elif scenario == 'no-frame':
                reply(last)
                s1.sendall(config(504))                # geometry alone is insufficient
            else:
                reply(last, 400)                       # the phone explicitly refuses the real shrink
            restore = update(0, allow_key=True)         # bounded recovery to a known whole picture
            if scenario == 'silent':
                reply()                               # late success belongs to the original shrink
                n1 += layout(856)                     # recovery itself has no ACK
                time.sleep(2.8)
            else:
                reply(restore)
                n1 += layout(856)
            settle()
    assert l.ask('POST', '/feedback') == {'streams': [{'type': 100, 'sampleRate': 44100}]}
    # Music: two channels, highest byte first. The third packet is lost, the fifth comes twice.
    def sound(port, id, n, seq, value, count):
        key = ChaCha20Poly1305(hkdf(z, f'DataStream-Salt{id}', 'DataStream-Output-Encryption-Key')); h = struct.pack('>BBHI4s', 128, 96, seq, 1000+n*count, b'ssrc')
        body = struct.pack(f'>{count}h', *[value+i for i in range(count)]); c = struct.pack('<Q', n); u.sendto(h+key.encrypt(bytes(4)+c, body, h[4:])+c, (HOME, port))
    u = socket.socket(KIND, socket.SOCK_DGRAM); u.bind((HOME, 0)); u.settimeout(5)
    if zoom:
        # A final navigation datagram may follow the control-line TEARDOWN.
        # A new stream with the same PCM format must also preserve the unread tail.
        def directions(id):
            return l.ask('SETUP', '/1', {'streams': [{'type': 101, 'audioType': 'navigation', 'audioFormat': 0x800, 'streamConnectionID': id}]})['streams'][0]['dataPort']
        def end_directions():
            l.ask('TEARDOWN', '/1', {'streams': [{'type': 101}]})
        d = directions(91)
        sound(d, 91, 0, 10, 2000, 320)
        end_directions()
        sound(d, 91, 1, 11, 3000, 320)
        d = directions(92)
        sound(d, 92, 0, 20, 4000, 320)
        end_directions()
        time.sleep(.20)
        assert l.ask('POST', '/feedback') == {'streams': [{'type': 100, 'sampleRate': 44100}]}
    for n in (0, 1, 3, 4, 4): sound(m[1]['dataPort'], 9, n, (65534+n) & 65535, -300+1000*n, 704)
    time.sleep(.4); f = l.ask('POST', '/feedback')['streams'][0]
    assert f['streamConnectionID'] == 9 and f['sampleRate'] == 44100 and 1000 <= f['sampleTime'] < 60000 and f['timestamp'] % 2**64 > now, f
    l.ask('TEARDOWN', '/1', {'streams': [{'type': 100}]})
    # A call: one channel, and the microphone back to our port.
    c = l.ask('SETUP', '/1', {'streams': [{'type': 100, 'audioType': 'telephony', 'audioFormat': 0x400, 'streamConnectionID': 77, 'dataPort': u.getsockname()[1]}]})['streams'][0]
    sound(c['dataPort'], 77, 0, 5, 9000, 320); key = ChaCha20Poly1305(hkdf(z, 'DataStream-Salt77', 'DataStream-Input-Encryption-Key'))
    for n in range(2):
        b = u.recv(3000); assert b[0] == 128 and b[1] == 100 and struct.unpack('>HI', b[2:8]) == (n, n*441) and struct.unpack('<Q', b[-8:])[0] == n, b[:12]
        assert struct.unpack('>441h', key.decrypt(bytes(4)+b[-8:], b[12:-8], b[4:12])) == tuple(range(n*441, n*441+441)) and len(b) < 1300
    l.ask('POST', '/command', {'type': 'requestUI'}); l.ask('POST', '/command', {'type': 'requestUI', 'params': {'url': 'x'*3000}})
    l.ask('POST', '/command', {'type': 'disableBluetooth', 'params': {'deviceID': 'AA:BB:CC:DD:EE:FF'}})
    owner = []
    while len(owner) < 7: owner.append(plistlib.loads(e.message()[2]))
    owner = [x['params']['resources'][0] if x['type'] == 'changeModes' else x['params']['hidReport'] if 'params' in x and 'hidReport' in x['params'] else x.get('hidReport') for x in owner if x['type'] != 'forceKeyFrame']
    assert [(x['resourceID'], x['transferType']) for x in owner if isinstance(x, dict)] == [(2, 3), (2, 4), (2, 3), (2, 1), (2, 2)], owner
    assert owner[0]['unborrowConstraint'] == 500 and owner[3]['takeConstraint'] == 500 and owner[3]['borrowConstraint'] == 100 and owner[5:] == [b'\1', b'\0'], owner
    l.ask('POST', '/command', {'type': 'modesChanged', 'params': {'resources': [{'resourceID': 1, 'entity': 1}, {'resourceID': 2, 'entity': 2, 'permanentEntity': 1}]}})
    l.ask('POST', '/command', {'type': 'duckAudio', 'params': {'durationMs': 250, 'volume': -14.5}}); l.ask('POST', '/command', {'type': 'unduckAudio', 'params': {'durationMs': 250}}); l.ask('POST', '/command', {'type': 'duckAudio', 'params': {'durationMs': -3, 'volume': -900}}); l.ask('POST', '/command', {'type': 'duckAudio'})
    l.ask('POST', '/command', {'type': 'modesChanged', 'params': {'long': 'y'*40000}}); l.ask('TEARDOWN', '/1', {'streams': [{'type': 100}]}); assert l.ask('POST', '/feedback') == b''
    map_stop.set(); map_thread.join(timeout=3)
    assert not map_thread.is_alive() and not map_error, map_error
    if recovery:
        def closed(line):
            line.s.settimeout(3)
            try: assert not line.s.recv(1)
            except ConnectionResetError: pass
            line.s.close()
        # The timing thread is still answering on the old port. Losing the event channel must
        # nevertheless end the session, and a new verified connection must be able to take over.
        e.s.close()
        closed(l)
        def connect_owner(main=False):
            line = Line(port)
            secret = verify(line, car)
            setup = line.ask('SETUP', '/1', {'timingPort': t.getsockname()[1], 'features': ['viewAreas', 'altScreen']})
            event = Line(setup['eventPort'])
            event.on(hkdf(secret, 'Events-Salt', 'Events-Read-Encryption-Key'), hkdf(secret, 'Events-Salt', 'Events-Write-Encryption-Key'))
            if main:
                screen = line.ask('SETUP', '/1', {'streams': [{'type': 110, 'streamConnectionID': 99}]})['streams'][0]
            line.ask('RECORD', '/1')
            # New event encryption and CSeq numbering start from scratch.
            for i in range(6 if main else 2):
                head, headers, body = event.message()
                assert head == 'POST /command RTSP/1.0' and int(headers['CSeq']) == i+1
                event.send(f"RTSP/1.0 200 OK\r\nCSeq: {headers['CSeq']}\r\n\r\n".encode())
            if main:
                video, frames, _ = stream(screen['dataPort'], secret, 99, f'{canvas}x856')
                return line,event,video,frames
            return line,event
        l2,e2 = connect_owner()
        l3,e3,video,n = connect_owner(main=True)
        closed(l2); e2.s.close()
        assert n == main_frames
        n1 += n
        time.sleep(.3)
        l3.ask('TEARDOWN', '/1', {}); l3.s.close(); video.close(); e3.s.close()
    else:
        l.ask('TEARDOWN', '/1', {}); l.s.close()
    time.sleep(.3)
    # Somebody without the key gets nothing and stops nobody.
    b = Line(port); b.ask('GET', '/info'); b.s.close()
finally:
    map_stop.set()
    if map_thread is not None: map_thread.join(timeout=3)
    time.sleep(.2); open(work+'/data/stop', 'w').close(); out = prog.communicate(timeout=20)[0]; print(out)
assert prog.returncode == 0
assert '[map] checking the instrument stream for a fresh picture' not in out, out
for key in (3, 4, 5):
    assert out.count(f'[events] duplicate media key {key} from Qt') == 1
for x in ('by -14 dB (1: not said) within 250 ms', 'by -144 dB (1: not said) within 0 ms', 'by 1 dB (1: not said) within 0 ms'): assert x in out, x
if tile:
    assert out.count("dock asks for full") == out.count("dock asks for Home") == 1
    assert 'status 400 CSeq present value 900' in out and 'CSeq invalid' in out
    assert 'status 400 CSeq absent' in out and 'matched 0 via none' in out
    assert '[view] area 0 accepted: 1' in out and 'VideoConfig canvas 748 x 856' in out
    assert 'radio moves to tile again' in out
    if scenario == 'early':
        assert 'ACK before HMI' in out and 'radio did not reach area 0' in out
        assert out.count('[view] asked for area') == 5
    elif scenario == 'geometry':
        assert 'area 1 confirmed by VideoConfig and picture' in out and 'area 748 x 505' in out and 'no reply, using the confirmed picture' in out
    else:
        assert re.search(rf'expected {first} head \d+ matched 0 via none', out)
    if scenario != 'early':
        assert out.count('[view] asked for area') == 4 and out.count('requesting area 0') == 1
        assert 'full area restored, using full-screen video for this session' in out
    if scenario == 'silent':
        assert 'invalid rectangle' in out and re.search(rf'expected {restore} head \d+ matched 0 via none', out)
        assert 'view request timed out' in out and 'no reply, using the confirmed picture' in out
    elif scenario in ('timeout', 'render', 'no-frame'):
        assert 'ACK without the matching picture' in out
    elif scenario != 'early':
        assert '[view] area 1 accepted: 0' in out
if zoom:
    assert re.search(r'\[theme\] part 1 CSeq \d+ status 400', out)
    assert re.search(r'\[map\] zoom CSeq \d+ status 400, acknowledged level 7', out)
    assert '[sound] stream 101: 2 packets, 0 lost, 0 late, 0 dropped' in out
    assert '[sound] stream 101: 1 packets, 0 lost, 0 late, 0 dropped' in out
    assert '[sound] continued directions with the same PCM layout' in out
    assert 'directions retained: turn 1 first 0 samples 960' in out
    directions_pcm = struct.unpack('<960h', open(work+'/data/directions', 'rb').read())
    assert directions_pcm == tuple(v+i for v in (2000, 3000, 4000) for i in range(320))
st = out.rsplit('status ', 1)[1]
sessions = 3 if recovery else 1
assert f'main {n1} {canvas}x856 map {n2} {map_size} broken {n2} audio {9 if zoom else 6} ended {sessions}' in st and f'paired 1 verified 1 chip 1 session {sessions} offers 1 live 1 events 1' in st, st
if recovery: assert '[session] the events line closed' in out and out.count('[events] open') == 3
p = struct.unpack('<3520h', open(work+'/data/sound', 'rb').read()[:7040]); music = lambda n: tuple(-300+1000*n+i for i in range(704))
assert p[:1408] == music(0)+music(1) and p[1408:2112] == (0,)*704 and p[2112:3520] == music(3)+music(4) and all(x in out for x in ('borrowed from the phone: 1', 'gets its sound back: 1', 'taken from the phone: 1', 'way 2: 1', 'of the sound: 2, for good 1'))
assert 'Private' not in out and my_id.decode() not in out
for f, want in (('map', f'{map_size.replace("x", ",")},{n2}'), ('main', f'{canvas},856,{main_frames}')):
    n = subprocess.check_output(['ffprobe', '-v', 'error', '-count_frames', '-show_entries', 'stream=nb_read_frames,width,height', '-of', 'csv=p=0', work+f'/data/{f}.h264']).decode().strip()
    assert n == want, (f, n, want)
print('OK')
