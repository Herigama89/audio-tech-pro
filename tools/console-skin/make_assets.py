"""Renders the Analog Desk skin's images for the console app (Resources/ConsoleSkin), at 2x.
   python3 tools/console-skin/make_assets.py
Needs numpy, opencv-python and Pillow."""
import os, math
import numpy as np, cv2
from parts import *
from knobs2 import knob_style

OUT = os.path.join(os.path.dirname(__file__), '..', '..', 'Resources', 'ConsoleSkin')
os.makedirs(OUT, exist_ok=True)

def save_rgba(name, rgb, a):
    out = np.dstack([np.clip(rgb, 0, 1), np.clip(a, 0, 1)[..., None]])
    out = (out * 255).astype(np.uint8)
    cv2.imwrite(os.path.join(OUT, name), cv2.cvtColor(out, cv2.COLOR_RGBA2BGRA))

def save_rgb(name, rgb):
    cv2.imwrite(os.path.join(OUT, name), cv2.cvtColor((np.clip(rgb, 0, 1) * 255).astype(np.uint8), cv2.COLOR_RGB2BGR))

def with_shadow(rgb, a, pad, dx, dy, blur, strength):
    """The part on a transparent frame with its shadow baked in."""
    h, w = a.shape
    H, W = h + 2 * pad, w + 2 * pad
    sh = np.zeros((H, W), np.float32)
    sh[pad + dy:pad + dy + h, pad + dx:pad + dx + w] = a
    sh = cv2.GaussianBlur(sh, (0, 0), blur) * strength
    out_rgb = np.zeros((H, W, 3), np.float32)
    out_a = sh.copy()
    region = (slice(pad, pad + h), slice(pad, pad + w))
    aa = a[..., None]
    # (over the shadow: colour where the part is, black shadow elsewhere)
    out_rgb[region] = rgb * aa
    out_a[region] = a + out_a[region] * (1 - a)
    with np.errstate(invalid='ignore', divide='ignore'):
        out_rgb = np.where(out_a[..., None] > 1e-4, out_rgb / np.maximum(out_a[..., None], 1e-4), 0)
    return out_rgb, out_a

# ---- knobs: 61 frames, -135..+135 degrees, each 112 px (the knob is 88 px in the middle)
FRAMES = 61
RED = (0.80, 0.08, 0.07); WHITE = (0.92, 0.91, 0.88)
for name, colour in (('knob_red', RED), ('knob_white', WHITE)):
    tiles_rgb, tiles_a = [], []
    for i in range(FRAMES):
        ang = -135 + 270 * i / (FRAMES - 1)
        rgb, a = knob_style('rubber', 88, colour, ang)
        rgb, a = with_shadow(rgb, a, 12, 3, 6, 5, 0.75)
        tiles_rgb.append(rgb); tiles_a.append(a)
    save_rgba(name + '.png', np.vstack(tiles_rgb), np.vstack(tiles_a))

# ---- fader caps (30 x 48 pt), shadow below
for name, body, line in (('fader_white', (0.88, 0.87, 0.84), (0.05, 0.05, 0.05)),
                         ('fader_red', (0.55, 0.06, 0.04), (1.0, 1.0, 1.0))):
    rgb, a = fader_cap(60, 96, body, line)
    rgb, a = with_shadow(rgb, a, 14, 2, 14, 7, 0.75)
    save_rgba(name + '.png', rgb, a)

# ---- VU meter: face without its needle (the app draws the needle), and the chrome bezel
face = vu_meter(152, 116, 0.0, 'VU', base_rgb=(0.95, 0.95, 0.93), needle=False)
save_rgb('vu_face.png', face)
bz, ba = bezel(172, 136, radius=5)
save_rgba('vu_bezel.png', bz, ba)

# ---- surfaces (the app stretches them to fit)
panel = brushed(1400, 208, (0.085, 0.085, 0.09), amount=0.06)
panel *= np.linspace(1.15, 0.85, 1400)[:, None, None]
save_rgb('panel.png', panel)
save_rgb('fader_plate.png', brushed(600, 200, (0.17, 0.17, 0.18), amount=0.05))
save_rgb('bridge.png', brushed(160, 208, (0.09, 0.095, 0.10), vertical=False, amount=0.03) * np.linspace(1.25, 0.75, 160)[:, None, None])
save_rgb('armrest.png', leather(112, 208))

# ---- lit switches (20 x 14 pt)
for name, colour, on in (('switch_off', (0.95, 0.95, 0.97), False), ('switch_red', (1.0, 0.15, 0.10), True), ('switch_white', (0.95, 0.95, 0.97), True)):
    rgb, a = switch(40, 28, colour, on)
    rgb, a = with_shadow(rgb, a, 6, 1, 3, 2, 0.6)
    save_rgba(name + '.png', rgb, a)

# ---- screw
rgb, a = screw(18)
save_rgba('screw.png', rgb, a)
print('assets in', os.path.abspath(OUT))
