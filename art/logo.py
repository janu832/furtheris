# Draws the logo: an F of glass that reaches further to the right.
# python3 art/logo.py <folder>
import sys, numpy as np, cv2
out = sys.argv[1]
SH = 0.16  # How much it leans.

def grid(n):
    c = (np.arange(n, dtype=np.float32) + .5) / n
    return np.meshgrid(c, c)

def box(x, y, l, t, r, b, rad):
    cx, cy, hx, hy = (l + r) / 2, (t + b) / 2, (r - l) / 2 - rad, (b - t) / 2 - rad
    qx, qy = np.abs(x - cx) - hx, np.abs(y - cy) - hy
    return np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - rad

def join(a, b, k, inside):  # Together, with a round corner only inside.
    h = np.maximum(k - np.abs(a - b), 0) / k * inside
    return np.minimum(a, b) - h * h * k / 4

def mark(x, y):
    u = x + (y - .5) * SH
    stem = box(u, y, .285, .235, .435, .775, .052)
    top = box(u, y, .285, .235, .755, .385, .052)
    arm = box(u, y, .485, .455, .660, .590, .048)  # On its own: the next step.
    return join(stem, top, .075, (u > .36) & (y > .31)), arm

def squircle(x, y, m=.0):
    h, r = .5 - m, .5 * .46
    qx, qy = np.maximum(np.abs(x - .5) - (h - r), 0) / r, np.maximum(np.abs(y - .5) - (h - r), 0) / r
    return ((qx ** 2.6 + qy ** 2.6) ** (1 / 2.6) - 1) * r

def back(x, y):  # Folds of light, from deep blue to ice.
    t = (y * .95 + x * .62 + .085 * np.sin(x * 5.2 + y * 1.6 + .6)) * 1.28 + .30
    f = t - np.floor(t)
    edge = np.clip(f / .012, 0, 1) * np.clip((1 - f) / .012, 0, 1)
    k = np.clip(f, 0, 1) ** 2.1 * edge + (1 - edge) * .35
    a, b, c = (np.array(v, np.float32) for v in ((.020, .062, .115), (.045, .345, .560), (.640, .900, .985)))
    k = k[..., None]
    col = np.where(k < .5, a + (b - a) * k * 2, b + (c - b) * (k * 2 - 1))
    return col * (1.06 - .20 * y[..., None])

def lit(d, n, px, strength=1):
    gy, gx = np.gradient(d, px)
    l = np.maximum(np.hypot(gx, gy), 1e-4)
    gx, gy = gx / l, gy / l
    facing = gx * -.55 + gy * -.83
    rim = np.exp(-np.maximum(-d - px * .5, 0) / (.0042 + px * .35))
    glow = .20 + .95 * np.clip(facing, 0, 1) ** 1.4 + .55 * np.clip(-facing, 0, 1) ** 2
    return gx, gy, rim * glow * strength

def glass(col, d, x, y, px, tint, bend=.075):
    gx, gy, shine = lit(d, None, px)
    t = np.clip(-d / .052, .02, 1)
    inv = 1 - t
    slope = inv ** 3 / np.maximum(1 - inv ** 4, 1e-3) ** .75
    ang = np.arctan(slope * 1.1)
    push = np.tan(ang - np.arcsin(np.sin(ang) / 1.5)) * bend
    in_ = np.stack([back(x - gx * push * k, y - gy * push * k)[..., i] for i, k in enumerate((.82, 1, 1.2))], -1)
    grey = in_.mean(-1, keepdims=True)
    in_ = np.clip(grey + (in_ - grey) * 1.15, 0, 1)
    a = np.clip(tint + .16 * (.5 - y), 0, .95)[..., None]
    ice = np.array([.90, .965, 1.0], np.float32)
    body = in_ * (1 - a) + (ice + (1 - ice) * np.clip(1.6 - 2.2 * y, 0, 1)[..., None]) * a
    body = body * (1 - (.20 * inv ** 4 * np.clip(gy * .8 + .1, 0, 1))[..., None])
    body = 1 - (1 - body) * (1 - np.clip(shine, 0, 1)[..., None])
    cover = np.clip(.5 - d / px, 0, 1)[..., None]
    return col * (1 - cover) + body * cover

def icon(n, margin=0.0):
    X, Y = grid(n)
    x, y = (X - margin) / (1 - 2 * margin), (Y - margin) / (1 - 2 * margin)
    px = 1 / n / (1 - 2 * margin)
    col = back(x, y)
    f, arm = mark(x, y)
    # Their shadows lie on the folds.
    f2, arm2 = mark(x, y - .022)
    sh = np.maximum(1 - np.clip(np.minimum(f2, arm2) / .075 + .35, 0, 1), 0) ** 1.6 * .50
    col = col * (1 - sh[..., None])
    small = np.clip((96 - n) / 80, 0, 1)  # Less detail for small ones.
    col = glass(col, f, x, y, px, .84 + .08 * small)
    col = glass(col, arm, x, y, px, .50 + .22 * small)
    d = squircle(x, y)
    _, _, shine = lit(d, None, px, .62)
    col = 1 - (1 - col) * (1 - np.clip(shine, 0, 1)[..., None])
    a = np.clip(.5 - d / px, 0, 1)
    noise = (np.random.default_rng(1).random((n, n, 1), np.float32) - .5) / 255
    return np.dstack([np.clip(col + noise, 0, 1)[..., ::-1], a])

def flat(n, ink):  # Only the sign, in one color.
    x, y = grid(n)
    m = .16
    x, y = m + x * (1 - 2 * m), m + y * (1 - 2 * m)
    f, arm = mark(x, y)
    a = np.clip(.5 - np.minimum(f, arm) * n / (1 - 2 * m), 0, 1)
    return np.dstack([np.full((n, n, 3), ink, np.float32), a])

def save(name, im): cv2.imwrite(f'{out}/{name}', np.round(im * 255).astype(np.uint8))

if __name__ == '__main__':
    save('Furtheris-logo.png', icon(1024))
    save('Furtheris-znak-bialy.png', flat(1024, 1.0))
    save('Furtheris-znak-czarny.png', flat(1024, 0.04))
    import struct
    parts = []
    for n in (16, 20, 24, 32, 40, 48, 64, 128, 256):
        parts.append((n, cv2.imencode('.png', np.round(icon(n) * 255).astype(np.uint8))[1].tobytes()))
    at, head, data = 6 + 16 * len(parts), struct.pack('<HHH', 0, 1, len(parts)), b''
    for n, p in parts:
        head += struct.pack('<BBBBHHII', n % 256, n % 256, 0, 0, 1, 32, len(p), at + len(data)); data += p
    open(f'{out}/furtheris.ico', 'wb').write(head + data)
