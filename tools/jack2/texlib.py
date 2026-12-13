"""Texture-authoring helpers for Blender 5.3 (bpy + numpy only), after 03_texturing_shading.md section 9.

Images are numpy arrays (H, W, C) with row 0 = the BOTTOM of the image (V = 0), as Blender stores them.
Authoring bakes are EMIT bakes of a temporary emission material (exact, noise-free), one object at a time into
its own image with margin 0, composited by coverage, then dilated here (so no object's margin can overwrite
another object's texels).
"""
import math

import bpy
import numpy as np


# ------------------------------------------------------------------------------------------- images
def new_image(name, size, data=True, float_buffer=True):
    old = bpy.data.images.get(name)
    if old:
        bpy.data.images.remove(old)
    img = bpy.data.images.new(name, size, size, alpha=True, float_buffer=float_buffer, is_data=data)
    img.pixels.foreach_set(np.zeros(size * size * 4, np.float32))
    return img


def img_to_np(img):
    w, h = img.size
    a = np.empty(w * h * 4, np.float32)
    img.pixels.foreach_get(a)
    return a.reshape(h, w, 4)


def np_to_img(arr, img):
    arr = np.ascontiguousarray(arr, dtype=np.float32)
    if arr.ndim == 2:
        arr = np.dstack([arr, arr, arr, np.ones_like(arr)])
    elif arr.shape[2] == 3:
        arr = np.dstack([arr, np.ones(arr.shape[:2], np.float32)])
    img.pixels.foreach_set(arr.ravel())
    img.update()


def image_from_np(name, arr, data=True, float_buffer=False):
    h, w = arr.shape[:2]
    old = bpy.data.images.get(name)
    if old:
        bpy.data.images.remove(old)
    img = bpy.data.images.new(name, w, h, alpha=True, float_buffer=float_buffer, is_data=data)
    np_to_img(arr, img)
    return img


def save_png(img, path, sixteen=False):
    img.filepath_raw = path
    img.file_format = "PNG"
    if sixteen:
        img.use_half_precision = False
    img.save()


def srgb_to_linear(c):
    c = np.clip(c, 0, 1)
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def linear_to_srgb(c):
    c = np.clip(c, 0, 1)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(c, 1 / 2.4) - 0.055)


def rgb8(r, g, b):
    """an sRGB 8-bit colour as linear floats"""
    return srgb_to_linear(np.array([r, g, b], np.float32) / 255.0)


def downsample2(a):
    h, w = a.shape[:2]
    return a.reshape(h // 2, 2, w // 2, 2, -1).mean(axis=(1, 3))


def dilate(arr, valid, px=16):
    """fill texels outside `valid` with the nearest valid value, `px` steps outward (bake padding)"""
    out = arr.copy()
    ok = valid.copy()
    for _ in range(px):
        acc = np.zeros_like(out)
        cnt = np.zeros(ok.shape, np.float32)
        for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (1, -1), (-1, 1), (-1, -1)):
            sh = np.roll(np.roll(ok, dy, 0), dx, 1)
            sv = np.roll(np.roll(out, dy, 0), dx, 1)
            add = sh & ~ok
            acc[add] += sv[add]
            cnt[add] += 1
        new = cnt > 0
        out[new] = acc[new] / cnt[new][..., None] if out.ndim == 3 else acc[new] / cnt[new]
        ok = ok | new
    return out


def blur(a, radius_px):
    """Gaussian blur via FFT (wraps). Only for masks already smooth in 3D, or a 1-2 px softening."""
    if radius_px <= 0:
        return a
    h, w = a.shape[:2]
    fy = np.fft.fftfreq(h)[:, None]
    fx = np.fft.fftfreq(w)[None, :]
    g = np.exp(-2 * (math.pi * radius_px) ** 2 * (fx * fx + fy * fy))
    if a.ndim == 2:
        return np.real(np.fft.ifft2(np.fft.fft2(a) * g)).astype(np.float32)
    return np.dstack([blur(a[..., c], radius_px) for c in range(a.shape[2])])


# ------------------------------------------------------------------------------------------- masks / noise
def smooth01(x):
    x = np.clip(x, 0, 1)
    return x * x * (3 - 2 * x)


def sstep(e0, e1, x):
    return smooth01((x - e0) / (e1 - e0))


def sphere_mask(pos, center, radius, falloff):
    d = np.linalg.norm(pos - np.asarray(center, np.float32), axis=-1)
    return 1 - smooth01((d - radius) / max(falloff, 1e-6))


def ellipsoid_mask(pos, center, radii, falloff=1.0):
    """1 inside the ellipsoid, fading to 0 at (1 + falloff) x radii"""
    q = (pos - np.asarray(center, np.float32)) / np.asarray(radii, np.float32)
    d = np.linalg.norm(q, axis=-1)
    return 1 - smooth01((d - 1.0) / falloff)


def capsule_mask(pos, a, b, radius, falloff):
    a = np.asarray(a, np.float32)
    b = np.asarray(b, np.float32)
    ab = b - a
    t = np.clip(((pos - a) @ ab) / max(float(ab @ ab), 1e-12), 0, 1)
    d = np.linalg.norm(pos - (a + t[..., None] * ab), axis=-1)
    return 1 - smooth01((d - radius) / max(falloff, 1e-6))


def _hash3(ix, iy, iz, seed):
    h = (ix * 73856093) ^ (iy * 19349663) ^ (iz * 83492791) ^ (seed * 2654435761)
    h = (h ^ (h >> 13)) * 1274126177
    return ((h ^ (h >> 16)) & 0xFFFFFF).astype(np.float32) / float(0xFFFFFF)


def value_noise3(p, seed=0):
    p = np.asarray(p, np.float64)
    i = np.floor(p).astype(np.int64)
    f = p - i
    w = f * f * (3 - 2 * f)
    out = 0
    for dx in (0, 1):
        for dy in (0, 1):
            for dz in (0, 1):
                h = _hash3(i[..., 0] + dx, i[..., 1] + dy, i[..., 2] + dz, seed)
                wx = w[..., 0] if dx else 1 - w[..., 0]
                wy = w[..., 1] if dy else 1 - w[..., 1]
                wz = w[..., 2] if dz else 1 - w[..., 2]
                out = out + h * wx * wy * wz
    return out.astype(np.float32)


def fbm3(pos, feature_size_m, octaves=4, gain=0.5, seed=0):
    total, amp, norm = 0, 1.0, 0
    p = pos / feature_size_m
    for o in range(octaves):
        total = total + amp * value_noise3(p * (2 ** o) + 17.3 * o, seed + o)
        norm += amp
        amp *= gain
    return total / norm


def cell_points3(pos, spacing, seed=0, jitter=0.8):
    """nearest jittered-lattice point (Worley F1): returns (distance, per-cell random 0..1)"""
    p = pos / spacing
    base = np.floor(p).astype(np.int64)
    best = np.full(p.shape[:-1], 1e9, np.float32)
    rnd = np.zeros(p.shape[:-1], np.float32)
    for dx in (-1, 0, 1):
        for dy in (-1, 0, 1):
            for dz in (-1, 0, 1):
                c = base + np.array([dx, dy, dz])
                j = np.stack([_hash3(c[..., 0], c[..., 1], c[..., 2], seed + k) for k in range(3)], -1)
                q = c + 0.5 + (j - 0.5) * jitter
                d = np.linalg.norm(p - q, axis=-1)
                better = d < best
                best = np.where(better, d, best)
                rnd = np.where(better, _hash3(c[..., 0], c[..., 1], c[..., 2], seed + 7), rnd)
    return best * spacing, rnd


def height_to_normal(height, strength=1.0):
    dx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) * 0.5
    dy = (np.roll(height, -1, 0) - np.roll(height, 1, 0)) * 0.5
    n = np.dstack([-dx * strength, -dy * strength, np.ones_like(height)])
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    return n * 0.5 + 0.5


# ------------------------------------------------------------------------------------------- baking
def setup_cycles(samples=4):
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.samples = samples
    sc.cycles.device = "CPU"
    try:
        prefs = bpy.context.preferences.addons["cycles"].preferences
        for kind in ("OPTIX", "CUDA", "HIP", "ONEAPI"):
            try:
                prefs.compute_device_type = kind
            except TypeError:
                continue
            prefs.get_devices()
            devs = [d for d in prefs.devices if d.type == kind]
            if devs:
                for d in prefs.devices:
                    d.use = d.type == kind
                sc.cycles.device = "GPU"
                return kind
    except Exception:
        pass
    return "CPU"


def emit_material(name, build):
    """a temporary material whose emission is build(nt) -> colour socket"""
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    nt = m.node_tree
    for n in list(nt.nodes):
        nt.nodes.remove(n)
    em = nt.nodes.new("ShaderNodeEmission")
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    nt.links.new(build(nt), em.inputs["Color"])
    nt.links.new(em.outputs["Emission"], out.inputs["Surface"])
    return m


def _target(m, img):
    nt = m.node_tree
    n = nt.nodes.get("__bake_target") or nt.nodes.new("ShaderNodeTexImage")
    n.name = "__bake_target"
    n.image = img
    nt.nodes.active = n


def bake_emit(obj, mat, img, high=None, extrusion=0.002, ray=0.004, samples=1, btype="EMIT"):
    """bake material `mat` (on obj, or on `high` for selected-to-active) into img, margin 0. Returns coverage."""
    sc = bpy.context.scene
    sc.cycles.samples = samples
    keep = {}
    src = high if high is not None else obj
    keep[src.name] = [s.material for s in src.material_slots]
    if not src.material_slots:
        src.data.materials.append(mat)
        keep[src.name] = None
    else:
        for s in src.material_slots:
            s.material = mat
    if high is not None:
        keep_low = [s.material for s in obj.material_slots]
        tmp = bpy.data.materials.get("__bake_low") or bpy.data.materials.new("__bake_low")
        if not obj.material_slots:
            obj.data.materials.append(tmp)
            keep_low = None
        else:
            for s in obj.material_slots:
                s.material = tmp
        _target(tmp, img)
    else:
        _target(mat, img)
    img.pixels.foreach_set(np.zeros(img.size[0] * img.size[1] * 4, np.float32))
    bpy.ops.object.select_all(action="DESELECT")
    if high is not None:
        high.select_set(True)
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    kw = dict(type=btype, margin=0, use_clear=False)
    if btype == "NORMAL":
        kw.update(normal_space="TANGENT", normal_r="POS_X", normal_g="POS_Y", normal_b="POS_Z")
    if high is not None:
        kw.update(use_selected_to_active=True, cage_extrusion=extrusion, max_ray_distance=ray)
    bpy.ops.object.bake(**kw)
    # restore materials
    if keep[src.name] is None:
        src.data.materials.clear()
    else:
        for s, m in zip(src.material_slots, keep[src.name]):
            s.material = m
    if high is not None:
        if keep_low is None:
            obj.data.materials.clear()
        else:
            for s, m in zip(obj.material_slots, keep_low):
                s.material = m
    a = img_to_np(img)
    return a


def attr_socket(nt, name, kind="Fac"):
    at = nt.nodes.new("ShaderNodeAttribute")
    at.attribute_name = name
    return at.outputs[kind]


def geo_socket(nt, out):
    g = nt.nodes.new("ShaderNodeNewGeometry")
    return g.outputs[out]


def encode(nt, sock, scale=0.5, offset=0.5):
    """vector -> colour as v*scale+offset (keeps negative values out of the emission)"""
    mm = nt.nodes.new("ShaderNodeVectorMath")
    mm.operation = "MULTIPLY_ADD"
    mm.inputs[1].default_value = (scale, scale, scale)
    mm.inputs[2].default_value = (offset, offset, offset)
    nt.links.new(sock, mm.inputs[0])
    return mm.outputs["Vector"]
