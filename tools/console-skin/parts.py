"""Photo-style parts for the Analog Desk skin: knobs, fader caps, VU meters, switches, panels, wood.
Each part is lit from the top-left (a soft box), rendered supersampled and returned as RGB + alpha."""
import math
import numpy as np
import cv2
from PIL import Image, ImageDraw, ImageFont

FONTS = {
    'bold': '/usr/share/fonts/opentype/inter/Inter-Bold.otf',
    'semi': '/usr/share/fonts/opentype/inter/Inter-SemiBold.otf',
    'xbold': '/usr/share/fonts/opentype/inter/Inter-ExtraBold.otf',
    'black': '/usr/share/fonts/opentype/inter/Inter-Black.otf',
    'mono': '/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf',
    'marker': '/usr/share/fonts/truetype/google-fonts/ofl/comicrelief/ComicRelief-Bold.ttf',
    'cond': '/usr/share/fonts/truetype/google-fonts/ofl/anton/Anton-Regular.ttf',
}
_font_cache = {}
def font(name, size):
    key = (name, int(size))
    if key not in _font_cache:
        _font_cache[key] = ImageFont.truetype(FONTS[name], int(size))
    return _font_cache[key]

RNG = np.random.default_rng(7)

def norm(v):
    return v / np.linalg.norm(v)

KEY = norm(np.array([-0.42, -0.62, 0.66]))   # light from the top left (y grows downwards)
FILL = norm(np.array([0.55, -0.2, 0.8]))
VIEW = np.array([0.0, 0.0, 1.0])

def smoothstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3 - 2 * t)

def shade(h, albedo, spec=0.5, shin=60.0, metal=0.0, coat=0.0, scale=1.0, ao=None):
    """Light a height field. albedo: HxWx3. Returns HxWx3 in 0..1-ish."""
    gy, gx = np.gradient(h * scale)
    n = np.dstack([-gx, -gy, np.ones_like(h)])
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    ndl = np.clip(n @ KEY, 0, 1)[..., None]
    ndf = np.clip(n @ FILL, 0, 1)[..., None]
    hv = norm(KEY + VIEW)
    ndh = np.clip(n @ hv, 0, 1)[..., None]
    # environment: a bright soft box above, dark room below
    ndv = n[..., 2:3]
    r = 2 * ndv * n - VIEW
    sky = np.clip(-r[..., 1:2] * 0.5 + 0.55, 0, 1) ** 2.2
    box = np.exp(-(((r[..., 0:1] + 0.35) / 0.35) ** 2 + ((r[..., 1:2] + 0.55) / 0.25) ** 2))
    over = np.exp(-((r[..., 0:1] + 0.15) ** 2 + (r[..., 1:2] + 0.2) ** 2) / 0.25)   # (the big light overhead)
    env = 0.06 + 0.55 * sky + 1.1 * box + 0.55 * over
    fres = 0.04 + 0.96 * (1 - np.clip(ndv, 0, 1)) ** 5
    a = albedo
    col = a * (0.16 + 0.78 * ndl + 0.18 * ndf)
    col = col * (1 - metal) + metal * a * env * 1.25
    col += spec * (ndh ** shin)
    col += coat * env * (0.06 + fres)
    if ao is not None:
        col *= ao[..., None]
    return col

def down(img, ss):
    h, w = img.shape[:2]
    return cv2.resize(img, (w // ss, h // ss), interpolation=cv2.INTER_AREA)

def grid(size, ss):
    n = size * ss
    c = (n - 1) / 2.0
    y, x = np.mgrid[0:n, 0:n].astype(np.float32)
    return (x - c) / c, (y - c) / c

# ---------------------------------------------------------------- knobs
def knob(size, cap_rgb, angle_deg, line_rgb=(0.96, 0.95, 0.9), skirt=True, ss=3):
    """A console knob seen from above: a dark metal skirt and a coloured plastic cap with a knurled edge."""
    x, y = grid(size, ss)
    r = np.sqrt(x * x + y * y)
    th = np.arctan2(y, x)
    R_cap = 0.64 if skirt else 0.96
    knurl = 0.010 * np.cos(36 * th)
    rc = r + knurl * smoothstep(R_cap - 0.10, R_cap, r)
    # heights
    h = np.zeros_like(r)
    if skirt:
        sk = 0.40 * smoothstep(1.0, R_cap + 0.02, r)      # cone down to the panel
        sk += 0.03 * smoothstep(0.995, 0.93, r)
        h = np.where(r < 1.0, sk, 0.0)
    top = 1.0 - 0.30 * (r / R_cap) ** 2
    bevel = smoothstep(R_cap, R_cap - 0.09, rc)           # rounded top edge
    caph = (0.55 + 0.45 * bevel) * top
    on_cap = rc < R_cap
    h = np.where(on_cap, caph, h)
    h = cv2.GaussianBlur(h.astype(np.float32), (0, 0), ss * 0.6)

    # albedo
    cap = np.array(cap_rgb, np.float32)
    alb = np.zeros(r.shape + (3,), np.float32)
    skirt_noise = np.interp(r, np.linspace(0, 1, 400), RNG.normal(0, 1, 400)).astype(np.float32)
    alb[:] = (0.34 + 0.03 * skirt_noise)[..., None]                  # spun dark metal
    alb = np.where(on_cap[..., None], cap, alb)
    # the pointer line, painted on the cap's top
    a = math.radians(angle_deg - 90)
    ux, uy = math.cos(a), math.sin(a)
    along = x * ux + y * uy
    across = np.abs(-x * uy + y * ux)
    ptr = (along > 0.10) & (along < R_cap - 0.06) & (across < 0.045)
    alb = np.where(ptr[..., None], np.array(line_rgb, np.float32), alb)

    metal = np.where(on_cap, 0.0, 0.85).astype(np.float32)[..., None]
    spec = np.where(on_cap, 0.55, 0.9).astype(np.float32)[..., None]
    ao = 1 - 0.45 * np.exp(-((r - R_cap - 0.02) / 0.05) ** 2) * (r > R_cap)
    col = shade(h, alb, spec=0, metal=0, coat=0, scale=size * 0.9, ao=ao)
    col_metal = shade(h, alb, spec=0.7, shin=24, metal=1.0, coat=0.15, scale=size * 0.9, ao=ao)
    col_plastic = shade(h, alb, spec=0.85, shin=110, metal=0.0, coat=0.75, scale=size * 0.9, ao=ao)
    col = np.where(on_cap[..., None], col_plastic, col_metal)
    alpha = smoothstep(1.0, 0.985, r).astype(np.float32)
    return down(np.clip(col, 0, 1), ss), down(alpha, ss)

def disc_alpha(size, radius=1.0):
    x, y = grid(size, 1)
    return smoothstep(radius, radius - 0.03, np.sqrt(x * x + y * y)).astype(np.float32)

# ---------------------------------------------------------------- fader caps
def fader_cap(w, h, body=(0.035, 0.035, 0.038), line=(0.95, 0.95, 0.92), ss=3):
    W, H = w * ss, h * ss
    y, x = np.mgrid[0:H, 0:W].astype(np.float32)
    u = (x - (W - 1) / 2) / ((W - 1) / 2)
    v = (y - (H - 1) / 2) / ((H - 1) / 2)
    edge = np.minimum(1 - np.abs(u), (1 - np.abs(v)) * h / w)
    hgt = smoothstep(0.0, 0.32, edge)                          # rounded sides
    hgt -= 0.10 * np.cos(v * math.pi / 2) * smoothstep(0.1, 0.4, edge)   # dished top (finger rest)
    ridges = (np.abs(v) > 0.22) & (np.abs(v) < 0.86)
    hgt -= 0.045 * ridges * smoothstep(0.55, 0.9, np.cos(v * 13 * math.pi) * 0.5 + 0.5) * smoothstep(0.1, 0.35, edge)
    hgt = cv2.GaussianBlur(hgt, (0, 0), ss * 0.7)
    alb = np.empty(hgt.shape + (3,), np.float32)
    alb[:] = body
    ln = (np.abs(v) < 0.055) & (np.abs(u) < 0.9)
    alb[ln] = line
    col = shade(hgt, alb, spec=0.75, shin=90, coat=0.9, scale=w * 0.8)
    alpha = smoothstep(0.0, 0.03, edge).astype(np.float32)
    return down(np.clip(col, 0, 1), ss), down(alpha, ss)

# ---------------------------------------------------------------- square lit switches
def switch(w, h, colour, on, ss=3):
    W, H = w * ss, h * ss
    y, x = np.mgrid[0:H, 0:W].astype(np.float32)
    u = (x - (W - 1) / 2) / ((W - 1) / 2)
    v = (y - (H - 1) / 2) / ((H - 1) / 2)
    edge = np.minimum(1 - np.abs(u), (1 - np.abs(v)) * h / w)
    hgt = smoothstep(0.0, 0.35, edge) - 0.05 * (u * u + v * v)
    hgt = cv2.GaussianBlur(hgt, (0, 0), ss * 0.6)
    c = np.array(colour, np.float32)
    if on:
        glowc = np.clip(c * 1.1 + 0.25 * (1 - (u * u + v * v))[..., None], 0, 1)
        alb = glowc
    else:
        alb = np.empty(hgt.shape + (3,), np.float32); alb[:] = c * 0.10 + 0.12
    col = shade(hgt, alb, spec=0.5, shin=50, coat=0.5, scale=w * 0.6)
    if on:
        col = np.maximum(col, alb * 0.95)
    alpha = smoothstep(0.0, 0.04, edge).astype(np.float32)
    return down(np.clip(col, 0, 1), ss), down(alpha, ss)

# ---------------------------------------------------------------- screws
def screw(size, ss=4):
    x, y = grid(size, ss)
    r = np.sqrt(x * x + y * y)
    h = np.sqrt(np.clip(1 - r * r, 0, 1)) * 0.6
    slot = ((np.abs(x) < 0.13) | (np.abs(y) < 0.13)) & (r < 0.72)
    h = np.where(slot, h - 0.35, h)
    h = cv2.GaussianBlur(h, (0, 0), ss * 0.5)
    alb = np.empty(r.shape + (3,), np.float32); alb[:] = 0.55
    col = shade(h, alb, spec=0.9, shin=40, metal=0.9, scale=size * 0.7)
    return down(np.clip(col, 0, 1), ss), down(smoothstep(1.0, 0.94, r).astype(np.float32), ss)

# ---------------------------------------------------------------- VU meter
def vu_meter(w, h, needle_frac, label='VU', ss=3, base_rgb=(0.97, 0.86, 0.58), needle=True):
    """A backlit VU meter behind glass, in a chrome bezel."""
    W, H = w * ss, h * ss
    img = Image.new('RGB', (W, H), (0, 0, 0))
    y, x = np.mgrid[0:H, 0:W].astype(np.float32)
    # face: warm cream, lit from below, with paper grain
    cx, cy = W / 2, H * 1.05
    d = np.sqrt(((x - cx) / W) ** 2 + ((y - cy) / H) ** 2)
    face = np.empty((H, W, 3), np.float32)
    base = np.array(base_rgb, np.float32)
    face[:] = base
    light = np.clip(1.12 - 0.55 * d, 0.55, 1.12)
    grain = cv2.GaussianBlur(RNG.normal(0, 1, (H, W)).astype(np.float32), (0, 0), 0.8) * 0.018
    face = face * light[..., None] + grain[..., None]
    face = np.clip(face, 0, 1)
    fimg = Image.fromarray((face * 255).astype(np.uint8))
    dr = ImageDraw.Draw(fimg)
    # the scale arc
    px, py = W / 2, H * 1.02
    R = H * 0.68
    a0, a1 = -48, 48
    def pt(ang, rad):
        t = math.radians(ang - 90)
        return px + math.cos(t) * rad, py + math.sin(t) * rad
    marks = [(-20, -46), (-10, -30), (-7, -21), (-5, -13), (-3, -4), (-2, 2), (-1, 8), (0, 15), (1, 25), (2, 34), (3, 45)]
    ink = (38, 28, 18)
    red = (190, 40, 26)
    # arcs
    bbox = [px - R, py - R, px + R, py + R]
    dr.arc(bbox, a0 - 90, 15 - 90, fill=ink, width=max(1, int(ss * 0.8)))
    dr.arc([px - R + ss * 2, py - R + ss * 2, px + R - ss * 2, py + R - ss * 2], 15 - 90, a1 - 90, fill=red, width=int(ss * 3.2))
    f = font('bold', 6.2 * ss * w / 74)
    for val, ang in marks:
        p1 = pt(ang, R); p2 = pt(ang, R + ss * (4.2 if val in (-20, -10, -5, 0, 3) else 2.8))
        dr.line([p1, p2], fill=red if val > 0 else ink, width=max(1, int(ss * 0.9)))
        if val in (-20, -10, -5, 0, 3):
            tx, ty = pt(ang, R + ss * 9.5)
            txt = ('+' if val > 0 else '') + str(val)
            tw = dr.textlength(txt, font=f)
            dr.text((tx - tw / 2, ty - f.size * 0.6), txt, font=f, fill=red if val > 0 else ink)
    f2 = font('black', 9 * ss * w / 74)
    tw = dr.textlength(label, font=f2)
    dr.text((W / 2 - tw / 2, H * 0.50), label, font=f2, fill=ink)
    face = np.asarray(fimg).astype(np.float32) / 255
    # needle shadow then needle
    ang = a0 + needle_frac * (a1 - a0)
    nimg = Image.new('L', (W, H), 0)
    nd = ImageDraw.Draw(nimg)
    tip = pt(ang, R + ss * 3)
    if needle:
        nd.line([(px, py), tip], fill=255, width=max(2, int(ss * 0.9)))
    needle = np.asarray(nimg).astype(np.float32) / 255
    shadow = cv2.GaussianBlur(np.roll(np.roll(needle, int(ss * 3), 0), int(ss * 2), 1), (0, 0), ss * 1.3)
    face *= (1 - 0.35 * shadow)[..., None]
    face = face * (1 - needle[..., None]) + needle[..., None] * np.array([0.06, 0.05, 0.05])
    # pivot cover
    pv = np.clip(1 - np.sqrt(((x - px) / (W * 0.09)) ** 2 + ((y - py) / (H * 0.20)) ** 2), 0, 1) > 0
    face[pv] = [0.07, 0.07, 0.075]
    # inner shadow from the bezel, and the glass
    edge = np.minimum.reduce([x, W - 1 - x, y, H - 1 - y]) / ss
    face *= (1 - 0.55 * np.exp(-edge / 3.0))[..., None]
    glass = np.clip(0.30 * smoothstep(0.55, 0.0, y / H) * smoothstep(0.0, 0.6, (x + y * 0.6) / W) , 0, 1)
    streak = 0.10 * np.exp(-(((x - y * 0.9) / W - 0.15) / 0.08) ** 2)
    face = np.clip(face + glass[..., None] + streak[..., None], 0, 1)
    return down(face, ss)

def bezel(w, h, ss=3, radius=4):
    """A chrome frame (rgb, alpha) of w x h with a hole of (w-2b) x (h-2b)."""
    W, H = w * ss, h * ss
    y, x = np.mgrid[0:H, 0:W].astype(np.float32)
    rr = radius * ss
    dx = np.maximum(np.abs(x - (W - 1) / 2) - ((W - 1) / 2 - rr), 0)
    dy = np.maximum(np.abs(y - (H - 1) / 2) - ((H - 1) / 2 - rr), 0)
    dist = rr - np.sqrt(dx * dx + dy * dy)   # distance inside the rounded rect
    b = 3.2 * ss
    hgt = smoothstep(0, b * 0.5, dist) * smoothstep(b, b * 0.55, dist)
    alb = np.empty((H, W, 3), np.float32); alb[:] = 0.62
    col = shade(hgt * 0.8, alb, spec=1.0, shin=25, metal=1.0, scale=w * 0.35)
    alpha = smoothstep(0, ss, dist) * smoothstep(b + ss * 0.5, b - ss * 0.5, dist)
    return down(np.clip(col, 0, 1), ss), down(alpha.astype(np.float32), ss)

# ---------------------------------------------------------------- surfaces
def brushed(h, w, base, vertical=True, amount=0.022):
    n = RNG.normal(0, 1, (h, w)).astype(np.float32)
    if vertical:
        n = cv2.GaussianBlur(n, (0, 0), sigmaX=0.7, sigmaY=60)
    else:
        n = cv2.GaussianBlur(n, (0, 0), sigmaX=60, sigmaY=0.7)
    n /= n.std() + 1e-6
    fine = cv2.GaussianBlur(RNG.normal(0, 1, (h, w)).astype(np.float32), (0, 0), 0.6) * 0.25
    out = np.empty((h, w, 3), np.float32)
    out[:] = base
    out *= (1 + amount * n + 0.01 * fine)[..., None]
    return out

def wood(h, w):
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    coarse = cv2.resize(RNG.normal(0, 1, (max(2, h // 6), max(2, w // 220))).astype(np.float32), (w, h), interpolation=cv2.INTER_CUBIC)
    warp = y + coarse * h * 0.08
    rings = np.sin(warp / h * 22 + cv2.resize(RNG.normal(0, 1, (6, max(2, w // 400))).astype(np.float32), (w, h), interpolation=cv2.INTER_CUBIC) * 2)
    fine = cv2.GaussianBlur(RNG.normal(0, 1, (h, w)).astype(np.float32), (0, 0), sigmaX=40, sigmaY=0.6)
    fine /= fine.std() + 1e-6
    t = np.clip(0.55 + 0.16 * rings + 0.14 * fine, 0, 1)[..., None]
    dark = np.array([0.30, 0.15, 0.07], np.float32)
    light = np.array([0.58, 0.33, 0.16], np.float32)
    col = dark + (light - dark) * t
    # rounded front: lit on top, dark underneath, varnish highlight
    v = y / (h - 1)
    shape = np.clip(1.25 - 1.1 * v, 0.35, 1.25)
    col *= shape[..., None]
    col += (0.22 * np.exp(-((v - 0.2) / 0.07) ** 2))[..., None]
    col[:max(1, h // 40)] *= 0.4
    return np.clip(col, 0, 1)

def paste(dst, rgb, alpha, x, y):
    h, w = rgb.shape[:2]
    H, W = dst.shape[:2]
    x0, y0 = max(0, x), max(0, y)
    x1, y1 = min(W, x + w), min(H, y + h)
    if x1 <= x0 or y1 <= y0:
        return
    s = (slice(y0 - y, y1 - y), slice(x0 - x, x1 - x))
    a = alpha[s][..., None]
    dst[y0:y1, x0:x1] = dst[y0:y1, x0:x1] * (1 - a) + rgb[s] * a

def drop_shadow(dst, alpha, x, y, dx, dy, blur, strength):
    pad = int(blur * 3) + max(abs(dx), abs(dy))
    h, w = alpha.shape
    a = np.zeros((h + 2 * pad, w + 2 * pad), np.float32)
    a[pad:pad + h, pad:pad + w] = alpha
    a = cv2.GaussianBlur(a, (0, 0), blur)
    X, Y = x - pad + dx, y - pad + dy
    H, W = dst.shape[:2]
    x0, y0 = max(0, X), max(0, Y)
    x1, y1 = min(W, X + a.shape[1]), min(H, Y + a.shape[0])
    if x1 <= x0 or y1 <= y0:
        return
    s = a[y0 - Y:y1 - Y, x0 - X:x1 - X]
    dst[y0:y1, x0:x1] *= (1 - strength * s)[..., None]


def leather(h, w):
    """A padded black armrest: grain, a rounded top, and a stitched seam."""
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    grain = cv2.GaussianBlur(RNG.normal(0, 1, (h, w)).astype(np.float32), (0, 0), 1.3)
    grain = grain / (grain.std() + 1e-6)
    v = y / (h - 1)
    hgt = np.clip(np.sin(np.clip(v, 0, 1) * math.pi), 0, 1) ** 0.6 + 0.004 * grain
    alb = np.empty((h, w, 3), np.float32); alb[:] = 0.05
    col = shade(hgt, alb, spec=0.18, shin=14, coat=0.12, scale=h * 0.08)
    seam = np.abs(v - 0.18) < 0.012
    stitch = seam & ((x // max(2, h // 12)) % 2 == 0)
    col[stitch] = 0.30
    return np.clip(col, 0, 1)
