"""Jack v2 target proportions: the numbers every build and check script uses (no Blender needed).

Sources (see docs/art):
- Stature 1.88 m: Jack's passport in BioShock 1 (6 ft 2 in)          - jack_reference.md 2.2
- Body: ANSUR II 50th-percentile man scaled to stature, head-unit canon - 01_art_fundamentals.md 1.2-1.3
- Face mm: typical adult male values                                   - 01_art_fundamentals.md 2.3 / 8.1
- Style: BioShock = realistic proportions, slightly heavy-boned 1950s man; exaggeration goes into wear, not
  anatomy (jack_reference.md 3) -> only small multipliers.

Units: metres, authoring frame = Blender's: character faces -Y, his left = +X, up = +Z, soles at z = 0.
"""

STATURE = 1.88          # passport: 6 ft 2 in
HEADS = 7.5             # real adult man (01: "start from 7.5-7.75 heads")
HEAD = STATURE / HEADS  # 0.2507 m, crown to chin
REF_STATURE = 1.78      # the 1.3 table is for a 1.78 m man; lengths scale by STATURE / REF_STATURE
K = STATURE / REF_STATURE

# heights above the floor as fractions of stature (01 table 1.3; joint pivots added for the skeleton)
HEIGHT_FRAC = {
    "vertex":        1.000,   # top of skull
    "eye":           0.934,
    "chin":          1.0 - 1.0 / HEADS,   # one head down = 0.8667
    "c7":            0.850,   # back of neck base
    "acromion":      0.820,   # bony shoulder tip
    "nipple":        0.730,
    "navel":         0.600,
    "trochanter":    0.512,   # side hip bump ~ hip joint height
    "crotch":        0.470,
    "fingertip":     0.373,   # arm hanging (not in A-pose)
    "knee":          0.284,   # kneecap centre ~ knee pivot
    "calf_widest":   0.200,
    "ankle":         0.040,   # outer ankle bone; ankle pivot ~0.045
}

# lengths / widths in metres for Jack (1.3 table x K), plus Jack-specific build notes
LENGTH = {
    "bideltoid":     0.516 * K,   # shoulder width over the deltoids (silhouette)
    "biacromial":    0.421 * K,   # bone to bone; arm pivots sit ~2.5 cm inside each end
    "hip_width":     0.349 * K,
    "chest_depth":   0.257 * K,
    "chest_breadth": 0.335 * K,   # across the ribcage under the arms (ANSUR II chest breadth ~0.33 m)
    "waist_depth":   0.230 * K,   # fit young man: flatter than the survey's 0.255 abdominal depth
    "head_length":   0.203 * K,   # brow to back of skull
    "head_breadth":  0.156 * K,
    "upper_arm":     0.368 * K,   # shoulder pivot to elbow pivot
    "forearm":       0.291 * K,   # elbow to wrist (elbow-fingertip 0.487 minus hand 0.196)
    "hand":          0.196 * K,   # wrist crease to middle fingertip
    "hand_breadth":  0.088 * K,
    "thigh":         (0.512 - 0.284) * 1.78 * K,   # hip pivot to knee pivot
    "shin":          (0.284 - 0.045) * 1.78 * K,   # knee pivot to ankle pivot
    "foot":          0.275 * K,
    "foot_breadth":  0.102 * K,
    "neck_width":    0.125 * K,   # front view
}

# style multipliers on top of realism (01 section 8.8: "STYLE_BIOSHOCK_REALIST")
STYLE = {
    "head_scale": 1.00, "hand_scale": 1.08, "jaw_width": 1.05, "brow_ridge": 1.10, "shoulder_width": 1.03,
}

# face, mm (adult male, scaled to Jack's head; override from references later)
FACE_MM = {
    "pupil_distance": 64, "eye_width": 32, "intercanthal": 33, "nose_width": 36, "mouth_width": 52,
    "face_height_n_me": 122, "bizygomatic": 140, "bigonial": 105 * 1.05, "ear_length": 64,
}

# A-pose of the game's stand-in skeleton that our animation copying expects (current tools/jack model):
# upper arms ~23 deg below horizontal, palms down; legs straight, feet slightly apart.
ARM_DOWN_DEG = 23.0

# how close a measurement must be before the check passes
TOL_FRAC = 0.015        # heights: +-1.5 % of stature (~2.8 cm)
TOL_RATIO = 0.06        # lengths/widths: +-6 %


def heights_m():
    return {k: v * STATURE for k, v in HEIGHT_FRAC.items()}


def targets():
    """Everything the checker compares, in one dict of {name: (target, tolerance, unit)}."""
    t = {}
    for k, v in HEIGHT_FRAC.items():
        t["h_" + k] = (v * STATURE, TOL_FRAC * STATURE, "m")
    for k, v in LENGTH.items():
        s = STYLE["hand_scale"] if k.startswith("hand") else STYLE["shoulder_width"] if k == "bideltoid" else 1.0
        t["l_" + k] = (v * s, v * s * TOL_RATIO, "m")
    t["r_heads"] = (HEADS, 0.25, "heads")
    return t


if __name__ == "__main__":
    for k, (v, tol, u) in targets().items():
        print("%-16s %7.3f +- %.3f %s" % (k, v, tol, u))
