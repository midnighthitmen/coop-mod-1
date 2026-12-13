"""Jack v2 tiling detail maps (stage 6 part 2): small seamless height tiles turned into tangent normals, for the
detail the 2048 sets cannot hold (03_texturing_shading.md 3.7, 4.1-4.3). Pure numpy; periodic by construction
(FFT-filtered noise, wrapped cell lattices, integer wave vectors), so they tile with no seam.

  pores    2 x 2 cm   pore dimples (jittered lattice) + crosshatch micro-furrows at +-60 deg + fine grain
  knit     6.67 x 6.25 cm  16 x 20 stockinette stitches (two leaning legs per stitch, rows interlock), ply twist
  twill    2 x 2 cm   45-deg twill ribs at 0.8 mm pitch + slub noise
  leather  2 x 2 cm   calf grain: shallow cell creases ~0.5 mm

Each returns (height 0..1, size_cm (w, h)). The shipped tile is the normal map; height kept for the preview bump.
"""
import math

import numpy as np

N = 512


def _freq():
    f = np.fft.fftfreq(N)
    return np.meshgrid(f, f)              # fx (columns), fy (rows)


def periodic_noise(seed, sigma_px, aniso=None):
    """band-limited white noise, periodic; aniso = (angle rad, stretch) elongates features along angle"""
    rng = np.random.default_rng(seed)
    w = rng.standard_normal((N, N))
    fx, fy = _freq()
    if aniso is not None:
        a, k = aniso
        u = fx * math.cos(a) + fy * math.sin(a)          # along the feature: low frequency only
        v = -fx * math.sin(a) + fy * math.cos(a)
        g = np.exp(-2 * (math.pi * sigma_px) ** 2 * ((u * k) ** 2 + v ** 2))
    else:
        g = np.exp(-2 * (math.pi * sigma_px) ** 2 * (fx * fx + fy * fy))
    n = np.real(np.fft.ifft2(np.fft.fft2(w) * g))
    n = (n - n.mean()) / (n.std() + 1e-9)
    return n.astype(np.float32)


def wrapped_cells(cells, seed, jitter=0.9):
    """distance (px) to the nearest jittered lattice point and its random id, wrapping at the borders"""
    rng = np.random.default_rng(seed)
    c = N / cells
    pts = (np.stack(np.meshgrid(np.arange(cells), np.arange(cells)), -1).reshape(-1, 2) + 0.5
           + (rng.random((cells * cells, 2)) - 0.5) * jitter) * c
    rnd = rng.random(cells * cells)
    yy, xx = np.mgrid[0:N, 0:N].astype(np.float32)
    best = np.full((N, N), 1e9, np.float32)
    second = np.full((N, N), 1e9, np.float32)
    bid = np.zeros((N, N), np.float32)
    for i, (px, py) in enumerate(pts):
        dx = np.abs(xx - px)
        dy = np.abs(yy - py)
        dx = np.minimum(dx, N - dx)
        dy = np.minimum(dy, N - dy)
        # only a window around the point matters
        d = np.sqrt(dx * dx + dy * dy)
        closer = d < best
        second = np.where(closer, best, np.minimum(second, d))
        bid = np.where(closer, rnd[i], bid)
        best = np.where(closer, d, best)
    return best, second, bid


def pores():
    px_per_mm = N / 20.0
    d, _, rid = wrapped_cells(34, 11)                         # ~0.6 mm apart
    r = (0.045 + 0.05 * rid) * px_per_mm                      # pore radius 0.045-0.095 mm
    dimple = np.exp(-0.5 * (d / np.maximum(r, 0.6)) ** 2) * (0.5 + 0.5 * rid)
    f1 = periodic_noise(12, 1.2, (math.radians(60), 6.0))
    f2 = periodic_noise(13, 1.2, (math.radians(-60), 6.0))
    furrow = np.clip(-np.minimum(f1, f2) - 0.6, 0, None)      # thin valleys of two crossing families
    grain = periodic_noise(14, 0.8)
    h = -0.9 * dimple - 0.18 * furrow + 0.06 * grain
    return _norm01(h), (2.0, 2.0)


def knit():
    cols, rows = 16, 20
    yy, xx = np.mgrid[0:N, 0:N].astype(np.float32)
    u = xx / N * cols
    v = yy / N * rows
    fu = u % 1.0
    fv = v % 1.0
    h = np.zeros((N, N), np.float32)
    for s in (-1, 1):
        for dv in (0.0, -1.0, 1.0):                           # legs of the rows above / below interlock
            px = fu - 0.5 - s * 0.18
            py = fv - 0.55 - dv
            a = math.radians(28) * s
            qx = px * math.cos(a) - py * math.sin(a)
            qy = px * math.sin(a) + py * math.cos(a)
            d = np.sqrt((qx / 0.25) ** 2 + (qy / 0.62) ** 2)
            leg = np.sqrt(np.clip(1 - d * d, 0, 1))
            h = np.maximum(h, leg)
    ply = 0.85 + 0.15 * np.sin(2 * math.pi * (u * 6 + v * 3))
    fuzz = periodic_noise(21, 1.0)
    h = h * ply - 0.05 * fuzz
    return _norm01(h), (16 / 2.4, 20 / 3.2)


def twill():
    yy, xx = np.mgrid[0:N, 0:N].astype(np.float32)
    k = 25                                                    # 25 ribs per 2 cm = 0.8 mm pitch, wraps exactly
    rib = 0.5 + 0.5 * np.sin(2 * math.pi * k * (xx + yy) / N)
    slub = periodic_noise(31, 6.0, (math.radians(45), 4.0))
    h = rib ** 1.5 * (0.95 + 0.05 * slub) + 0.05 * periodic_noise(32, 1.0)
    return _norm01(h), (2.0, 2.0)


def leather():
    d1, d2, _ = wrapped_cells(40, 41, 1.0)                    # ~0.5 mm cells
    crease = np.exp(-0.5 * ((d2 - d1) / 1.2) ** 2)
    h = -crease + 0.15 * periodic_noise(42, 2.0)
    return _norm01(h), (2.0, 2.0)


def _norm01(h):
    h = h - h.min()
    return (h / (h.max() + 1e-9)).astype(np.float32)


def to_normal(h, strength):
    dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * 0.5
    dy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * 0.5
    n = np.dstack([-dx * strength, -dy * strength, np.ones_like(h)])
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    return (n * 0.5 + 0.5).astype(np.float32)


TILES = {"pores": (pores, 6.0), "knit": (knit, 3.0), "twill": (twill, 2.0), "leather": (leather, 2.5)}


def make_all():
    """name -> (height, normal, size_cm)"""
    out = {}
    for name, (fn, strength) in TILES.items():
        h, size = fn()
        out[name] = (h, to_normal(h, strength), size)
    return out
