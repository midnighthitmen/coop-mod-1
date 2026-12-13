"""Stage 6 (Blender, background): UVs, authoring bakes and the first rule-made textures for Jack v2.

blender -b --factory-startup --python tools/jack2/stage6.py -- <out folder> [--samples 64] [--reuse-bakes]

  6a  uvs.py: seams by rule, unwrap, density bias, pack into two 2048 sets (skin, cloth); UV layout images
  6b  bakes (EMIT, per object, composited by coverage): world position, world normal, AO 10 cm, cavity 6 mm,
      region id, hair paint (skin, from the paint shell), shoe two-tone distance (cloth); cached in bakes_*.npz
  6c  texgen.py: skin colour / roughness / detail mask + chain tattoos; cloth colour / roughness / height
      (Aran cables, rib, twill, brogue holes) / sheen; written to textures/ (colour sRGB 8-bit, data 16-bit)
  6d  preview materials from the textures; clay / silhouette (for sheet.py), colour views, Cycles close-ups

Saves jack_v###.blend and stage6.json.
"""
import json
import math
import os
import sys
import time

import bmesh
import bpy
import numpy as np
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import stage1 as S1       # noqa: E402
import stage4 as S4       # noqa: E402
import clothes as CL      # noqa: E402
import hair as HR         # noqa: E402
import uvs as UV          # noqa: E402
import texlib as T        # noqa: E402
import texgen as TG       # noqa: E402

OUT = S1.OUT
SIZE = UV.SIZE
REUSE = "--reuse-bakes" in sys.argv
TEX = os.path.join(OUT, "textures")


# ------------------------------------------------------------------------------------------- bakes
def _pos_mat():
    return T.emit_material("__pos", lambda nt: T.encode(nt, T.geo_socket(nt, "Position"), 0.25, 0.5))


def _nrm_mat():
    return T.emit_material("__nrm", lambda nt: T.encode(nt, T.geo_socket(nt, "Normal"), 0.5, 0.5))


def _ao_mat(name, dist, local):
    def b(nt):
        ao = nt.nodes.new("ShaderNodeAmbientOcclusion")
        ao.samples = 16
        ao.only_local = local
        ao.inputs["Distance"].default_value = dist
        return ao.outputs["AO"]
    return T.emit_material(name, b)


def _attr_mat(name, attr, scale, offset):
    def b(nt):
        s = T.attr_socket(nt, attr)
        mm = nt.nodes.new("ShaderNodeMath")
        mm.operation = "MULTIPLY_ADD"
        mm.inputs[1].default_value = scale
        mm.inputs[2].default_value = offset
        nt.links.new(s, mm.inputs[0])
        return mm.outputs["Value"]
    return T.emit_material(name, b)


def solidify(objs, on):
    for ob in objs:
        for m in ob.modifiers:
            if m.type == "SOLIDIFY":
                m.show_render = m.show_viewport = on


def bake_set(names, objs, extra, img, hair_coll):
    """composited authoring maps for one texture set: dict of (H, W, C) arrays + 'valid'"""
    H = W = SIZE
    maps = {"pos": np.zeros((H, W, 3), np.float32), "nrm": np.zeros((H, W, 3), np.float32),
            "ao": np.ones((H, W), np.float32), "cav": np.ones((H, W), np.float32),
            "reg": np.zeros((H, W), np.float32), "x": np.zeros((H, W), np.float32)}
    valid = np.zeros((H, W), bool)
    mats = {"pos": _pos_mat(), "nrm": _nrm_mat(), "ao": _ao_mat("__ao", 0.10, False),
            "cav": _ao_mat("__cav", 0.006, True), "reg": _attr_mat("__reg", "region", 0.01, 0.0)}
    sc = bpy.context.scene
    for name in names:
        ob = objs[name]
        t0 = time.time()
        a = T.bake_emit(ob, mats["pos"], img)
        cov = a[..., 3] > 0.5
        maps["pos"][cov] = (a[..., :3][cov] - 0.5) / 0.25
        valid |= cov
        a = T.bake_emit(ob, mats["nrm"], img)
        maps["nrm"][cov] = a[..., :3][cov] * 2 - 1
        a = T.bake_emit(ob, mats["reg"], img)
        maps["reg"][cov] = np.round(a[..., 0][cov] * 100)
        # occlusion without the hair shells (they would shade the scalp black)
        sc.collection.children.unlink(hair_coll)
        a = T.bake_emit(ob, mats["ao"], img, samples=8)
        maps["ao"][cov] = a[..., 0][cov]
        a = T.bake_emit(ob, mats["cav"], img, samples=8)
        maps["cav"][cov] = a[..., 0][cov]
        sc.collection.children.link(hair_coll)
        if name in extra:
            kind, mat, high = extra[name]
            a = T.bake_emit(ob, mat, img, high=high, extrusion=0.002, ray=0.004) if high else T.bake_emit(ob, mat, img)
            got = a[..., 3] > 0.5
            if kind == "paint":
                maps["x"][cov & got] = a[..., 0][cov & got]
            else:
                maps["x"][cov] = (a[..., 0][cov] - 0.5) / 20.0
        print("BAKED", name, "%.1fs" % (time.time() - t0), int(cov.sum()))
    maps["valid"] = valid
    return maps


def save_bakes(path, m):
    np.savez_compressed(path, **{k: (v.astype(np.float16) if v.dtype == np.float32 and k != "pos" else v)
                                 for k, v in m.items()})


def load_bakes(path):
    z = np.load(path)
    return {k: (z[k].astype(np.float32) if z[k].dtype == np.float16 else z[k]) for k in z.files}


# ------------------------------------------------------------------------------------------- texture images
def write_maps(prefix, valid, layers):
    """layers: name -> (array HxW or HxWx3, 'srgb'|'data'); dilated 16 px, saved, returned as Blender images"""
    os.makedirs(TEX, exist_ok=True)
    out = {}
    for name, (arr, kind) in layers.items():
        a = T.dilate(arr, valid, UV.MARGIN_PX)
        if kind == "srgb":
            a = T.linear_to_srgb(a)
        img = T.image_from_np("%s_%s" % (prefix, name), a, data=(kind != "srgb"), float_buffer=(kind == "data16"))
        T.save_png(img, os.path.join(TEX, "%s_%s.png" % (prefix, name)), sixteen=(kind == "data16"))
        img.filepath = os.path.join(TEX, "%s_%s.png" % (prefix, name))
        out[name] = img
    return out


def tex_node(nt, img, data):
    n = nt.nodes.new("ShaderNodeTexImage")
    n.image = img
    n.interpolation = "Cubic" if not data else "Linear"
    img.colorspace_settings.name = "Non-Color" if data else "sRGB"
    return n


def skin_material(imgs):
    m = bpy.data.materials.new("SkinTex")
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    c = tex_node(nt, imgs["col"], False)
    r = tex_node(nt, imgs["rough"], True)
    nt.links.new(c.outputs["Color"], b.inputs["Base Color"])
    nt.links.new(r.outputs["Color"], b.inputs["Roughness"])
    b.inputs["Subsurface Weight"].default_value = 0.2
    b.inputs["Subsurface Radius"].default_value = (1.0, 0.36, 0.2)
    b.inputs["Subsurface Scale"].default_value = 0.004
    b.inputs["Specular IOR Level"].default_value = 0.45
    # fine skin grain until the pore detail map exists (stage 6 part 2)
    nz = nt.nodes.new("ShaderNodeTexNoise")
    nz.inputs["Scale"].default_value = 2500.0
    nz.inputs["Detail"].default_value = 2.0
    bp = nt.nodes.new("ShaderNodeBump")
    bp.inputs["Strength"].default_value = 0.08
    bp.inputs["Distance"].default_value = 0.0002
    nt.links.new(nz.outputs["Fac"], bp.inputs["Height"])
    nt.links.new(bp.outputs["Normal"], b.inputs["Normal"])
    return m


def cloth_material(imgs):
    m = bpy.data.materials.new("ClothTex")
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    c = tex_node(nt, imgs["col"], False)
    r = tex_node(nt, imgs["rough"], True)
    h = tex_node(nt, imgs["height"], True)
    s = tex_node(nt, imgs["sheen"], True)
    nt.links.new(c.outputs["Color"], b.inputs["Base Color"])
    nt.links.new(r.outputs["Color"], b.inputs["Roughness"])
    nt.links.new(s.outputs["Color"], b.inputs["Sheen Weight"])
    b.inputs["Sheen Roughness"].default_value = 0.45
    bp = nt.nodes.new("ShaderNodeBump")
    bp.inputs["Strength"].default_value = 1.0
    bp.inputs["Distance"].default_value = 0.004
    nt.links.new(h.outputs["Color"], bp.inputs["Height"])
    nt.links.new(bp.outputs["Normal"], b.inputs["Normal"])
    return m


def assign(ob, m):
    ob.data.materials.clear()
    ob.data.materials.append(m)
    for p in ob.data.polygons:
        p.material_index = 0


# ------------------------------------------------------------------------------------------- main
def nose_tip(head):
    dg = bpy.context.evaluated_depsgraph_get()
    ev = head.evaluated_get(dg)
    me = ev.to_mesh()
    mw = head.matrix_world
    best = None
    for v in me.vertices:
        p = mw @ v.co
        if abs(p.x) < 0.004 and 1.69 < p.z < 1.75 and (best is None or p.y < best.y):
            best = p
    ev.to_mesh_clear()
    return best


def main():
    t_start = time.time()
    B = S4.build_all()
    tc, tj, c, body, joints, hobs, cc, cl, lm = (B[k] for k in ("tc", "tj", "c", "body", "joints", "hobs", "cc", "cl", "lm"))
    hc = S1.collection("hair")
    hr = HR.build(hc, hobs["head"], [hobs["ear_L"], hobs["ear_R"]], lm, OUT)
    bpy.context.view_layer.update()
    lm = {k: tuple(v) for k, v in lm.items()}
    lm["nose_tip"] = tuple(nose_tip(hobs["head"]))
    objs = {o.name: o for o in bpy.data.objects}

    # ---- 6a UVs
    rep = UV.run(objs, joints, cl["trousers"])
    # island packing is not repeatable run to run: cached bakes are only valid with the UVs they were made on
    uv_cache = os.path.join(OUT, "uvs_cache.npz")
    if REUSE and os.path.exists(uv_cache):
        z = np.load(uv_cache)
        for n in UV.SKIN_SET + UV.CLOTH_SET:
            objs[n].data.uv_layers.active.data.foreach_set("uv", z[n])
    else:
        store = {}
        for n in UV.SKIN_SET + UV.CLOTH_SET:
            a = np.zeros(len(objs[n].data.loops) * 2, np.float32)
            objs[n].data.uv_layers.active.data.foreach_get("uv", a)
            store[n] = a
        np.savez_compressed(uv_cache, **store)
    print("UV", json.dumps({k: rep[k] for k in ("skin", "cloth", "z_crotch")}, default=str)[:2000])
    for key, names in (("skin", UV.SKIN_SET), ("cloth", UV.CLOTH_SET)):
        lay = UV.layout_image([objs[n] for n in names], key)
        T.save_png(T.image_from_np("layout_" + key, lay, data=False), os.path.join(OUT, "uv_%s.png" % key))

    # ---- 6b bakes (the target mannequin is not part of the scene's light)
    arms = {sx: UV.arm_frame(joints, sx) for sx in (1, -1)}
    arms_np = {sx: (np.array(arms[sx][0]["wrist"], np.float32), np.array(arms[sx][1], np.float32),
                    np.array(arms[sx][2], np.float32)) for sx in (1, -1)}
    joints_np = {k: tuple(v) for k, v in joints.items()}
    paths = {k: os.path.join(OUT, "bakes_%s.npz" % k) for k in ("skin", "cloth")}
    tc_keep = list(tc.objects)
    bpy.context.scene.collection.children.unlink(tc)
    if REUSE and os.path.exists(uv_cache) and all(os.path.exists(p) for p in paths.values()):
        bk = {k: load_bakes(p) for k, p in paths.items()}
    else:
        T.setup_cycles()
        img = T.new_image("__bake", SIZE)
        solidify([cl["sweater"], cl["trousers"]], False)
        paint_mat = _attr_mat("__paint", "paint", 1.0, 0.0)
        dark_mat = _attr_mat("__dark", "dark", 20.0, 0.5)
        extra = {"jack_head_cage": ("paint", paint_mat, hr["paint"])}
        for n in ("jack_shoe_upper_L", "jack_shoe_upper_R"):
            extra[n] = ("dark", dark_mat, None)
        bk = {"skin": bake_set(UV.SKIN_SET, objs, extra, img, hc),
              "cloth": bake_set(UV.CLOTH_SET, objs, extra, img, hc)}
        solidify([cl["sweater"], cl["trousers"]], True)
        for k, p in paths.items():
            save_bakes(p, bk[k])
    bpy.context.scene.collection.children.link(tc)
    print("BAKES done %.0fs" % (time.time() - t_start))

    # ---- 6c textures from rules
    S = bk["skin"]
    v = S["valid"]
    col, rough, detail, tattoo = TG.skin(S["pos"][v], S["nrm"][v], S["ao"][v], S["cav"][v], S["reg"][v].astype(int),
                                         S["x"][v], lm, arms_np)
    H = W = SIZE
    full = lambda a, ch: (np.zeros((H, W, ch), np.float32) if ch > 1 else np.zeros((H, W), np.float32))  # noqa: E731

    def put(a):
        o = full(a, a.shape[1] if a.ndim == 2 else 1)
        o[v] = a
        return o
    mask = np.dstack([put(S["ao"][v]), put(rough), put(S["cav"][v]), put(detail)])
    skin_imgs = write_maps("jack_skin", v, {"col": (put(col), "srgb"), "rough": (put(rough), "data"),
                                            "mask": (mask, "data"), "tattoo": (put(tattoo), "data")})
    C = bk["cloth"]
    v = C["valid"]
    col, rough, height, sheen = TG.cloth(C["pos"][v], C["nrm"][v], C["ao"][v], C["cav"][v], C["reg"][v].astype(int),
                                         C["x"][v], arms_np, joints_np)
    mask = np.dstack([put(C["ao"][v]), put(rough), put(C["reg"][v] / 100.0), put(sheen)])
    cloth_imgs = write_maps("jack_cloth", v, {"col": (put(col), "srgb"), "rough": (put(rough), "data"),
                                              "height": (put(height), "data16"), "sheen": (put(sheen), "data"),
                                              "mask": (mask, "data")})
    print("TEXTURES done %.0fs" % (time.time() - t_start))

    # ---- 6d preview materials
    sm, cm = skin_material(skin_imgs), cloth_material(cloth_imgs)
    for n in UV.SKIN_SET:
        assign(objs[n], sm)
    for n in UV.CLOTH_SET:
        assign(objs[n], cm)
    hr["paint"].hide_render = True                 # baked into the skin now

    # clay / silhouette (for sheet.py): body + head + clothes + helmet
    keep = S4.keep_materials(list(c.objects) + list(cc.objects) + list(hc.objects))
    sc, cam, ko, fo, clay = S1.setup_scene()
    data = {"stature": S1.S, "heads": S1.P.HEADS,
            "camera": {"ortho_scale": S1.ORTHO, "cam_z": S1.CAM_Z, "res": [S1.RES_X, S1.RES_Y]},
            "guides": dict(S1.H), "head": S1.P.HEAD, "subjects": {}}
    tm = S1.measure(list(tc.objects), tj)
    files = S1.render_subject(sc, cam, ko, fo, clay, tc.name, [tc, c, cc, hc], "target")
    data["subjects"]["target"] = {"measure": tm, "checks": S1.compare(tm), "files": files}
    view = S1.collection("dressed")
    for ob in list(c.objects) + list(cc.objects) + [hr["helmet"]]:
        view.objects.link(ob)
        for col_ in (c, cc, hc):
            if ob.name in col_.objects:
                col_.objects.unlink(ob)
    files = S1.render_subject(sc, cam, ko, fo, clay, view.name, [tc, c, cc, hc, view], "current")
    data["subjects"]["current"] = {"measure": {}, "checks": [], "files": files}
    S4.restore_materials(keep)
    for ob in (hr["cards"], hr["paint"]):
        view.objects.link(ob)
        hc.objects.unlink(ob)

    # colour views (Eevee)
    for cl_ in bpy.data.collections:
        cl_.hide_render = cl_.name != view.name
    sc.render.engine = "BLENDER_EEVEE"
    sc.view_settings.view_transform = "AgX"
    sc.render.film_transparent = False
    sc.eevee.taa_render_samples = 128
    ko.data.energy = 4.0
    fo.data.energy = 1.0
    for vv, yaw in (("front", 0), ("q34", 35), ("back", 180), ("side", 90)):
        S1.place_camera(cam, ko, fo, yaw)
        f = os.path.join(OUT, "current_col_%s.png" % vv)
        sc.render.filepath = f
        bpy.ops.render.render(write_still=True)
        data["subjects"]["current"]["files"]["col_" + vv] = f

    # close-ups (Cycles)
    sc.cycles.transparent_max_bounces = 48
    sc.cycles.max_bounces = 16
    hcen = (0.0, -0.005, 1.765)
    wl = tuple(arms[1][0]["wrist"])
    wr = tuple(arms[-1][0]["wrist"])
    centres = {
        "face_front": (hcen, 0, 3, 0.55),
        "face_q34": (hcen, 35, 6, 0.55),
        "face_side": (hcen, 80, 3, 0.55),
        "wrist_L_inner": ((wl[0] - 0.02, wl[1], wl[2] + 0.0), 20, -55, 0.40),
        "wrist_L_top": ((wl[0] - 0.02, wl[1], wl[2] + 0.01), 10, 60, 0.40),
        "hand_R": ((wr[0] - 0.05, wr[1], wr[2]), -20, 35, 0.50),
        "sweater_front": ((0.0, -0.15, 1.30), 0, 5, 0.85),
        "sweater_q34": ((0.05, -0.10, 1.32), 35, 10, 1.0),
        "sleeve_L": ((0.50, -0.02, 1.36), 20, 25, 0.8),
        "collar": ((0.0, -0.06, 1.60), 20, 12, 0.6),
        "trousers": ((0.0, -0.10, 0.62), 15, 5, 1.6),
        "shoes": ((0.0, -0.12, 0.05), 25, 28, 0.75),
    }
    data["subjects"]["current"]["files"].update(S4.closeups(sc, data, (view.name,), centres, prefix="tex_"))
    for key in ("skin", "cloth"):
        data["subjects"]["current"]["files"]["tex_uv_" + key] = os.path.join(OUT, "uv_%s.png" % key)
        data["subjects"]["current"]["files"]["tex_map_" + key] = os.path.join(TEX, "jack_%s_col.png" % key)

    n = S4.next_blend()
    data["subjects"]["current"]["label"] = "NEW JACK v%03d" % n
    data["uv"] = {k: rep[k] for k in ("skin", "cloth")}
    data["landmarks"] = lm
    with open(os.path.join(OUT, "stage6.json"), "w") as f:
        json.dump(data, f, indent=1, default=lambda o: list(o))
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "jack_v%03d.blend" % n))
    print("STAGE6 OK v%03d %.0fs" % (n, time.time() - t_start))


if __name__ == "__main__":
    main()
