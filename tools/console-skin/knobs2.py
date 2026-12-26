"""Four original knob styles, rendered top-down like the rest of the desk."""
import math
import numpy as np, cv2
from parts import grid, smoothstep, shade, down, RNG

def _pointer(x, y, angle_deg, r0, r1, width):
    a = math.radians(angle_deg - 90)
    ux, uy = math.cos(a), math.sin(a)
    along = x * ux + y * uy
    across = np.abs(-x * uy + y * ux)
    return (along > r0) & (along < r1) & (across < width)

def knob_style(style, size, colour, angle, ss=3, line=(0.97, 0.96, 0.92)):
    x, y = grid(size, ss)
    r = np.sqrt(x * x + y * y)
    th = np.arctan2(y, x)
    c = np.array(colour, np.float32)
    alb = np.empty(r.shape + (3,), np.float32)
    if style == 'tall':
        # A tall plastic cap with a spun-silver centre and a long pointer line
        R = 0.9
        h = 1.6 * smoothstep(R, R - 0.16, r) - 0.04 * (r / R) ** 2
        alb[:] = c
        insert = r < 0.40
        rings = np.interp(r, np.linspace(0, 1, 300), RNG.normal(0, 1, 300)).astype(np.float32)
        alb[insert] = (0.70 + 0.04 * rings[insert])[:, None]
        h = np.where(insert, h - 0.05 * smoothstep(0.36, 0.40, r), h)
        ptr = _pointer(x, y, angle, 0.44, R - 0.05, 0.05)
        alb[ptr] = line
        h = cv2.GaussianBlur(h.astype(np.float32), (0, 0), ss * 0.6)
        plastic = shade(h, alb, spec=0.8, shin=100, coat=0.7, scale=size * 0.9)
        metal = shade(h, alb, spec=0.9, shin=30, metal=1.0, scale=size * 0.9)
        col = np.where(insert[..., None], metal, plastic)
        alpha = smoothstep(R + 0.02, R - 0.01, r)
    elif style == 'machined':
        # Knurled aluminium with an anodised colour ring at the base and a coloured index dot
        R = 0.80
        knurl = 0.03 * np.cos(64 * th) * smoothstep(R - 0.14, R - 0.04, r)
        h = 1.2 * smoothstep(R, R - 0.06, r + knurl) + 0.35 * smoothstep(1.0, 0.96, r)
        rings = np.interp(r, np.linspace(0, 1, 500), RNG.normal(0, 1, 500)).astype(np.float32)
        alb[:] = (0.72 + 0.05 * rings)[..., None]
        ring = (r >= R) & (r < 1.0)
        alb[ring] = c * 0.9
        dot = _pointer(x, y, angle, 0.48, 0.64, 0.07)
        alb[dot] = c
        h = cv2.GaussianBlur(h.astype(np.float32), (0, 0), ss * 0.5)
        metal = shade(h, alb, spec=1.0, shin=40, metal=1.0, scale=size * 0.9)
        anod = shade(h, alb, spec=0.7, shin=60, metal=0.6, coat=0.3, scale=size * 0.9)
        col = np.where((ring | dot)[..., None], anod, metal)
        alpha = smoothstep(1.0, 0.98, r)
    elif style == 'rubber':
        # Soft-touch matte rubber, a glossy coloured centre and a coloured pointer
        R = 0.82
        washer = (r >= R) & (r < 1.0)
        h = 1.0 * smoothstep(R, R - 0.22, r) - 0.10 * (r / R) ** 2
        grip = 0.02 * np.cos(24 * th) * smoothstep(R - 0.2, R - 0.05, r)
        h += grip
        h = np.where(washer, 0.10 * smoothstep(1.0, 0.95, r) * smoothstep(R - 0.01, R + 0.04, r), h)
        alb[:] = 0.13
        spun = np.interp(r, np.linspace(0, 1, 400), RNG.normal(0, 1, 400)).astype(np.float32)
        alb[washer] = (0.55 + 0.05 * spun[washer])[:, None]
        centre = r < 0.36
        alb[centre] = c
        h = np.where(centre, h + 0.08 * smoothstep(0.36, 0.30, r), h)
        ptr = _pointer(x, y, angle, 0.42, R - 0.08, 0.05)
        alb[ptr] = c
        h = cv2.GaussianBlur(h.astype(np.float32), (0, 0), ss * 0.6)
        matte = shade(h, alb, spec=0.06, shin=8, coat=0.08, scale=size * 0.9)
        gloss = shade(h, alb, spec=0.8, shin=110, coat=0.7, scale=size * 0.9)
        metal = shade(h, alb, spec=0.9, shin=30, metal=1.0, scale=size * 0.9)
        col = np.where(centre[..., None], gloss, matte)
        col = np.where(ptr[..., None], np.maximum(matte, alb * 0.85), col)
        col = np.where(washer[..., None], metal, col)
        alpha = smoothstep(1.0, 0.98, r)
    else:  # 'bakelite'
        # One glossy moulded piece: domed cap on a flared skirt, the line runs across both
        R = 0.98
        skirt = 0.45 * smoothstep(R, 0.60, r)
        cap = 0.45 + 0.75 * smoothstep(0.60, 0.50, r) - 0.25 * (r / 0.6) ** 2
        h = np.where(r < 0.60, np.maximum(cap, skirt), skirt)
        alb[:] = c
        ptr = _pointer(x, y, angle, 0.10, R - 0.06, 0.04)
        alb[ptr] = line
        h = cv2.GaussianBlur(h.astype(np.float32), (0, 0), ss * 0.8)
        col = shade(h, alb, spec=0.9, shin=120, coat=0.9, scale=size * 0.9)
        alpha = smoothstep(R + 0.02, R - 0.01, r)
    return down(np.clip(col, 0, 1), ss), down(alpha.astype(np.float32), ss)
