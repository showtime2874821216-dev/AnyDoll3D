#!/usr/bin/env python3
"""Bake Robin 1.51 [20] Arm + [21] Body onto robin.pack rest space.

The native pack stays the character: head, hair, face, clothes, calves, and the
v3.8.9 bare feet. This script only produces the missing bare-body graft used
when clothes are hidden.

Pitfalls handled here:
  * every grafted vertex, not just seams, is mapped into a porcelain skin island
    of Robin_Body_Map1_D so interior interpolation cannot pick clothing texels
  * MMD Z-flip plus reversed winding, then outward-normal rebuild
  * neck-to-ankle similarity align into robin.pack rest space, then twist/chest/finger weights
  * gradual joint weights, accessory-hole caps, and seam snap at neck and calves
"""
from __future__ import annotations

import math
import struct
from collections import defaultdict, deque
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
PMX_PATH = Path("/tmp/robin151/extracted/知更鸟1.51by mobius.pmx")
BODY1_BIN = Path("/tmp/robin_body1.bin")
TEX_PATH = Path("/tmp/robin_assets/textures/Robin_Body_Map1_D.png")
OUT_HDR = ROOT / "engine/robin_core/robin_bare_body_data.h"

# Warm peach island shared by native calves and v3.8.9 bare feet.
# The cooler torso swatch (0.512, 0.548) is porcelain but reads purple-white on device.
SKIN_MATCH = (0.318, 0.728)
SKIN_TORSO = SKIN_MATCH
WELD_Y = 0.548


def r_u8(f):
    return struct.unpack("<B", f.read(1))[0]


def r_i32(f):
    return struct.unpack("<i", f.read(4))[0]


def r_f32(f):
    return struct.unpack("<f", f.read(4))[0]


def r_vec(f, n):
    return struct.unpack("<" + "f" * n, f.read(4 * n))


def r_text(f, enc):
    n = r_i32(f)
    raw = f.read(n)
    return raw.decode("utf-16-le", "replace") if enc == 0 else raw.decode("utf-8", "replace")


def r_index(f, size, signed=True):
    if size == 1:
        return struct.unpack("<b" if signed else "<B", f.read(1))[0]
    if size == 2:
        return struct.unpack("<h" if signed else "<H", f.read(2))[0]
    return r_i32(f)


def load_pmx(path: Path):
    with path.open("rb") as f:
        magic = f.read(4)
        if magic != b"PMX ":
            raise SystemExit("not a PMX")
        ver = r_f32(f)
        gcnt = r_u8(f)
        g = list(f.read(gcnt))
        enc, add_uv, vidx, tidx, midx, bidx, moidx, ridx = g[:8]
        for _ in range(4):
            r_text(f, enc)
        nv = r_i32(f)
        verts = []
        for _ in range(nv):
            pos = r_vec(f, 3)
            nrm = r_vec(f, 3)
            uv = r_vec(f, 2)
            for _k in range(add_uv):
                r_vec(f, 4)
            wtype = r_u8(f)
            bones = [-1, -1, -1, -1]
            wgts = [0.0, 0.0, 0.0, 0.0]
            if wtype == 0:
                bones[0] = r_index(f, bidx)
                wgts[0] = 1.0
            elif wtype == 1:
                bones[0] = r_index(f, bidx)
                bones[1] = r_index(f, bidx)
                w = r_f32(f)
                wgts[0], wgts[1] = w, 1.0 - w
            elif wtype in (2, 4):
                bones = [r_index(f, bidx) for _k in range(4)]
                wgts = list(r_vec(f, 4))
            elif wtype == 3:
                bones[0] = r_index(f, bidx)
                bones[1] = r_index(f, bidx)
                w = r_f32(f)
                wgts[0], wgts[1] = w, 1.0 - w
                r_vec(f, 3)
                r_vec(f, 3)
                r_vec(f, 3)
            else:
                raise SystemExit(f"bad weight type {wtype}")
            r_f32(f)
            verts.append((pos, nrm, uv, bones, wgts))
        ni = r_i32(f)
        indices = [r_index(f, vidx, signed=False) for _ in range(ni)]
        nt = r_i32(f)
        for _ in range(nt):
            r_text(f, enc)
        nm = r_i32(f)
        mats = []
        off = 0
        for i in range(nm):
            njp = r_text(f, enc)
            nen = r_text(f, enc)
            r_vec(f, 4)
            r_vec(f, 3)
            r_f32(f)
            r_vec(f, 3)
            r_u8(f)
            r_vec(f, 4)
            r_f32(f)
            r_index(f, tidx)
            r_index(f, tidx)
            r_u8(f)
            toon_flag = r_u8(f)
            if toon_flag == 0:
                r_index(f, tidx)
            else:
                r_u8(f)
            r_text(f, enc)
            icount = r_i32(f)
            mats.append((i, njp, nen, off, icount))
            off += icount
        nb = r_i32(f)
        bones = []
        for _ in range(nb):
            njp = r_text(f, enc)
            nen = r_text(f, enc)
            pos = r_vec(f, 3)
            parent = r_index(f, bidx)
            r_i32(f)
            flags = struct.unpack("<H", f.read(2))[0]
            if flags & 0x0001:
                r_index(f, bidx)
            else:
                r_vec(f, 3)
            if flags & (0x0100 | 0x0200):
                r_index(f, bidx)
                r_f32(f)
            if flags & 0x0400:
                r_vec(f, 3)
            if flags & 0x0800:
                r_vec(f, 3)
                r_vec(f, 3)
            if flags & 0x2000:
                r_i32(f)
            if flags & 0x0020:
                r_index(f, bidx)
                r_i32(f)
                r_f32(f)
                nlink = r_i32(f)
                for _k in range(nlink):
                    r_index(f, bidx)
                    if r_u8(f):
                        r_vec(f, 3)
                        r_vec(f, 3)
            bones.append((njp, nen, pos, parent, flags))
        return verts, indices, mats, bones, ver


def load_body1(path: Path):
    data = path.read_bytes()
    n_points, n_verts, n_tris, n_bones, max_infl, n_all_verts = struct.unpack_from("<6I", data, 0)
    o = 24
    pos = np.frombuffer(data, dtype="<f4", count=n_points * 3, offset=o).reshape(n_points, 3).copy()
    o += n_points * 12
    vt_point = np.frombuffer(data, dtype="<u4", count=n_verts, offset=o).copy()
    o += n_verts * 4
    uv = np.frombuffer(data, dtype="<f4", count=n_verts * 2, offset=o).reshape(n_verts, 2).copy()
    o += n_verts * 8
    tris = np.frombuffer(data, dtype="<u4", count=n_tris * 3, offset=o).reshape(n_tris, 3).copy()
    o += n_tris * 12
    bones = np.frombuffer(data, dtype="<u2", count=n_points * max_infl, offset=o).reshape(n_points, max_infl).copy()
    o += n_points * max_infl * 2
    wgts = np.frombuffer(data, dtype="<f4", count=n_points * max_infl, offset=o).reshape(n_points, max_infl).copy()
    o += n_points * max_infl * 4
    names, heads, parents = [], [], []
    for _ in range(n_bones):
        names.append(data[o : o + 64].split(b"\x00", 1)[0].decode("utf-8", "replace"))
        o += 64
        heads.append(struct.unpack_from("<3f", data, o))
        o += 12
        parents.append(struct.unpack_from("<i", data, o)[0])
        o += 4
    return {
        "n_points": n_points,
        "n_verts": n_verts,
        "n_tris": n_tris,
        "pos": pos,
        "vt_point": vt_point,
        "uv": uv,
        "tris": tris,
        "bones": bones,
        "wgts": wgts,
        "max_infl": max_infl,
        "names": names,
        "heads": np.array(heads, dtype=np.float32),
        "parents": parents,
        "name_to_i": {n: i for i, n in enumerate(names)},
    }


def find_bone(body, *cands):
    for c in cands:
        if c in body["name_to_i"]:
            return body["name_to_i"][c]
    return -1


def pmx_to_robin_bone_map(pmx_bones, body):
    """Map PMX bone index -> robin.pack bone index."""
    table = {
        "下半身": "Bip001 Pelvis",
        "腰": "Bip001 Pelvis",
        "上半身": "Bip001 Spine",
        "上半身2": "Bip001 Spine1",
        "上半身3": "Bip001 Spine2",
        "首": "Bip001 Neck",
        "頭": "Bip001 Head",
        "左肩": "Bip001 L Clavicle",
        "左肩P": "Bip001 L Clavicle",
        "左肩C": "Bip001 L Clavicle",
        "左腕": "Bip001 L UpperArm",
        "左腕捩": "Skn_L_UpArm_Twist02",
        "左腕捩1": "Skn_L_UpArm_Twist01",
        "左腕捩2": "Skn_L_UpArm_Twist02",
        "左腕捩3": "Skn_L_UpArm_Twist02",
        "左ひじ": "Bip001 L Forearm",
        "左手捩": "Skn_L_ForeArm_Twist02",
        "左手捩1": "Skn_L_ForeArm_Twist01",
        "左手捩2": "Skn_L_ForeArm_Twist02",
        "左手捩3": "Skn_L_ForeArm_Twist03",
        "左手首": "Bip001 L Hand",
        "右肩": "Bip001 R Clavicle",
        "右肩P": "Bip001 R Clavicle",
        "右肩C": "Bip001 R Clavicle",
        "右腕": "Bip001 R UpperArm",
        "右腕捩": "Skn_R_UpArm_Twist02",
        "右腕捩1": "Skn_R_UpArm_Twist01",
        "右腕捩2": "Skn_R_UpArm_Twist02",
        "右腕捩3": "Skn_R_UpArm_Twist02",
        "右ひじ": "Bip001 R Forearm",
        "右手捩": "Skn_R_ForeArm_Twist02",
        "右手捩1": "Skn_R_ForeArm_Twist01",
        "右手捩2": "Skn_R_ForeArm_Twist02",
        "右手捩3": "Skn_R_ForeArm_Twist03",
        "右手首": "Bip001 R Hand",
        "左足": "Bip001 L Thigh",
        "左足D": "Skn_L_Thigh_Twist",
        "左足D+": "Skn_L_Thigh_Twist02",
        "左ひざ": "Bip001 L Calf",
        "左ひざD": "Skn_L_Calf_Adv",
        "左ひざD+": "Skn_L_Calf_Adv",
        "左足首": "Bip001 L Foot",
        "左足首D": "Skn_L_Calf_Adv",
        "右足": "Bip001 R Thigh",
        "右足D": "Skn_R_Thigh_Twist",
        "右足D+": "Skn_R_Thigh_Twist02",
        "右ひざ": "Bip001 R Calf",
        "右ひざD": "Skn_R_Calf_Adv",
        "右ひざD+": "Skn_R_Calf_Adv",
        "右足首": "Bip001 R Foot",
        "右足首D": "Skn_R_Calf_Adv",
        "左胸D": "Skn_L_Chest",
        "右胸D": "Skn_R_Chest",
        "左胸変形": "Skn_L_Chest",
        "右胸変形": "Skn_R_Chest",
        "左胸1": "Skn_L_Chest_Cj_01",
        "左胸2": "Skn_L_Chest_Cj_02",
        "左胸3": "Skn_L_Chest_Cj_03",
        "右胸1": "Skn_R_Chest_Cj_01",
        "右胸2": "Skn_R_Chest_Cj_02",
        "右胸3": "Skn_R_Chest_Cj_03",
        "左腰": "Skn_L_Pelvis_01",
        "右腰": "Skn_R_Pelvis_01",
        "Pussy": "Bip001 Pelvis",
        "Anal": "Bip001 Pelvis",
        "duzi": "Bip001 Spine",
    }
    # fingers
    finger_map = [
        ("左親指０", "Bip001 L Finger0"),
        ("左親指１", "Bip001 L Finger01"),
        ("左親指２", "Bip001 L Finger02"),
        ("左人指１", "Bip001 L Finger1"),
        ("左人指２", "Bip001 L Finger11"),
        ("左人指３", "Bip001 L Finger12"),
        ("左中指１", "Bip001 L Finger2"),
        ("左中指２", "Bip001 L Finger21"),
        ("左中指３", "Bip001 L Finger22"),
        ("左薬指１", "Bip001 L Finger3"),
        ("左薬指２", "Bip001 L Finger31"),
        ("左薬指３", "Bip001 L Finger32"),
        ("左小指１", "Bip001 L Finger4"),
        ("左小指２", "Bip001 L Finger41"),
        ("左小指３", "Bip001 L Finger42"),
        ("右親指０", "Bip001 R Finger0"),
        ("右親指１", "Bip001 R Finger01"),
        ("右親指２", "Bip001 R Finger02"),
        ("右人指１", "Bip001 R Finger1"),
        ("右人指２", "Bip001 R Finger11"),
        ("右人指３", "Bip001 R Finger12"),
        ("右中指１", "Bip001 R Finger2"),
        ("右中指２", "Bip001 R Finger21"),
        ("右中指３", "Bip001 R Finger22"),
        ("右薬指１", "Bip001 R Finger3"),
        ("右薬指２", "Bip001 R Finger31"),
        ("右薬指３", "Bip001 R Finger32"),
        ("右小指１", "Bip001 R Finger4"),
        ("右小指２", "Bip001 R Finger41"),
        ("右小指３", "Bip001 R Finger42"),
    ]
    for a, b in finger_map:
        table[a] = b

    out = [-1] * len(pmx_bones)
    for i, (njp, nen, pos, parent, flags) in enumerate(pmx_bones):
        target = table.get(njp)
        if target:
            out[i] = find_bone(body, target)
        if out[i] < 0 and parent >= 0:
            # inherit mapped parent for helper bones
            pass
    # second pass: unmapped bones inherit nearest mapped ancestor
    for i, (njp, nen, pos, parent, flags) in enumerate(pmx_bones):
        if out[i] >= 0:
            continue
        p = parent
        seen = 0
        while p >= 0 and seen < 32:
            if out[p] >= 0:
                out[i] = out[p]
                break
            p = pmx_bones[p][3]
            seen += 1
        if out[i] < 0:
            out[i] = find_bone(body, "Bip001 Pelvis")
    return out


def connected_components(n_points, tris, vt_point):
    parent = np.arange(n_points, dtype=np.int32)

    def find(x):
        while parent[x] != x:
            parent[x] = parent[parent[x]]
            x = parent[x]
        return x

    for a, b, c in tris:
        pa, pb, pc = int(vt_point[a]), int(vt_point[b]), int(vt_point[c])
        ra, rb, rc = find(pa), find(pb), find(pc)
        if ra != rb:
            parent[rb] = ra
        ra, rc = find(pa), find(pc)
        if ra != rc:
            parent[rc] = ra
    roots = np.array([find(i) for i in range(n_points)], dtype=np.int32)
    return roots


def gl_sample(tex, u, v):
    h, w = tex.shape[:2]
    x = int(np.clip(u, 0, 0.999) * (w - 1))
    y = int(np.clip(1.0 - v, 0, 0.999) * (h - 1))
    return tex[y, x]


def is_porcelain(rgb):
    r, g, b = [int(x) for x in rgb]
    return r > 200 and g > 175 and b > 165 and abs(r - g) < 45 and (r - b) < 50


def point_porcelain_mask(body, tex):
    """True for Body_1 points whose every UV sample is porcelain skin."""
    acc = [[] for _ in range(body["n_points"])]
    for v in range(body["n_verts"]):
        acc[int(body["vt_point"][v])].append(body["uv"][v])
    mask = np.zeros(body["n_points"], dtype=np.uint8)
    for p, uvs in enumerate(acc):
        if not uvs:
            continue
        if all(is_porcelain(gl_sample(tex, float(uv[0]), float(uv[1]))) for uv in uvs):
            mask[p] = 1
    return mask


def classify_keep_points(body, tex):
    """Keep native neck + calves only. Graft supplies torso, arms, hands, thighs."""
    roots = connected_components(body["n_points"], body["tris"], body["vt_point"])
    porcelain = point_porcelain_mask(body, tex)
    comps = defaultdict(lambda: {"pts": [], "ymin": 1e9, "ymax": -1e9, "bones": defaultdict(int)})
    for p in range(body["n_points"]):
        r = int(roots[p])
        c = comps[r]
        c["pts"].append(p)
        y = float(body["pos"][p, 1])
        c["ymin"] = min(c["ymin"], y)
        c["ymax"] = max(c["ymax"], y)
        b = int(body["bones"][p, 0])
        c["bones"][b] += 1

    keep = np.zeros(body["n_points"], dtype=np.uint8)
    keep_roots = []
    hide_roots = []
    for r, c in comps.items():
        n = len(c["pts"])
        bone = max(c["bones"].items(), key=lambda kv: kv[1])[0]
        bname = body["names"][bone] if 0 <= bone < len(body["names"]) else ""
        y0, y1 = c["ymin"], c["ymax"]
        porc_pts = [p for p in c["pts"] if porcelain[p]]
        keep_it = False
        # Native calves stay so the v3.8.9 bare-foot ankle weld remains intact.
        if (("Calf" in bname) or ("Knee" in bname)) and y0 > 0.16 and y1 < 0.82 and len(porc_pts) >= max(8, n // 3):
            keep_it = True
        # Native neck / jaw underside, already porcelain on the clothed mesh.
        if bname in ("Bip001 Neck", "Bip001 Head") and y0 > 1.255 and len(porc_pts) >= 8:
            keep_it = True
        if any(k in bname for k in ("Sleeve", "Skirt", "Tape", "Foot", "Toe", "BowTie", "Hand", "Finger")):
            keep_it = False
        if y1 < 0.220:
            keep_it = False
        if keep_it:
            kept_here = porc_pts
            # Native calf shells reach the upper thigh. Keep only the lower leg so the
            # graft can weld at the knee without a second, wider thigh sticking out.
            if "Calf" in bname or "Knee" in bname:
                kept_here = [p for p in porc_pts if float(body["pos"][p, 1]) <= WELD_Y + 0.012]
            keep[kept_here] = 1
            keep_roots.append((r, n, bname, y0, y1, len(kept_here)))
        else:
            hide_roots.append((r, n, bname))
    print(f"keep components: {len(keep_roots)} hide: {len(hide_roots)} keep_pts={int(keep.sum())}")
    for item in keep_roots:
        print("  KEEP", item)
    return keep, roots


def extract_donor(verts, indices, mats):
    want = []
    for i, njp, nen, off, icount in mats:
        if njp in ("Arm", "Body") or i in (20, 21):
            want.append((off, icount, njp))
    used = set()
    tris = []
    for off, icount, njp in want:
        ids = indices[off : off + icount]
        for t in range(0, len(ids), 3):
            a, b, c = ids[t], ids[t + 1], ids[t + 2]
            tris.append((a, b, c))
            used.update((a, b, c))
        print(f"donor {njp}: tris={icount//3}")
    used = sorted(used)
    remap = {old: i for i, old in enumerate(used)}
    pos, nrm, bones, wgts = [], [], [], []
    for old in used:
        p, n, uv, b, w = verts[old]
        # MMD -> robin: Z flip
        pos.append([p[0], p[1], -p[2]])
        nrm.append([n[0], n[1], -n[2]])
        bones.append(b)
        wgts.append(w)
    new_tris = []
    for a, b, c in tris:
        # reverse winding after Z-flip
        new_tris.append((remap[a], remap[c], remap[b]))
    return np.array(pos, np.float32), np.array(nrm, np.float32), bones, wgts, np.array(new_tris, np.int32)


def pmx_bone_head(pmx_bones, name):
    for njp, nen, pos, parent, flags in pmx_bones:
        if njp == name:
            return np.array([pos[0], pos[1], -pos[2]], dtype=np.float32)
    raise SystemExit(f"missing PMX bone {name}")


def align_donor_to_robin(pos, nrm, pmx_bones, body):
    """Uniform scale + translate. Bone-local retarget shears A-pose limbs and crushes Z."""
    # This 1.51 rig puts 下半身 at the waist, not the pelvis, so neck-to-ankle
    # is the stable similarity span. Translate by the neck so the head weld lands.
    pmx_neck = pmx_bone_head(pmx_bones, "首")
    pmx_foot = pmx_bone_head(pmx_bones, "左足首")
    robin_neck = body["heads"][find_bone(body, "Bip001 Neck")]
    robin_foot = body["heads"][find_bone(body, "Bip001 L Foot")]
    robin_pelvis = body["heads"][find_bone(body, "Bip001 Pelvis")]
    scale = float((robin_neck[1] - robin_foot[1]) / max(1e-4, (pmx_neck[1] - pmx_foot[1])))
    out = (pos - pmx_neck) * scale + robin_neck
    # Seat the graft neck on Robin's native neck ring so the jaw weld is coplanar.
    neck = out[(out[:, 1] > robin_neck[1] - 0.03) & (out[:, 1] < robin_neck[1] + 0.02) & (np.abs(out[:, 0]) < 0.12)]
    zshift = 0.0
    if len(neck):
        delta = np.array([0.0, 0.0, -0.019 - float(np.median(neck[:, 2]))], dtype=np.float32)
        out += delta
        zshift = float(delta[2])
        print(f"align scale={scale:.5f} neck_z_shift={zshift:.4f} neck_z={float(np.median(neck[:, 2])):.4f}")
    else:
        print(f"align scale={scale:.5f}")
    print("aligned bounds", out.min(0), out.max(0))
    print("aligned neck/ankle y", float(out[:, 1].max()), float(out[:, 1].min()))
    return out, nrm, scale, zshift


def rebuild_normals(pos, tris):
    """Area-weighted normals from reversed MMD winding. Do not centroid-flip limbs."""
    nrm = np.zeros_like(pos)
    for a, b, c in tris:
        pa, pb, pc = pos[a], pos[b], pos[c]
        fn = np.cross(pb - pa, pc - pa)
        nrm[a] += fn
        nrm[b] += fn
        nrm[c] += fn
    lens = np.linalg.norm(nrm, axis=1, keepdims=True)
    lens[lens < 1e-8] = 1.0
    nrm = nrm / lens
    chest = (pos[:, 1] > 1.12) & (pos[:, 1] < 1.22) & (np.abs(pos[:, 0]) < 0.08) & (pos[:, 2] > 0.04)
    if chest.any():
        mean_nz = float(nrm[chest, 2].mean())
        print(f"chest front mean nz={mean_nz:.3f} n={int(chest.sum())}")
        if mean_nz < 0.0:
            nrm *= -1.0
            tris[:] = tris[:, [0, 2, 1]]
            print("flipped winding/normals so chest faces +Z")
    return nrm


def _norm(v):
    n = float(np.linalg.norm(v))
    return v / n if n > 1e-8 else np.array([0.0, 1.0, 0.0], np.float32)


def _rot_a_to_b(a, b):
    a = _norm(np.asarray(a, np.float32))
    b = _norm(np.asarray(b, np.float32))
    v = np.cross(a, b)
    c = float(np.dot(a, b))
    if c > 0.9999:
        return np.eye(3, dtype=np.float32)
    if c < -0.9999:
        axis = np.cross(a, np.array([1.0, 0.0, 0.0], np.float32))
        if float(np.linalg.norm(axis)) < 1e-4:
            axis = np.cross(a, np.array([0.0, 1.0, 0.0], np.float32))
        axis = _norm(axis)
        x, y, z = [float(v) for v in axis]
        return np.array([
            [-1 + 2 * x * x, 2 * x * y, 2 * x * z],
            [2 * x * y, -1 + 2 * y * y, 2 * y * z],
            [2 * x * z, 2 * y * z, -1 + 2 * z * z],
        ], np.float32)
    s = float(np.linalg.norm(v))
    vx = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]], np.float32)
    return np.eye(3, dtype=np.float32) + vx + vx @ vx * ((1.0 - c) / max(s * s, 1e-8))


def retarget_arms_to_robin(pos, nrm, bones, wgts, pmx_bones, bone_map, body, scale, pmx_neck, robin_neck, zshift):
    """Place 1.51 arm and finger chains onto robin.pack rest bones.

    Similarity alignment keeps the torso, but the 1.51 hand rest pose sits about
    8 cm off Robin's wrist and the fingers point along a different axis. Skinning
    that mismatch through Robin's idle pose is what stretches the hands into claws.
    """
    n_pmx = len(pmx_bones)
    pmx_head = np.zeros((n_pmx, 3), np.float32)
    for i, (_n, _e, p, _par, _f) in enumerate(pmx_bones):
        raw = np.array([p[0], p[1], -p[2]], np.float32)
        pmx_head[i] = (raw - pmx_neck) * scale + robin_neck
        pmx_head[i, 2] += zshift

    children = [[] for _ in range(n_pmx)]
    for i, (_n, _e, _p, parent, _f) in enumerate(pmx_bones):
        if parent >= 0:
            children[parent].append(i)

    def pmx_dir(i):
        if children[i]:
            # Prefer the child that continues the limb.
            best = children[i][0]
            best_d = -1.0
            for c in children[i]:
                d = float(np.linalg.norm(pmx_head[c] - pmx_head[i]))
                if d > best_d:
                    best_d = d
                    best = c
            return pmx_head[best] - pmx_head[i]
        parent = pmx_bones[i][3]
        if parent >= 0:
            return pmx_head[i] - pmx_head[parent]
        return np.array([1.0, 0.0, 0.0], np.float32)

    robin_head = body["heads"]
    robin_child = {}
    for i, parent in enumerate(body["parents"]):
        robin_child.setdefault(parent, []).append(i)

    def robin_dir(rb):
        kids = robin_child.get(rb, [])
        if kids:
            best = kids[0]
            best_d = -1.0
            for c in kids:
                d = float(np.linalg.norm(robin_head[c] - robin_head[rb]))
                if d > best_d:
                    best_d = d
                    best = c
            return robin_head[best] - robin_head[rb]
        parent = body["parents"][rb]
        if parent >= 0:
            return robin_head[rb] - robin_head[parent]
        return np.array([1.0, 0.0, 0.0], np.float32)

    arm_keys = ("肩", "腕", "ひじ", "手", "指")
    arm_pmx = set()
    for i, (njp, _e, _p, _par, _f) in enumerate(pmx_bones):
        if any(k in njp for k in arm_keys):
            arm_pmx.add(i)

    R = [np.eye(3, dtype=np.float32) for _ in range(n_pmx)]
    for i in arm_pmx:
        rb = int(bone_map[i])
        if rb < 0:
            continue
        R[i] = _rot_a_to_b(pmx_dir(i), robin_dir(rb))

    out = pos.copy()
    out_n = nrm.copy()
    moved = 0
    for vi in range(len(pos)):
        acc = np.zeros(3, np.float32)
        acc_n = np.zeros(3, np.float32)
        wsum = 0.0
        arm_w = 0.0
        for k in range(4):
            w = float(wgts[vi][k])
            pb = int(bones[vi][k])
            if w <= 1e-5 or pb < 0 or pb >= n_pmx:
                continue
            if pb in arm_pmx:
                arm_w += w
            rb = int(bone_map[pb])
            if rb < 0:
                rb = 0
            local = pos[vi] - pmx_head[pb]
            acc += w * (robin_head[rb] + R[pb] @ local)
            acc_n += w * (R[pb] @ nrm[vi])
            wsum += w
        if arm_w < 0.35 or wsum < 1e-5:
            continue
        target = acc / wsum
        # Blend from the shoulder so the torso weld stays put.
        t = min(1.0, max(0.0, (arm_w - 0.35) / 0.45))
        # Stronger snap once the vertex is out on the forearm / hand.
        if abs(float(pos[vi, 0])) > 0.28:
            t = 1.0
        out[vi] = pos[vi] * (1.0 - t) + target * t
        nn = acc_n / wsum
        out_n[vi] = nrm[vi] * (1.0 - t) + nn * t
        moved += 1
    print(f"retargeted arm/hand verts={moved}")
    # Report left hand bbox after retarget.
    hand = out[(out[:, 0] > 0.30) & (out[:, 1] < 1.05) & (out[:, 1] > 0.75)]
    if len(hand):
        print("left hand bbox", hand.min(0), hand.max(0))
    return out, out_n


def fit_legs_to_native(pos, body, keep_pts):
    """Slide each graft thigh onto the native leg axis and match the knee radius."""
    out = pos.copy()
    for sign in (1.0, -1.0):
        native = [p for p in range(body["n_points"]) if keep_pts[p] and body["pos"][p, 0] * sign > 0.02]
        if len(native) < 8:
            continue
        # Native knee ring just under the weld.
        ring = [p for p in native if abs(float(body["pos"][p, 1]) - WELD_Y) < 0.03]
        if len(ring) < 6:
            ring = native
        nc = body["pos"][ring].mean(0)
        nr = float(np.mean(np.linalg.norm(body["pos"][ring][:, [0, 2]] - nc[[0, 2]], axis=1)))
        src = pos.copy()
        for i, p in enumerate(src):
            if p[0] * sign <= 0.025 or p[1] > 0.90 or p[1] < WELD_Y - 0.03:
                continue
            t = (0.90 - float(p[1])) / max(1e-4, 0.90 - WELD_Y)
            t = max(0.0, min(1.0, t))
            t = t * t * (3.0 - 2.0 * t)
            band = src[(np.abs(src[:, 1] - p[1]) < 0.02) & (src[:, 0] * sign > 0.025) & (np.abs(src[:, 0]) < 0.20)]
            if len(band) < 4:
                continue
            gc = band.mean(0)
            gr = float(np.mean(np.linalg.norm(band[:, [0, 2]] - gc[[0, 2]], axis=1)))
            radial = 1.0
            if gr > 1e-4:
                radial = 1.0 + t * ((nr / gr) - 1.0)
            local = p.copy()
            local[0] = nc[0] + (gc[0] - nc[0]) * (1.0 - t) + (p[0] - gc[0]) * radial
            local[2] = nc[2] + (gc[2] - nc[2]) * (1.0 - t) + (p[2] - gc[2]) * radial
            out[i] = local
        print(f"fit leg sign={sign:.0f} native_knee_r={nr:.3f} center=({nc[0]:.3f},{nc[2]:.3f})")
    return out


def cut_graft(pos, nrm, bones, wgts, tris, body):
    """Keep torso/arms/hands/thighs/upper calves; drop the donor head and lower legs."""
    neck_y = float(body["heads"][find_bone(body, "Bip001 Neck")][1])
    keep_v = np.ones(len(pos), dtype=bool)
    for i, p in enumerate(pos):
        # Donor head stays off; native robin.pack head/face/hair remain.
        # Keep a full neck stump so the weld ring is the jaw line, not a pinched hole.
        if p[1] > 1.298 and abs(p[0]) < 0.120:
            keep_v[i] = False
        # Lower calves/feet stay native so the v3.8.9 ankle bridge is untouched.
        # Keep the graft down through the knee weld ring.
        if p[1] < (WELD_Y - 0.018) and abs(p[0]) < 0.22:
            keep_v[i] = False
    new_tris = []
    for a, b, c in tris:
        if keep_v[a] and keep_v[b] and keep_v[c]:
            new_tris.append((a, b, c))
    used = sorted({i for t in new_tris for i in t})
    remap = {old: i for i, old in enumerate(used)}
    pos2 = pos[used]
    nrm2 = nrm[used]
    bones2 = [bones[i] for i in used]
    wgts2 = [wgts[i] for i in used]
    tris2 = np.array([(remap[a], remap[b], remap[c]) for a, b, c in new_tris], np.int32)
    print(f"cut graft verts {len(pos)} -> {len(pos2)} tris {len(tris)} -> {len(tris2)}")
    print("cut bounds", pos2.min(0), pos2.max(0))
    return pos2, nrm2, bones2, wgts2, tris2


def fill_accessory_holes(pos, nrm, bones, wgts, tris):
    """Cap Body/Arm holes left by omitted accessory materials. Keep neck and calf weld rings."""
    edge_count = defaultdict(int)
    adj = defaultdict(list)
    for a, b, c in tris:
        for u, v in ((int(a), int(b)), (int(b), int(c)), (int(c), int(a))):
            e = (u, v) if u < v else (v, u)
            edge_count[e] += 1
    for (u, v), n in edge_count.items():
        if n == 1:
            adj[u].append(v)
            adj[v].append(u)
    seen = set()
    loops = []
    for start in list(adj):
        if start in seen:
            continue
        q = deque([start])
        seen.add(start)
        loop = [start]
        while q:
            i = q.popleft()
            for j in adj[i]:
                if j not in seen:
                    seen.add(j)
                    q.append(j)
                    loop.append(j)
        loops.append(loop)

    pos_l = [p.copy() for p in pos]
    nrm_l = [n.copy() for n in nrm]
    bones_l = [list(b) for b in bones]
    wgts_l = [list(w) for w in wgts]
    tris_l = [tuple(map(int, t)) for t in tris]
    filled = 0
    for loop in loops:
        pts = pos[loop]
        y0, y1 = float(pts[:, 1].min()), float(pts[:, 1].max())
        xspan = float(pts[:, 0].max() - pts[:, 0].min())
        # Keep the two calf weld rings and the neck weld ring open.
        if y1 < (WELD_Y + 0.02) and xspan > 0.025:
            continue
        if y0 > 1.26 and xspan > 0.04:
            continue
        if len(loop) < 3:
            continue
        cpos = np.mean(pos[loop], axis=0)
        # Sort around the hole centroid; accessory holes are small and nearly planar.
        ordered = sorted(
            loop,
            key=lambda i: math.atan2(float(pos[i, 2] - cpos[2]), float(pos[i, 0] - cpos[0] + 1e-6 * (pos[i, 1] - cpos[1]))),
        )
        if len(ordered) < 3:
            continue
        cpos = np.mean(pos[ordered], axis=0)
        cnrm = np.mean(nrm[ordered], axis=0)
        nl = float(np.linalg.norm(cnrm))
        cnrm = cnrm / nl if nl > 1e-6 else np.array([0.0, 1.0, 0.0], np.float32)
        # Majority bone from the ring.
        acc = defaultdict(float)
        for i in ordered:
            for k in range(4):
                acc[int(bones[i][k])] += float(wgts[i][k])
        items = sorted(acc.items(), key=lambda kv: -kv[1])[:4]
        s = sum(w for _, w in items) or 1.0
        cb = [0, 0, 0, 0]
        cw = [0.0, 0.0, 0.0, 0.0]
        for k, (b, w) in enumerate(items):
            cb[k] = b
            cw[k] = w / s
        ci = len(pos_l)
        pos_l.append(cpos.astype(np.float32))
        nrm_l.append(cnrm.astype(np.float32))
        bones_l.append(cb)
        wgts_l.append(cw)
        for i in range(len(ordered)):
            a = ordered[i]
            b = ordered[(i + 1) % len(ordered)]
            # Outward: match neighboring ring normal.
            tris_l.append((a, b, ci))
        filled += 1
    print(f"filled accessory holes={filled} loops={len(loops)}")
    return (
        np.array(pos_l, np.float32),
        np.array(nrm_l, np.float32),
        bones_l,
        wgts_l,
        np.array(tris_l, np.int32),
    )


def assign_uvs(pos, tex):
    uv = np.zeros((len(pos), 2), np.float32)
    h, w = tex.shape[:2]
    bad = 0
    for i, p in enumerate(pos):
        x, y, z = [float(v) for v in p]
        # One shared porcelain island for the whole graft. Region-split islands
        # made seam triangles interpolate across clothing texels and paint blue bands.
        base = SKIN_MATCH
        uv[i] = (base[0] + 0.008 * math.sin(5.0 * y + 2.0 * x), base[1] + 0.008 * math.cos(4.0 * z + y))
        rgb = gl_sample(tex, float(uv[i, 0]), float(uv[i, 1]))
        if not is_porcelain(rgb):
            uv[i] = base
            rgb = gl_sample(tex, float(uv[i, 0]), float(uv[i, 1]))
            if not is_porcelain(rgb):
                bad += 1
    print(f"UV island containment: non-porcelain verts={bad}/{len(pos)}")
    return uv, bad


def boundary_loops(pos, tris, pred):
    """Return vertex indices on the open boundary that satisfy pred(pos)."""
    edge_count = defaultdict(int)
    for a, b, c in tris:
        for u, v in ((a, b), (b, c), (c, a)):
            e = (u, v) if u < v else (v, u)
            edge_count[e] += 1
    border = set()
    for (u, v), n in edge_count.items():
        if n == 1:
            border.add(u)
            border.add(v)
    return [i for i in sorted(border) if pred(pos[i])]


def nearest_native(p, native_pts, native_ids):
    d = native_pts - p
    dist = np.einsum("ij,ij->i", d, d)
    k = int(np.argmin(dist))
    return int(native_ids[k]), float(math.sqrt(dist[k]))


def snap_seams(pos, nrm, uv, tris, body, keep_pts, tex):
    """Snap neck / thigh-calf rings onto native skin and record runtime weld pairs."""
    keep_ids = np.where(keep_pts)[0]
    native_pts = body["pos"][keep_ids]
    # native vertex index (Body_1 local vert) for each keep point: pick first vert
    pt_to_vt = {}
    for v, p in enumerate(body["vt_point"]):
        if keep_pts[p] and int(p) not in pt_to_vt:
            pt_to_vt[int(p)] = v

    neck_ids = boundary_loops(pos, tris, lambda p: p[1] > 1.25 and abs(p[0]) < 0.13)
    calf_ids = boundary_loops(pos, tris, lambda p: (WELD_Y - 0.03) <= p[1] <= (WELD_Y + 0.03) and abs(p[0]) > 0.03)
    print(f"seam candidates neck={len(neck_ids)} calf={len(calf_ids)}")

    seams = []  # (graft_idx, robin_vt)

    def ring_targets(pred):
        ids = [int(p) for p in keep_ids if pred(body["pos"][p])]
        return ids

    # Prefer the actual kept/unkept edge so the weld follows the native cut.
    edge_count = defaultdict(int)
    for a, b, c in body["tris"]:
        pa, pb, pc = int(body["vt_point"][a]), int(body["vt_point"][b]), int(body["vt_point"][c])
        for u, v in ((pa, pb), (pb, pc), (pc, pa)):
            if keep_pts[u] != keep_pts[v]:
                edge_count[u if keep_pts[u] else v] += 1
    knee_edge = [p for p in edge_count if keep_pts[p] and body["pos"][p, 1] < 0.70]

    def snap_ring(graft_ids, native_ids, uv_fallback, max_dist):
        """Match a graft boundary to a native ring by angle so the weld cannot collapse."""
        if not graft_ids or not native_ids:
            return 0
        npos = body["pos"][native_ids]
        gc = pos[graft_ids].mean(axis=0)
        nc = npos.mean(axis=0)
        snapped = 0
        for gi in graft_ids:
            gang = math.atan2(float(pos[gi, 2] - gc[2]), float(pos[gi, 0] - gc[0]))
            best = None
            best_d = 1e9
            for k, nid in enumerate(native_ids):
                nang = math.atan2(float(npos[k, 2] - nc[2]), float(npos[k, 0] - nc[0]))
                dang = abs((gang - nang + math.pi) % (2.0 * math.pi) - math.pi)
                dist = float(np.linalg.norm(body["pos"][nid] - pos[gi]))
                score = dang * 0.08 + dist
                if score < best_d:
                    best_d = score
                    best = (nid, dist)
            if best is None or best[1] > max_dist:
                continue
            nid = best[0]
            vt = pt_to_vt.get(int(nid))
            if vt is None:
                continue
            pos[gi] = body["pos"][nid]
            uv[gi] = uv_fallback
            seams.append((gi, vt))
            snapped += 1
        return snapped

    neck_native = ring_targets(lambda p: p[1] > 1.275 and abs(p[0]) < 0.12)
    calf_l = [p for p in knee_edge if body["pos"][p, 0] > 0.03] or ring_targets(lambda p: (WELD_Y - 0.025) <= p[1] <= (WELD_Y + 0.020) and p[0] > 0.03)
    calf_r = [p for p in knee_edge if body["pos"][p, 0] < -0.03] or ring_targets(lambda p: (WELD_Y - 0.025) <= p[1] <= (WELD_Y + 0.020) and p[0] < -0.03)
    print(f"native knee edge L={len(calf_l)} R={len(calf_r)}")
    n_neck = snap_ring(neck_ids, neck_native, SKIN_TORSO, 0.090)
    n_calf = snap_ring([i for i in calf_ids if pos[i, 0] > 0.0], calf_l, SKIN_TORSO, 0.090)
    n_calf += snap_ring([i for i in calf_ids if pos[i, 0] < 0.0], calf_r, SKIN_TORSO, 0.090)
    print(f"snapped seams={len(seams)} neck={n_neck}/{len(neck_ids)} calf={n_calf}/{len(calf_ids)} native_neck={len(neck_native)}")

    # pull a few rings of neighbors toward the seam so the join cannot scoop
    adj = [[] for _ in range(len(pos))]
    for a, b, c in tris:
        adj[a].extend((b, c))
        adj[b].extend((a, c))
        adj[c].extend((a, b))
    seam_set = {g for g, _ in seams}
    dist = [-1] * len(pos)
    q = deque()
    for g in seam_set:
        dist[g] = 0
        q.append(g)
    while q:
        i = q.popleft()
        if dist[i] >= 8:
            continue
        for j in adj[i]:
            if dist[j] < 0:
                dist[j] = dist[i] + 1
                q.append(j)
    # Laplacian smooth rings 1..7 so the knee join cannot shelf or zigzag.
    for ring in range(1, 8):
        nxt = pos.copy()
        for i in range(len(pos)):
            if dist[i] != ring or not adj[i]:
                continue
            avg = np.mean(pos[adj[i]], axis=0)
            t = 0.42 * (1.0 - (ring - 1) / 7.0)
            nxt[i] = pos[i] * (1.0 - t) + avg * t
        pos = nxt
    return pos, uv, seams


def match_seam_weights(pos, bones, wgts, seams, body):
    """Give knee-seam neighborhoods the native calf weights so idle flexion cannot open a ridge."""
    seam = {g for g, _ in seams if pos[g, 1] < 0.80}
    if not seam:
        return bones, wgts
    # native point weights
    for gi, rv in seams:
        if gi not in seam:
            continue
        p = int(body["vt_point"][rv])
        bones[gi] = body["bones"][p, :4]
        ww = body["wgts"][p, :4].astype(np.float32)
        s = float(ww.sum()) or 1.0
        wgts[gi] = ww / s
    return bones, wgts


def remap_weights(bones, wgts, bone_map, body):
    out_b = np.zeros((len(bones), 4), np.int16)
    out_w = np.zeros((len(bones), 4), np.float32)
    for i in range(len(bones)):
        acc = defaultdict(float)
        for k in range(4):
            w = float(wgts[i][k])
            pb = int(bones[i][k])
            if w <= 1e-6 or pb < 0:
                continue
            acc[int(bone_map[pb])] += w
        items = sorted(acc.items(), key=lambda kv: -kv[1])[:4]
        s = sum(w for _, w in items) or 1.0
        for k, (b, w) in enumerate(items):
            out_b[i, k] = b
            out_w[i, k] = w / s
        if out_w[i].sum() < 1e-5:
            out_b[i, 0] = find_bone(body, "Bip001 Pelvis")
            out_w[i, 0] = 1.0
    return out_b, out_w


def smooth_joint_weights(pos, bones, wgts, body):
    """Widen elbow / knee / shoulder / hip influence so animation cannot pinch."""
    joints = [
        ("Bip001 L Forearm", "Bip001 L UpperArm", 0.055),
        ("Bip001 R Forearm", "Bip001 R UpperArm", 0.055),
        ("Bip001 L Calf", "Bip001 L Thigh", 0.060),
        ("Bip001 R Calf", "Bip001 R Thigh", 0.060),
        ("Bip001 L UpperArm", "Bip001 L Clavicle", 0.050),
        ("Bip001 R UpperArm", "Bip001 R Clavicle", 0.050),
        ("Bip001 L Thigh", "Bip001 Pelvis", 0.055),
        ("Bip001 R Thigh", "Bip001 Pelvis", 0.055),
        ("Bip001 Neck", "Bip001 Spine2", 0.040),
        ("Bip001 L Hand", "Bip001 L Forearm", 0.040),
        ("Bip001 R Hand", "Bip001 R Forearm", 0.040),
    ]
    heads = body["heads"]
    name_to_i = body["name_to_i"]
    for child, parent, radius in joints:
        if child not in name_to_i or parent not in name_to_i:
            continue
        c = heads[name_to_i[child]]
        p = heads[name_to_i[parent]]
        cb, pb = name_to_i[child], name_to_i[parent]
        for i in range(len(pos)):
            d = float(np.linalg.norm(pos[i] - c))
            if d > radius * 2.2:
                continue
            t = max(0.0, min(1.0, (d - radius * 0.35) / (radius * 1.85)))
            # blend a little parent weight into the child neighborhood
            mix = 0.35 * (1.0 - t)
            # find slots
            slots = {int(bones[i, k]): k for k in range(4)}
            if cb not in slots and pb not in slots:
                continue
            # convert to dict
            acc = {int(bones[i, k]): float(wgts[i, k]) for k in range(4) if wgts[i, k] > 0}
            acc[cb] = acc.get(cb, 0.0) * (1.0 - mix) + mix * 0.55
            acc[pb] = acc.get(pb, 0.0) * (1.0 - mix) + mix * 0.45
            items = sorted(acc.items(), key=lambda kv: -kv[1])[:4]
            s = sum(w for _, w in items) or 1.0
            bones[i] = 0
            wgts[i] = 0
            for k, (b, w) in enumerate(items):
                bones[i, k] = b
                wgts[i, k] = w / s
    return bones, wgts


def fmt_list(vals, per, cast=str):
    lines = []
    for i in range(0, len(vals), per):
        chunk = ",".join(cast(v) for v in vals[i : i + per])
        lines.append("    " + chunk + ",")
    if lines:
        lines[-1] = lines[-1].rstrip(",")
    return "\n".join(lines)


def write_header(path, pos, nrm, uv, bones, wgts, tris, seams, keep_pts, body):
    nverts = len(pos)
    nidx = tris.size
    nseam = len(seams)
    # keep Body_1 vertex ids
    keep_vt = []
    seen = set()
    for v, p in enumerate(body["vt_point"]):
        if keep_pts[p] and v not in seen:
            keep_vt.append(v)
            seen.add(v)
    # Full-body coordinates exceed int16 at 1e-5 m, so store int32.
    pos_q = np.clip(np.round(pos * 1e5), -2000000000, 2000000000).astype(np.int32)
    nrm_q = np.clip(np.round(nrm * 127.0), -127, 127).astype(np.int8)
    uv_q = np.clip(np.round(uv * 65535.0), 0, 65535).astype(np.uint16)
    w_q = np.clip(np.round(wgts * 255.0), 0, 255).astype(np.uint8)
    idx = tris.reshape(-1).astype(np.uint32)
    seam_g = [g for g, _ in seams]
    seam_r = [r for _, r in seams]
    text = []
    text.append("/* Auto-generated 1.51 bare-body graft welded onto robin.pack native skin. */")
    text.append("#ifndef ROBIN_BARE_BODY_DATA_H")
    text.append("#define ROBIN_BARE_BODY_DATA_H")
    text.append("#include <stdint.h>")
    text.append(f"#define ROBIN_BB_NVERTS {nverts}u")
    text.append(f"#define ROBIN_BB_NINDICES {nidx}u")
    text.append(f"#define ROBIN_BB_NSEAM {nseam}u")
    text.append(f"#define ROBIN_BB_NKEEP {len(keep_vt)}u")
    text.append("static const uint16_t ROBIN_BB_SEAM_BB_IDX[] = {")
    text.append(fmt_list(seam_g, 16) if seam_g else "    0")
    text.append("};")
    text.append("static const uint16_t ROBIN_BB_SEAM_ROBIN_VT[] = {")
    text.append(fmt_list(seam_r, 16) if seam_r else "    0")
    text.append("};")
    text.append("static const uint16_t ROBIN_BB_KEEP_VT[] = {")
    text.append(fmt_list(keep_vt, 16) if keep_vt else "    0")
    text.append("};")
    text.append("static const int32_t ROBIN_BB_POS[] = {")
    text.append(fmt_list(pos_q.reshape(-1).tolist(), 18))
    text.append("};")
    text.append("static const int8_t ROBIN_BB_NRM[] = {")
    text.append(fmt_list(nrm_q.reshape(-1).tolist(), 18))
    text.append("};")
    text.append("static const uint16_t ROBIN_BB_UV[] = {")
    text.append(fmt_list(uv_q.reshape(-1).tolist(), 16))
    text.append("};")
    text.append("static const int16_t ROBIN_BB_BONE[] = {")
    text.append(fmt_list(bones.reshape(-1).tolist(), 16))
    text.append("};")
    text.append("static const uint8_t ROBIN_BB_WGT[] = {")
    text.append(fmt_list(w_q.reshape(-1).tolist(), 20))
    text.append("};")
    text.append("static const uint16_t ROBIN_BB_IDX[] = {")
    text.append(fmt_list(idx.tolist(), 16))
    text.append("};")
    text.append("#endif /* ROBIN_BARE_BODY_DATA_H */")
    path.write_text("\n".join(text) + "\n")
    print(f"wrote {path} verts={nverts} tris={nidx//3} seams={nseam} keep={len(keep_vt)} bytes={path.stat().st_size}")


def main():
    if not PMX_PATH.exists():
        raise SystemExit(f"missing {PMX_PATH}")
    if not BODY1_BIN.exists():
        raise SystemExit(f"missing {BODY1_BIN}")
    tex = np.array(Image.open(TEX_PATH).convert("RGB"))
    body = load_body1(BODY1_BIN)
    verts, indices, mats, pmx_bones, ver = load_pmx(PMX_PATH)
    print(f"PMX ver={ver} verts={len(verts)} bones={len(pmx_bones)}")
    keep_pts, roots = classify_keep_points(body, tex)
    bone_map = pmx_to_robin_bone_map(pmx_bones, body)
    pos, nrm, bones, wgts, tris = extract_donor(verts, indices, mats)
    # Weld UV-split PMX verts that share a rest position so the graft is watertight.
    key_to_i = {}
    remap = np.zeros(len(pos), dtype=np.int32)
    wpos, wnrm, wbones, wwgts = [], [], [], []
    for i in range(len(pos)):
        key = (round(float(pos[i, 0]), 5), round(float(pos[i, 1]), 5), round(float(pos[i, 2]), 5))
        if key not in key_to_i:
            key_to_i[key] = len(wpos)
            wpos.append(pos[i])
            wnrm.append(nrm[i])
            wbones.append(bones[i])
            wwgts.append(wgts[i])
        remap[i] = key_to_i[key]
    pos = np.array(wpos, np.float32)
    nrm = np.array(wnrm, np.float32)
    bones, wgts = wbones, wwgts
    tris = np.array([(int(remap[a]), int(remap[b]), int(remap[c])) for a, b, c in tris], np.int32)
    tris = np.array([t for t in tris if t[0] != t[1] and t[1] != t[2] and t[2] != t[0]], np.int32)
    print(f"welded donor verts -> {len(pos)} tris -> {len(tris)}")

    pos, nrm, scale, zshift = align_donor_to_robin(pos, nrm, pmx_bones, body)
    pmx_neck = pmx_bone_head(pmx_bones, "首")
    robin_neck = body["heads"][find_bone(body, "Bip001 Neck")]
    pos, nrm = retarget_arms_to_robin(pos, nrm, bones, wgts, pmx_bones, bone_map, body, scale, pmx_neck, robin_neck, zshift)
    pos = fit_legs_to_native(pos, body, keep_pts)
    nrm = rebuild_normals(pos, tris)
    pos, nrm, bones, wgts, tris = cut_graft(pos, nrm, bones, wgts, tris, body)
    pos, nrm, bones, wgts, tris = fill_accessory_holes(pos, nrm, bones, wgts, tris)
    nrm = rebuild_normals(pos, tris)
    uv, bad = assign_uvs(pos, tex)
    pos, uv, seams = snap_seams(pos, nrm, uv, tris, body, keep_pts, tex)
    nrm = rebuild_normals(pos, tris)
    rb, rw = remap_weights(bones, wgts, bone_map, body)
    rb, rw = smooth_joint_weights(pos, rb, rw, body)
    rb, rw = match_seam_weights(pos, rb, rw, seams, body)
    # re-check UVs after seam snap, including triangle centroids so interior
    # interpolation cannot leave the porcelain island.
    bad2 = 0
    for i in range(len(uv)):
        if not is_porcelain(gl_sample(tex, float(uv[i, 0]), float(uv[i, 1]))):
            bad2 += 1
    bad_tri = 0
    for a, b, c in tris:
        cu = float(uv[a, 0] + uv[b, 0] + uv[c, 0]) / 3.0
        cv = float(uv[a, 1] + uv[b, 1] + uv[c, 1]) / 3.0
        if not is_porcelain(gl_sample(tex, cu, cv)):
            bad_tri += 1
    print(f"post-seam non-porcelain UVs={bad2} tri-centroids={bad_tri}")
    write_header(OUT_HDR, pos, nrm, uv, rb, rw, tris, seams, keep_pts, body)


if __name__ == "__main__":
    main()
