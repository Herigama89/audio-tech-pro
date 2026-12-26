"""Renders the Analog Desk skin mockup (2x): analog_desk.png"""
import math, time
import numpy as np
import cv2
from PIL import Image, ImageDraw, ImageFilter
from parts import *
from knobs2 import knob_style

S = 2
W1, H1 = 1440, 1060
W, H = W1 * S, H1 * S
t0 = time.time()

img = np.empty((H, W, 3), np.float32)
img[:] = (0.035, 0.038, 0.04)
ink = Image.new('RGBA', (W, H), (0, 0, 0, 0))          # silkscreen print
glow = Image.new('RGB', (W, H), (0, 0, 0))             # light from LEDs and displays (added, then bloomed)
di = ImageDraw.Draw(ink)
dg = ImageDraw.Draw(glow)
INK = (238, 236, 230, 240)       # white print on the black panel
LIGHT = (236, 233, 222, 240)     # light print on the dark bridge and bar

def s(v): return int(round(v * S))

def text(x, y, txt, size, fnt='bold', fill=INK, anchor='mm', spacing=0, draw=None):
    d = draw or di
    f = font(fnt, size * S)
    if spacing:
        # letter-spaced: draw char by char
        total = sum(d.textlength(c, font=f) for c in txt) + spacing * S * (len(txt) - 1)
        cx = s(x) - total / 2 if anchor[0] == 'm' else s(x)
        for c in txt:
            d.text((cx, s(y)), c, font=f, fill=fill, anchor='l' + anchor[1])
            cx += d.textlength(c, font=f) + spacing * S
        return
    d.text((s(x), s(y)), txt, font=f, fill=fill, anchor=anchor)

def put(rgb, a, x, y, shadow=(3, 6, 5, 0.55)):
    """x, y: top-left in 1x units"""
    X, Y = s(x), s(y)
    if shadow:
        dx, dy, bl, st = shadow
        drop_shadow(img, a, X, Y, s(dx), s(dy), s(bl), st)
    paste(img, rgb, a, X, Y)

def rect_fill(x, y, w, h, rgb):
    img[s(y):s(y + h), s(x):s(x + w)] = rgb

def inset(x, y, w, h, depth=0.6, r=3):
    """A recess: darkens toward its top/left edges (inner shadow)."""
    X, Y, Wd, Hd = s(x), s(y), s(w), s(h)
    yy, xx = np.mgrid[0:Hd, 0:Wd].astype(np.float32)
    e = np.minimum(yy, xx * 0.6 + 4) / S
    img[Y:Y + Hd, X:X + Wd] *= (1 - depth * np.exp(-e / 4))[..., None]

# ------------------------------------------------------------------ top bar
bar = np.empty((s(46), W, 3), np.float32)
grad = np.linspace(0.16, 0.09, s(46))[:, None, None]
bar[:] = grad
img[:s(46)] = bar
img[s(46):s(47)] = 0.0
text(18, 23, 'AUDIO TECH PRO', 12.5, 'xbold', anchor='lm', spacing=2.6, fill=LIGHT)
text(176, 23, 'CONSOLE', 10, 'semi', fill=(170, 172, 168, 255), anchor='lm', spacing=3)
x = 270
for label, value, col in [('RATE', '48.0k', (255, 70, 50)), ('BUFFER', '64', (255, 70, 50)), ('ROUND TRIP', '3.9ms', (255, 176, 50)), ('CPU', '23%', (110, 255, 100))]:
    rect_fill(x, 8, 78, 31, (0.015, 0.015, 0.016)); inset(x, 8, 78, 31, 0.5)
    text(x + 6, 15, label, 6.5, 'semi', fill=(140, 142, 138, 255), anchor='lm', spacing=0.8)
    for d, fill in ((dg, col), (di, tuple(min(255, int(c * 0.9 + 60)) for c in col) + (255,))):
        text(x + 6, 29, value, 13, 'mono', fill=fill, anchor='lm', draw=d)
    x += 86
text(628, 23, 'Quantum HD 2  +  DAW device', 10, 'semi', fill=(160, 163, 158, 255), anchor='lm')
bx = W1 - 18
for label in ['SKIN: ANALOG DESK', 'SESSION', 'PLUGINS', 'AUDIO SETUP'][::1]:
    tw = len(label) * 6.8 + 22
    bx -= tw
    sw_rgb, sw_a = switch(int(tw * S / S), 30, (0.2, 0.21, 0.22), False)
    sw_rgb = cv2.resize(sw_rgb, (s(tw), s(28))); sw_a = cv2.resize(sw_a, (s(tw), s(28)))
    put(sw_rgb, sw_a, bx, 9, (1, 2, 2, 0.6))
    text(bx + tw / 2, 23, label, 8.5, 'bold', anchor='mm', spacing=0.6, fill=LIGHT)
    bx -= 8

# ------------------------------------------------------------------ the desk
DESK_Y = 54
MOD_W = 94
FACE_Y, FACE_END = 160, 1000

RED = (0.80, 0.08, 0.07); WHITE = (0.92, 0.91, 0.88)
BLACK = WHITE; BLUE = RED; GREEN = WHITE; CREAM = WHITE; BROWN = WHITE; GREY = RED
# (black rubber knobs; the centre and pointer are red or white)
# (Harrison-style caps: red gain, golden HPF, cream cue sends, blue FX, green pan)

knob_cache = {}
def knob_img(size, cap, angle, line=(0.96, 0.95, 0.9)):
    key = (size, cap, angle, line)
    if key not in knob_cache:
        knob_cache[key] = knob_style('rubber', s(size), cap, angle)
    return knob_cache[key]

def place_knob(cx, cy, size, cap, value, label, line=(0.96, 0.95, 0.9), bipolar=False):
    ang = round(-135 + value * 270)
    rgb, a = knob_img(size, cap, ang, line)
    # printed scale dots
    for i in range(11):
        t = math.radians(-135 + i * 27 - 90)
        rr = size / 2 + 4.5
        px, py = cx + math.cos(t) * rr, cy + math.sin(t) * rr
        big = i in (0, 5, 10)
        rd = 1.25 if big else 0.85
        di.ellipse([s(px - rd), s(py - rd), s(px + rd), s(py + rd)], fill=INK)
    put(rgb, a, cx - size / 2, cy - size / 2, (3, 6, 5, 0.75))
    if label:
        text(cx, cy - size / 2 - 9, label, 7.2, 'xbold', spacing=0.7)

def lit_switch(x, y, w, h, colour, on, label=None, sub=None):
    rgb, a = switch(s(w), s(h), colour, on)
    rgb = cv2.resize(rgb, (s(w), s(h))); a = cv2.resize(a, (s(w), s(h)))
    put(rgb, a, x, y, (1, 2.5, 2, 0.6))
    if on:
        dg.rounded_rectangle([s(x - 1), s(y - 1), s(x + w + 1), s(y + h + 1)], radius=s(2),
                             fill=tuple(int(c * 255) for c in colour))
    if label:
        text(x + w / 2, y + h + 7, label, 6.8, 'xbold', spacing=0.4)
    if sub:
        text(x + w / 2, y + h + 15, sub, 5.8, 'semi', fill=(190, 188, 182, 230))

def lcd(x, y, w, h, tag, name, amber):
    rect_fill(x, y, w, h, (0.012, 0.016, 0.013))
    inset(x, y, w, h, 0.7)
    # glass
    img[s(y):s(y + h / 2), s(x):s(x + w)] += 0.025
    if name:
        col = (255, 70, 55) if amber else (235, 235, 240)
        tagc = (170, 50, 40, 255) if amber else (140, 140, 146, 255)
        text(x + 4, y + h / 2 + 0.5, tag, 6, 'mono', fill=tagc, anchor='lm')
        tx = x + 4 + len(tag) * 4 + 3
        text(tx, y + h / 2 + 0.5, name, 8.2, 'mono', fill=col, anchor='lm', draw=dg)
        text(tx, y + h / 2 + 0.5, name, 8.2, 'mono', fill=tuple(min(255, c + 40) for c in col) + (255,), anchor='lm')
    else:
        text(x + 4, y + h / 2 + 0.5, tag + '  - -', 6.5, 'mono', fill=(60, 66, 62, 255), anchor='lm')

def scribble(cx, y, w, name, tilt):
    h = 22
    tape = np.empty((s(h), s(w), 3), np.float32)
    tape[:] = (0.93, 0.91, 0.84)
    tape *= (1 + 0.03 * cv2.GaussianBlur(RNG.normal(0, 1, tape.shape[:2]).astype(np.float32), (0, 0), 1.2))[..., None]
    tape[:, :s(1.5)] *= 0.85; tape[:, -s(1.5):] *= 0.85
    timg = Image.fromarray((np.clip(tape, 0, 1) * 255).astype(np.uint8)).convert('RGBA')
    td = ImageDraw.Draw(timg)
    f = font('marker', 12.5 * S)
    td.text((timg.width / 2, timg.height / 2 + s(1)), name, font=f, fill=(25, 40, 110, 255), anchor='mm')
    timg = timg.rotate(tilt, resample=Image.BICUBIC, expand=True)
    arr = np.asarray(timg).astype(np.float32) / 255
    put(arr[..., :3], arr[..., 3], cx - arr.shape[1] / S / 2, y - (arr.shape[0] / S - h) / 2, (0.5, 1.5, 1.5, 0.5))

def vu(cx, y, w, h, frac, label='VU'):
    face = vu_meter(s(w), s(h), frac, label, base_rgb=(0.95, 0.95, 0.93))
    face = cv2.resize(face, (s(w), s(h)))
    bz, ba = bezel(s(w + 10), s(h + 10), radius=5)
    bz = cv2.resize(bz, (s(w + 10), s(h + 10))); ba = cv2.resize(ba, (s(w + 10), s(h + 10)))
    x = cx - w / 2
    paste(img, face, np.ones(face.shape[:2], np.float32), s(x), s(y))
    put(bz, ba, x - 5, y - 5, (1.5, 3, 3, 0.6))
    # warm backlight spill
    dg.rectangle([s(x + 4), s(y + h - 6), s(x + w - 4), s(y + h - 2)], fill=(40, 40, 44))

SCALE = [(10, 0), (5, 0.11), (0, 0.23), (-5, 0.35), (-10, 0.47), (-20, 0.64), (-30, 0.76), (-40, 0.86), (-60, 0.94), (-80, 1)]
def frac(db):
    for (a, fa), (b, fb) in zip(SCALE, SCALE[1:]):
        if a >= db >= b:
            return fa + (a - db) / (a - b) * (fb - fa)
    return 1.0

def fader(cx, top, length, db, cap_body=(0.88, 0.87, 0.84), line=(0.05, 0.05, 0.05)):
    # slot
    sx = cx + 8
    rect_fill(sx - 3.5, top - 8, 7, length + 16, (0.01, 0.01, 0.012))
    inset(sx - 3.5, top - 8, 7, length + 16, 0.5)
    img[s(top + length + 7):s(top + length + 8), s(sx - 3.5):s(sx + 3.5)] += 0.12
    # printed scale
    for val, label in [(10, '+10'), (5, '+5'), (0, '0'), (-5, '5'), (-10, '10'), (-20, '20'), (-30, '30'), (-40, '40'), (-60, '60'), (-80, '∞')]:
        yy = top + frac(val) * length
        bold = val == 0
        di.rectangle([s(sx - 19), s(yy - (0.7 if bold else 0.45)), s(sx - (10 if bold else 12)), s(yy + (0.7 if bold else 0.45))], fill=INK)
        di.rectangle([s(sx + 9), s(yy - 0.45), s(sx + 14), s(yy + 0.45)], fill=INK)
        text(sx - 22, yy, label, 7 if not bold else 8, 'xbold' if bold else 'bold', anchor='rm',
             fill=(255, 255, 255, 255) if bold else INK)
    for val in (-2.5, -7.5, -15):
        yy = top + frac(val) * length
        di.rectangle([s(sx - 16), s(yy - 0.4), s(sx - 12), s(yy + 0.4)], fill=INK)
    # cap
    key = ('fader', cap_body, line)
    if key not in knob_cache:
        knob_cache[key] = fader_cap(s(30), s(48), cap_body, line)
    rgb, a = knob_cache[key]
    yy = top + frac(db) * length
    put(rgb, a, sx - 15, yy - 24, (2, 12, 6, 0.75))

# ------------------------------------------------------------------ modules
def faceplate(x, w, y0=FACE_Y, y1=FACE_END):
    X, Wd, Y0, Y1 = s(x), s(w), s(y0), s(y1)
    plate = brushed(Y1 - Y0, Wd, (0.085, 0.085, 0.09), amount=0.06)
    yy = np.linspace(0, 1, Y1 - Y0)[:, None]
    xx = np.linspace(0, 1, Wd)[None, :]
    plate *= (1.15 - 0.30 * yy)[..., None]
    plate += (0.035 * np.exp(-((xx - 0.32) / 0.18) ** 2))[..., None]
    plate[:, :s(1.5)] += 0.09        # lit left edge
    plate[:, -s(2):] *= 0.4          # shadowed right edge
    plate[:s(1.5)] += 0.08
    img[Y0:Y1, X:X + Wd] = np.clip(plate, 0, 1)

def bridge(x, w):
    X, Wd = s(x), s(w)
    b = brushed(s(100), Wd, (0.09, 0.095, 0.10), vertical=False, amount=0.03)
    yy = np.linspace(0, 1, s(100))[:, None, None]
    b *= (1.25 - 0.5 * yy)
    b[:s(1.5)] += 0.12
    b[-s(4):] *= 0.35
    img[s(DESK_Y):s(DESK_Y + 100), X:X + Wd] = np.clip(b, 0, 1)

def armrest(x, w):
    wd = leather(s(56), s(w))
    img[s(1000):s(1056), s(x):s(x + w)] = wd

def screw_at(cx, cy):
    key = 'screw'
    if key not in knob_cache:
        knob_cache[key] = screw(s(9))
    rgb, a = knob_cache[key]
    put(rgb, a, cx - 4.5, cy - 4.5, (0.5, 1, 1, 0.5))

def input_strip(x, o):
    cx = x + MOD_W / 2
    faceplate(x, MOD_W)
    screw_at(x + 8, FACE_Y + 8); screw_at(x + MOD_W - 8, FACE_Y + 8)
    screw_at(x + 8, FACE_END - 8); screw_at(x + MOD_W - 8, FACE_END - 8)
    vu(cx, DESK_Y + 16, 76, 58, o['level'])
    text(cx, DESK_Y + 88, o['num'], 7.5, 'xbold', spacing=1.2, fill=(190, 192, 188, 255))
    scribble(cx, 176, 80, o['name'], o.get('tilt', 0))
    slots = o.get('slots', [])
    for i in range(4):
        tag = 'PRE' if i == 0 else str(i)
        lcd(x + 6, 210 + i * 23, MOD_W - 12, 19, tag, slots[i] if i < len(slots) else None, amber=(i == 0))
    if not o.get('bus'):
        sw = [('48V', (1.0, 0.15, 0.10), o.get('phantom'), None), ('PAD', (1.0, 0.15, 0.10), o.get('pad'), '-20dB'),
              ('Ø', (0.95, 0.95, 0.97), o.get('phase'), None), ('HPF', (0.95, 0.95, 0.97), o.get('hpf'), None)]
        for i, (label, col, on, sub) in enumerate(sw):
            lit_switch(x + 7 + i * 21, 312, 17, 12, col, bool(on), label, sub)
    ky = 382
    for k in o['knobs']:
        label, cap, val, size = k[0], k[1], k[2], (k[3] if len(k) > 3 else 38)
        line = (0.08, 0.08, 0.08) if cap in (BLACK, GREEN) else (0.96, 0.95, 0.9)
        place_knob(cx, ky, size + 6, cap, val, label, line)
        ky += 56 if size <= 40 else 62
    lit_switch(x + 14, 700, 28, 14, (0.95, 0.95, 0.97), bool(o.get('solo')), 'SOLO')
    lit_switch(x + MOD_W - 42, 700, 28, 14, (1.0, 0.15, 0.10), bool(o.get('cut')), 'CUT')
    # fader plate
    img[s(732):s(994), s(x + 3):s(x + MOD_W - 3)] = brushed(s(262), s(MOD_W - 6), (0.17, 0.17, 0.18), amount=0.05)
    inset(x + 3, 732, MOD_W - 6, 262, 0.25)
    fader(cx - 6, 752, 226, o['db'], cap_body=o.get('cap', (0.88, 0.87, 0.84)), line=o.get('line', (0.05, 0.05, 0.05)))
    armrest(x, MOD_W)
    plate(cx, 1028, o['num'], (('+' if o['db'] > 0 else '') + f"{o['db']:.1f}" if o['db'] > -79 else '-∞') + ' dB')

def plate(cx, cy, title, value, w=74):
    # an engraved brass plate on the armrest
    h = 30
    rgb, a = switch(s(w), s(h), (0.78, 0.78, 0.80), False)
    rgb = cv2.resize(rgb, (s(w), s(h))); a = cv2.resize(a, (s(w), s(h)))
    yy = np.linspace(0, 1, s(h))[:, None, None]
    brass = brushed(s(h), s(w), (0.66, 0.66, 0.68), vertical=False, amount=0.05) * (1.15 - 0.35 * yy)
    rgb = np.clip(brass + 0.25 * (rgb - rgb.mean()), 0, 1)
    put(rgb, a, cx - w / 2, cy - h / 2, (1, 2, 2, 0.6))
    text(cx, cy - 6, title, 8, 'black', fill=(20, 20, 22, 255), spacing=1)
    text(cx, cy + 7, value, 8, 'mono', fill=(150, 20, 15, 255))

def ins_knobs(gain, hpf, ca, cb, fx, pan):
    return [('GAIN', RED, gain, 46), ('HPF', GREEN, hpf), ('CUE A', BLACK, ca), ('CUE B', BLACK, cb), ('FX', BLUE, fx), ('PAN', CREAM, pan)]

inputs = [
    dict(num='IN 1', name='Lead Vox', tilt=1.2, slots=['Tube Pre', 'Opto Comp', 'Console EQ', 'De-Esser'], knobs=ins_knobs(0.62, 0.25, 0.7, 0.55, 0.35, 0.5), db=0, level=0.70, phantom=True, hpf=True),
    dict(num='IN 2', name='Acoustic', tilt=-0.8, slots=['Class-A Pre', 'FET Comp'], knobs=ins_knobs(0.5, 0.15, 0.55, 0.5, 0.2, 0.38), db=-2.5, level=0.56, phantom=True, hpf=True),
    dict(num='IN 3', name='Gtr Amp', tilt=0.5, slots=['Amp Sim', 'Tape Echo', 'Spring Vrb'], knobs=ins_knobs(0.44, 0.0, 0.5, 0.45, 0.1, 0.66), db=-4, level=0.62),
    dict(num='IN 4', name='Bass DI', tilt=-1.4, slots=['Tube DI', 'Bus Comp'], knobs=ins_knobs(0.4, 0.0, 0.6, 0.6, 0.0, 0.5), db=-3, level=0.5),
    dict(num='IN 5-6', name='Keys', tilt=1.0, slots=['Line Amp', 'Chorus', 'Plate'], knobs=ins_knobs(0.3, 0.0, 0.45, 0.4, 0.25, 0.5), db=-6, level=0.45),
    dict(num='IN 7', name='Kick', tilt=-0.6, slots=['Tube Pre', 'Gate', 'Console EQ'], knobs=ins_knobs(0.36, 0.0, 0.5, 0.5, 0.0, 0.5), db=-1.5, level=0.78, pad=True),
    dict(num='IN 8', name='Snare', tilt=0.9, slots=['Class-A Pre', 'FET Comp'], knobs=ins_knobs(0.4, 0.1, 0.48, 0.45, 0.2, 0.52), db=-2, level=0.68, phantom=True, pad=True),
    dict(num='LOOP', name='Loopback', tilt=-1.0, slots=[], knobs=ins_knobs(0.5, 0.0, 0.0, 0.0, 0.0, 0.5), db=-80, level=0.0, cut=True),
]
buses = [
    dict(num='DAW', name='DAW Play', tilt=0.6, bus=True, slots=[], knobs=[('CUE A', BLACK, 0.75), ('CUE B', BLACK, 0.75)], db=0, level=0.64, line=(0.05, 0.05, 0.05)),
    dict(num='FX', name='Hall Verb', tilt=-0.9, bus=True, slots=['Hall Reverb'], knobs=[], db=-6, level=0.36, line=(0.85, 0.1, 0.08)),
    dict(num='CUE A', name='Singer', tilt=1.3, bus=True, slots=[], knobs=[('FX RTN', BLUE, 0.55)], db=-3, level=0.6, line=(0.05, 0.05, 0.05)),
    dict(num='CUE B', name='Band', tilt=-0.4, bus=True, slots=[], knobs=[('FX RTN', BLUE, 0.5)], db=-5, level=0.55, line=(0.05, 0.05, 0.05)),
]

x = 16
gx = x
for o in inputs:
    bridge(x, MOD_W); input_strip(x, o); x += MOD_W
text((gx + x) / 2, FACE_Y - 0, '', 1)
x += 14
for o in buses:
    bridge(x, MOD_W); input_strip(x, o); x += MOD_W
x += 14

# ------------------------------------------------------------------ master
MW = W1 - 16 - x
bridge(x, MW)
faceplate(x, MW)
cx = x + MW / 2
vu(cx - 58, DESK_Y + 10, 104, 78, 0.70, 'VU  L')
vu(cx + 58, DESK_Y + 10, 104, 78, 0.68, 'VU  R')
for sx_, sy_ in ((x + 9, FACE_Y + 9), (x + MW - 9, FACE_Y + 9), (x + 9, FACE_END - 9), (x + MW - 9, FACE_END - 9)):
    screw_at(sx_, sy_)
text(cx, FACE_Y + 26, 'MONITOR', 9, 'black', spacing=3)
mk = [('MAIN', (0.20, 0.21, 0.22), 0.72), ('CUE A', BLACK, 0.6), ('CUE B', BLACK, 0.55), ('TALK', BROWN, 0.5), ('DIM', RED, 0.3), ('FX > CUES', BLUE, 0.45)]
for i, (label, cap, val) in enumerate(mk):
    col, row = i % 3, i // 3
    kx = x + MW * (0.2 + 0.3 * col)
    ky = FACE_Y + 82 + row * 84
    place_knob(kx, ky, 50, cap, val, label, (0.08, 0.08, 0.08) if cap in (BLACK, GREEN) else (0.96, 0.95, 0.9))
# talkback: a big lit button
tb_y = FACE_Y + 260
r = 30
rgb, a = knob(s(r * 2), (0.80, 0.08, 0.07), 0, line_rgb=(0.80, 0.08, 0.07), skirt=True)
dg.ellipse([s(x + 30 + 10), s(tb_y + 10), s(x + 30 + r * 2 - 10), s(tb_y + r * 2 - 10)], fill=(120, 12, 8))
put(rgb, a, x + 30, tb_y, (2, 5, 5, 0.6))
text(x + 30 + r, tb_y + r + 1, 'TALK', 8, 'black', fill=(255, 236, 210, 240))
text(x + 30 + r * 2 + 14, tb_y + 22, 'TALKBACK', 10, 'black', anchor='lm', spacing=2)
text(x + 30 + r * 2 + 14, tb_y + 38, 'hold to talk to the cues', 7.5, 'semi', anchor='lm', fill=(190, 188, 182, 230))
lit_switch(x + 30, tb_y + 82, 36, 16, (0.95, 0.95, 0.97), False, 'MONO')
lit_switch(x + 30 + 52, tb_y + 82, 36, 16, (1.0, 0.18, 0.12), False, 'CUT')
lit_switch(x + 30 + 104, tb_y + 82, 36, 16, (0.95, 0.95, 0.97), True, 'DAW')
lit_switch(x + 30 + 156, tb_y + 82, 36, 16, (1.0, 0.15, 0.10), False, 'DIM')
# main fader
img[s(732):s(994), s(x + 40):s(x + MW - 40)] = brushed(s(262), s(MW - 80), (0.17, 0.17, 0.18), amount=0.05)
inset(x + 40, 732, MW - 80, 262, 0.25)
fader(cx - 6, 752, 226, 0, cap_body=(0.55, 0.06, 0.04), line=(1, 1, 1))
text(cx, 712, 'MAIN', 10, 'black', spacing=3)
armrest(x, MW)
plate(cx, 1028, 'MAIN · OUT 1/2', '0.0 dB', w=150)
img[s(1056):] *= 0.4

# ------------------------------------------------------------------ the print, the light, done
inkarr = np.asarray(ink.filter(ImageFilter.GaussianBlur(0.35))).astype(np.float32) / 255
a = inkarr[..., 3:4] * 0.95
img = img * (1 - a) + inkarr[..., :3] * a
g = np.asarray(glow).astype(np.float32) / 255
bloom = cv2.GaussianBlur(g, (0, 0), s(5)) * 0.9 + cv2.GaussianBlur(g, (0, 0), s(1.2)) * 0.8
img = np.clip(img + bloom, 0, 1)
# a subtle vignette
yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
vig = 1 - 0.18 * (((xx / W - 0.5) * 1.4) ** 2 + ((yy / H - 0.55) * 1.2) ** 2)
img *= vig[..., None]
out = (np.clip(img, 0, 1) ** (1 / 1.0) * 255).astype(np.uint8)
cv2.imwrite('analog_desk.png', cv2.cvtColor(out, cv2.COLOR_RGB2BGR))
cv2.imwrite('analog_desk_preview.jpg', cv2.cvtColor(cv2.resize(out, (W1, H1), interpolation=cv2.INTER_AREA), cv2.COLOR_RGB2BGR), [cv2.IMWRITE_JPEG_QUALITY, 90])
print('done', round(time.time() - t0, 1), 's')
