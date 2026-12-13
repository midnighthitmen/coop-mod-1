"""Small wet parts that make the eye read as real (adult-male eye region, see docs in commit log):
- caruncle: the pink fleshy mound filling the inner corner (where the lids meet beyond the globe)
- plica: the thin pink fold just outside it, lying on the eyeball
- tear line: the wet strip (tear meniscus, ~0.2-0.3 mm high) along the lower lid where it meets the eye
All sizes in mm here, objects are built in metres like the rest of the head.
"""
import bpy, bmesh, math
import numpy as np


def _ellipsoid(name, c, r, rot_y_deg, mat, coll):
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    bmesh.ops.create_uvsphere(bm, u_segments=24, v_segments=16, radius=1.0)
    a = math.radians(rot_y_deg)
    for v in bm.verts:
        x, y, z = v.co.x * r[0], v.co.y * r[1], v.co.z * r[2]
        x, z = x * math.cos(a) - z * math.sin(a), x * math.sin(a) + z * math.cos(a)   # tilt in the face plane
        v.co = ((c[0] + x) * 0.001, (c[1] + y) * 0.001, (c[2] + z) * 0.001)
    bm.to_mesh(me); bm.free()
    for p in me.polygons:
        p.use_smooth = True
    ob = bpy.data.objects.new(name, me)
    ob.data.materials.append(mat)
    coll.objects.link(ob)
    return ob


def caruncles(eye_c, eye_r, mat, coll):
    """eye_c, eye_r in mm. The caruncle sits just nasal of the globe's edge, its front level with the
    lid margins, ~4.5 x 3.5 mm, slightly taller at its nasal end."""
    obs = []
    for s in (1, -1):
        nasal_edge = eye_c[0] - eye_r                       # globe edge toward the nose (x of left eye)
        c = ((nasal_edge - 0.7) * s, eye_c[1] - 7.6, eye_c[2] - 0.6)
        obs.append(_ellipsoid(f"caruncle_{'L' if s > 0 else 'R'}", c, (2.7, 2.8, 2.2), 12 * s, mat, coll))
    return obs


def tear_lines(cage, head_eval_bvh, eye_c, eye_r, mat, coll):
    """thin wet tube along the lower lid's back edge, pressed into the corner between lid and globe"""
    obs = []
    for s in (1, -1):
        nm = "L" if s > 0 else "R"
        ids = cage.groups["lidback_lo_" + nm]
        C = np.array([cage.V[i] for i in ids], dtype=float)            # mm
        ec = np.array([eye_c[0] * s, eye_c[1], eye_c[2]])
        pts = []
        for p in C:
            q = head_eval_bvh.find_nearest(tuple(p * 0.001))[0]
            q = np.array(q) * 1000 if q is not None else p
            d = q - ec
            d /= np.linalg.norm(d)
            g = ec + d * (eye_r + 0.12)                    # on the eye surface, just in front of it
            pts.append(0.55 * g + 0.45 * q)
        P = np.array(pts)
        # resample evenly and keep the middle 90 % (the tear strip fades at both corners)
        seg = np.linalg.norm(np.diff(P, axis=0), axis=1)
        cum = np.concatenate([[0], np.cumsum(seg)]); cum /= cum[-1]
        u = np.linspace(0.05, 0.95, 40)
        R = np.stack([np.interp(u, cum, P[:, j]) for j in range(3)], 1)
        cd = bpy.data.curves.new("tear_" + nm, "CURVE")
        cd.dimensions = "3D"
        cd.bevel_depth = 0.00022                           # 0.22 mm radius
        cd.bevel_resolution = 3
        sp = cd.splines.new("POLY")
        sp.points.add(len(R) - 1)
        for i, (p, uu) in enumerate(zip(R, u)):
            sp.points[i].co = (*(p * 0.001), 1)
            sp.points[i].radius = math.sin(math.pi * (uu - 0.05) / 0.9) ** 0.5
        ob = bpy.data.objects.new("tear_" + nm, cd)
        ob.data.materials.append(mat)
        coll.objects.link(ob)
        obs.append(ob)
    return obs


def caruncle_material(name="caruncle", dead=0.0):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    # moist pink mucosa with a few tiny bumps (fine hairs/glands); darker, greyer when dead
    col = (0.62, 0.27, 0.26) if dead < 0.5 else (0.42, 0.26, 0.27)
    noise = nt.nodes.new("ShaderNodeTexNoise"); noise.inputs["Scale"].default_value = 900
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].color = (col[0] * 0.8, col[1] * 0.75, col[2] * 0.75, 1)
    ramp.color_ramp.elements[1].color = (*col, 1)
    nt.links.new(noise.outputs["Fac"], ramp.inputs[0])
    nt.links.new(ramp.outputs[0], b.inputs["Base Color"])
    bump = nt.nodes.new("ShaderNodeBump"); bump.inputs["Distance"].default_value = 0.00005
    nt.links.new(noise.outputs["Fac"], bump.inputs["Height"])
    nt.links.new(bump.outputs[0], b.inputs["Normal"])
    b.inputs["Roughness"].default_value = 0.12 if dead < 0.5 else 0.35
    b.inputs["Subsurface Weight"].default_value = 0.6
    b.inputs["Subsurface Radius"].default_value = (1.0, 0.35, 0.25)
    b.inputs["Subsurface Scale"].default_value = 0.0015
    return m


def tear_material(name="tear", dead=0.0):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (0.9, 0.9, 0.9, 1)
    b.inputs["Transmission Weight"].default_value = 1.0
    b.inputs["IOR"].default_value = 1.336
    b.inputs["Roughness"].default_value = 0.02 if dead < 0.5 else 0.4
    return m
