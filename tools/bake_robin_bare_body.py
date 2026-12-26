#!/usr/bin/env python3
"""Bake Robin 1.51 [20] Arm + [21] Body onto robin.pack rest space.

The native pack stays the character: head, hair, face, clothes, and the
v3.8.9 bare feet. This script produces the bare-body graft, including the
1.51 legs down to the ankle loop the bare feet already weld to.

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
import os as _os
_ASSETS = Path(_os.environ.get("ROBIN_BAKE_ASSETS", str(ROOT / "assets")))
PMX_PATH = Path(_os.environ.get("ROBIN_BAKE_PMX", str(_ASSETS / "robin151.pmx")))
BODY1_BIN = Path(_os.environ.get("ROBIN_BAKE_BODY1", str(_ASSETS / "robin_body1.bin")))
TEX_PATH = Path(_os.environ.get("ROBIN_BAKE_TEX", str(_ASSETS / "Robin_Body_Map1_D.webp")))
OUT_HDR = ROOT / "engine/robin_core/robin_bare_body_data.h"

# Warm peach island shared by native calves and v3.8.9 bare feet.
# The cooler torso swatch (0.512, 0.548) is porcelain but reads purple-white on device.
SKIN_MATCH = (0.318, 0.728)
SKIN_TORSO = SKIN_MATCH
# Native calf ankle loops the v3.8.9 bare feet already stitch to.
# Left and right rings sit at different heights on robin.pack.
ANKLE_Y = {1: 0.2042, -1: 0.1746}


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


def apply_flatfoot_morph(path: Path, verts):
    """Apply PMX morph [209] [Flatfoot] so the 1.51 feet sit flat."""
    with path.open("rb") as f:
        magic = f.read(4)
        if magic != b"PMX ":
            raise SystemExit("not a PMX")
        r_f32(f)
        gcnt = r_u8(f)
        g = list(f.read(gcnt))
        enc, add_uv, vidx, tidx, midx, bidx, moidx, ridx = g[:8]
        for _ in range(4):
            r_text(f, enc)
        nv = r_i32(f)
        for _ in range(nv):
            f.read(12 + 12 + 8 + 16 * add_uv)
            wtype = r_u8(f)
            if wtype == 0:
                r_index(f, bidx)
            elif wtype == 1:
                r_index(f, bidx); r_index(f, bidx); r_f32(f)
            elif wtype in (2, 4):
                for _k in range(4):
                    r_index(f, bidx)
                f.read(16)
            elif wtype == 3:
                r_index(f, bidx); r_index(f, bidx); r_f32(f); f.read(36)
            else:
                raise SystemExit(f"bad weight type {wtype}")
            r_f32(f)
        ni = r_i32(f)
        f.read(ni * vidx)
        nt = r_i32(f)
        for _ in range(nt):
            r_text(f, enc)
        nm = r_i32(f)
        for _ in range(nm):
            r_text(f, enc); r_text(f, enc)
            f.read(16 + 12 + 4 + 12 + 1 + 16 + 4)
            r_index(f, tidx); r_index(f, tidx); r_u8(f)
            toon_flag = r_u8(f)
            if toon_flag == 0:
                r_index(f, tidx)
            else:
                r_u8(f)
            r_text(f, enc)
            r_i32(f)
        nb = r_i32(f)
        for _ in range(nb):
            r_text(f, enc); r_text(f, enc); f.read(12)
            r_index(f, bidx); r_i32(f)
            flags = struct.unpack("<H", f.read(2))[0]
            if flags & 0x0001:
                r_index(f, bidx)
            else:
                f.read(12)
            if flags & (0x0100 | 0x0200):
                r_index(f, bidx); r_f32(f)
            if flags & 0x0400:
                f.read(12)
            if flags & 0x0800:
                f.read(24)
            if flags & 0x2000:
                r_i32(f)
            if flags & 0x0020:
                r_index(f, bidx); r_i32(f); r_f32(f)
                nlink = r_i32(f)
                for _k in range(nlink):
                    r_index(f, bidx)
                    if r_u8(f):
                        f.read(24)
        nmorph = r_i32(f)
        morphs = []
        for _ in range(nmorph):
            name = r_text(f, enc)
            r_text(f, enc)
            r_u8(f)
            typ = r_u8(f)
            cnt = r_i32(f)
            data = []
            if typ == 0:
                for _k in range(cnt):
                    data.append((r_index(f, moidx), r_f32(f)))
            elif typ == 1:
                for _k in range(cnt):
                    vi = r_index(f, vidx, signed=False)
                    data.append((vi, r_vec(f, 3)))
            elif typ == 2:
                for _k in range(cnt):
                    r_index(f, bidx); f.read(28)
            elif typ in (3, 4, 5, 6, 7):
                for _k in range(cnt):
                    r_index(f, vidx, signed=False); f.read(16)
            elif typ == 8:
                for _k in range(cnt):
                    r_index(f, midx); r_u8(f)
                    f.read(16 + 12 + 4 + 12 + 16 + 4 + 16 + 16 + 16)
            else:
                raise SystemExit(f"bad morph type {typ}")
            morphs.append((name, typ, data))
    if len(morphs) <= 209:
        print("flatfoot morph missing")
        return verts
    name, typ, data = morphs[209]
    print(f"flatfoot morph 209 {name} type={typ} members={len(data)}")
    offsets = {}

    def absorb(mi, weight, depth=0):
        if depth > 4 or mi < 0 or mi >= len(morphs):
            return
        _n, t, payload = morphs[mi]
        if t == 0:
            for child, w in payload:
                absorb(child, weight * w, depth + 1)
        elif t == 1:
            for vi, off in payload:
                prev = offsets.get(vi, (0.0, 0.0, 0.0))
                offsets[vi] = (prev[0] + off[0] * weight, prev[1] + off[1] * weight, prev[2] + off[2] * weight)

    if typ == 0:
        for child, w in data:
            absorb(child, w)
    elif typ == 1:
        absorb(209, 1.0)
    out = []
    moved = 0
    for i, (pos, nrm, uv, bones, wgts) in enumerate(verts):
        if i in offsets:
            dx, dy, dz = offsets[i]
            pos = (pos[0] + dx, pos[1] + dy, pos[2] + dz)
            moved += 1
        out.append((pos, nrm, uv, bones, wgts))
    print(f"flatfoot vertex offsets applied={moved}")
    return out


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


def _dominant_bone_name(body, p):
    bone = int(body["bones"][p, 0])
    best = float(body["wgts"][p, 0])
    for k in range(1, body["max_infl"]):
        if float(body["wgts"][p, k]) > best:
            best = float(body["wgts"][p, k])
            bone = int(body["bones"][p, k])
    return body["names"][bone] if 0 <= bone < len(body["names"]) else ""


def neck_skin_mask(body, tex):
    """Neck skin is warmer than the torso porcelain gate.

    Side-neck samples sit at about (214, 175, 163). The porcelain test requires
    g>175 and b>165, so it drops those triangles and leaves the neck sides open.
    """
    acc = [[] for _ in range(body["n_points"])]
    for v in range(body["n_verts"]):
        acc[int(body["vt_point"][v])].append(body["uv"][v])
    mask = np.zeros(body["n_points"], dtype=np.uint8)
    for p, uvs in enumerate(acc):
        if not uvs:
            continue
        ok = True
        for uv in uvs:
            r, g, bc = [int(x) for x in gl_sample(tex, float(uv[0]), float(uv[1]))]
            if not (r > 185 and g > 150 and bc > 140 and r > g + 8 and r > bc and (r - bc) < 70):
                ok = False
                break
        mask[p] = 1 if ok else 0
    return mask


def native_neck_triangles(body, tex):
    """Native neck skin from the jaw down to the collar.

    The side neck is an open boundary on robin.pack, so the kept column is the
    front, back, and collar flare. Wide low flaps are the torn clavicle shelf
    and stay hidden. The graft welds to this open boundary.
    """
    skin = neck_skin_mask(body, tex)
    bones_ok = (
        "Bip001 Neck",
        "Bip001 Head",
        "Bip001 Spine2",
        "Bip001 L Clavicle",
        "Bip001 R Clavicle",
        "Skn_L_Clavicle_B",
        "Skn_R_Clavicle_B",
    )
    tris = []
    for a, b, c in body["tris"]:
        ids = [int(body["vt_point"][i]) for i in (a, b, c)]
        P = body["pos"][ids]
        # Stop above the collar flare. That flare sat on the trapezius as a
        # flat shelf and drew the stair-step notches at both sides of the neck.
        if float(P[:, 1].min()) < 1.300 or float(P[:, 1].max()) > 1.380:
            continue
        if float(np.abs(P[:, 0]).max()) > 0.046:
            continue
        rad = np.sqrt(P[:, 0] ** 2 + (P[:, 2] + 0.018) ** 2)
        if float(rad.max()) > 0.046:
            continue
        if not all(skin[p] for p in ids):
            continue
        if not all(_dominant_bone_name(body, p) in bones_ok for p in ids):
            continue
        edge = max(
            float(np.linalg.norm(P[0] - P[1])),
            float(np.linalg.norm(P[1] - P[2])),
            float(np.linalg.norm(P[2] - P[0])),
        )
        if edge > 0.028:
            continue
        tris.append(ids)
    print(f"native neck column tris={len(tris)}")
    return tris


def native_neck_triangle_points(body, tex):
    """Porcelain points of robin.pack's neck tube, from the jaw down to the collar rim."""
    pts = set()
    for ids in native_neck_triangles(body, tex):
        pts.update(ids)
    return pts


def native_neck_rim_points(body, tex):
    """Open lower boundary of the kept native neck, one point per angle bin.

    The jaw opening sits higher than 1.30 m. The collar ring is the lower
    border, and it is the cross-section the graft trapezius welds onto.
    """
    tris = native_neck_triangles(body, tex)
    weld = {}
    reps = []

    def wid(p):
        x, y, z = (float(body["pos"][p, 0]), float(body["pos"][p, 1]), float(body["pos"][p, 2]))
        key = (round(x, 5), round(y, 5), round(z, 5))
        if key not in weld:
            weld[key] = len(reps)
            reps.append(int(p))
        return weld[key]

    welded = []
    for ids in tris:
        w = [wid(p) for p in ids]
        if len(set(w)) == 3:
            welded.append(w)
    edges = defaultdict(int)
    for w in welded:
        for u, v in ((w[0], w[1]), (w[1], w[2]), (w[2], w[0])):
            edges[(u, v) if u < v else (v, u)] += 1
    border = set()
    for (u, v), n in edges.items():
        if n == 1:
            border.add(u)
            border.add(v)
    # The neck sides are open, so the weld target is the whole boundary below
    # the jaw, not a single low ring. Jaw-opening points stay above 1.318 m.
    rim = []
    seen = set()
    for w in border:
        p = reps[w]
        y = float(body["pos"][p, 1])
        if y > 1.345 or y < 1.300:
            continue
        # Jaw underside stays native. Welding the graft onto it covers the
        # neck tube and draws the front crease.
        if y > 1.334 and float(body["pos"][p, 2]) > 0.004:
            continue
        if p in seen:
            continue
        seen.add(p)
        rim.append(int(p))
    print(f"native neck boundary pts={len(rim)}")
    return rim


def classify_keep_points(body, tex):
    """Keep the native jaw and the native neck tube down to the collar rim."""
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
        # Native neck / jaw underside, already porcelain on the clothed mesh.
        # Calves are no longer kept: bare legs use the continuous 1.51 shell
        # welded to the same ankle loop as the bare feet.
        if bname in ("Bip001 Neck", "Bip001 Head") and y0 > 1.255 and len(porc_pts) >= 8:
            keep_it = True
        if any(k in bname for k in ("Sleeve", "Skirt", "Tape", "Foot", "Toe", "BowTie", "Hand", "Finger")):
            keep_it = False
        if y1 < 0.220:
            keep_it = False
        if keep_it:
            kept_here = porc_pts
            keep[kept_here] = 1
            keep_roots.append((r, n, bname, y0, y1, len(kept_here)))
        else:
            hide_roots.append((r, n, bname))
    # The jaw components stop above the collar. Keep the native neck tube so the
    # visible neck is robin.pack porcelain, not the pinched graft cylinder.
    neck_pts = native_neck_triangle_points(body, tex)
    for p in neck_pts:
        keep[p] = 1
    print(
        f"keep components: {len(keep_roots)} hide: {len(hide_roots)} "
        f"keep_pts={int(keep.sum())} neck_tube={len(neck_pts)} rim={len(native_neck_rim_points(body, tex))}"
    )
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
    # One rigid swing per arm. Blending a different bone rotation onto each
    # vertex folds the deltoid ring into the dark cavity seen in idle.
    name_to_pmx = {njp: i for i, (njp, _e, _p, _par, _f) in enumerate(pmx_bones)}
    sides = (
        (1.0, "左腕", "左ひじ", "左手首", "Bip001 L UpperArm", "Bip001 L Forearm", "Bip001 L Hand"),
        (-1.0, "右腕", "右ひじ", "右手首", "Bip001 R UpperArm", "Bip001 R Forearm", "Bip001 R Hand"),
    )
    moved = 0
    for sign, sh_n, el_n, wr_n, rsh, rel, rwr in sides:
        shoulder = pmx_head[name_to_pmx[sh_n]].copy()
        elbow = pmx_head[name_to_pmx[el_n]].copy()
        wrist = pmx_head[name_to_pmx[wr_n]].copy()
        r_shoulder = robin_head[find_bone(body, rsh)].copy()
        r_elbow = robin_head[find_bone(body, rel)].copy()
        r_wrist = robin_head[find_bone(body, rwr)].copy()
        R1 = _rot_a_to_b(elbow - shoulder, r_elbow - r_shoulder)
        elbow2 = shoulder + R1 @ (elbow - shoulder)
        wrist2 = shoulder + R1 @ (wrist - shoulder)
        R2 = _rot_a_to_b(wrist2 - elbow2, r_wrist - r_elbow)
        wrist3 = elbow2 + R2 @ (wrist2 - elbow2)
        for vi in range(len(out)):
            p = out[vi]
            if p[0] * sign < 0.062 or p[1] < 0.78 or p[1] > 1.34:
                continue
            if abs(float(p[0])) < 0.115 and p[1] < 1.12:
                continue
            arm_w = 0.0
            for k in range(4):
                pb = int(bones[vi][k])
                if 0 <= pb < n_pmx and pb in arm_pmx:
                    arm_w += float(wgts[vi][k])
            if arm_w < 0.20:
                continue
            t = min(1.0, max(0.0, (abs(float(p[0])) - 0.062) / 0.040))
            t = t * t * (3.0 - 2.0 * t)
            swung = shoulder + R1 @ (p - shoulder)
            along = float(np.dot(swung - elbow2, wrist2 - elbow2))
            denom = float(np.dot(wrist2 - elbow2, wrist2 - elbow2)) or 1.0
            u = along / denom
            if u > 0.0:
                fu = min(1.0, u)
                swung = elbow2 + R2 @ (swung - elbow2)
                swung = swung + (r_wrist - wrist3) * fu
            out[vi] = p * (1.0 - t) + swung * t
            n_sw = R1 @ nrm[vi]
            if u > 0.0:
                n_sw = R2 @ n_sw
            ln = float(np.linalg.norm(n_sw))
            if ln > 1e-6:
                n_sw = n_sw / ln
            out_n[vi] = nrm[vi] * (1.0 - t) + n_sw * t
            moved += 1
    # Fingers keep the per-bone placement. The deltoid is already excluded.
    # |x| >= 0.30 also cuts through the mid-forearm after the arm swing, and
    # replacing only the outer half of that ring folds the wrist into a brown outline band.
    hand_bones = set()
    for i, (njp, _e, _p, _par, _f) in enumerate(pmx_bones):
        if "捩" in njp:
            continue
        # 足指 names also contain 指. Those toe verts must stay on the foot.
        if "足" in njp:
            continue
        if "指" in njp or njp.endswith("手先"):
            hand_bones.add(i)
    for vi in range(len(out)):
        if float(out[vi, 1]) < 0.70:
            continue
        hand_w = 0.0
        for k in range(4):
            pb = int(bones[vi][k])
            if pb in hand_bones:
                hand_w += float(wgts[vi][k])
        if hand_w < 0.35:
            continue
        acc = np.zeros(3, np.float32)
        acc_n = np.zeros(3, np.float32)
        wsum = 0.0
        for k in range(4):
            w = float(wgts[vi][k])
            pb = int(bones[vi][k])
            if w <= 1e-5 or pb < 0 or pb >= n_pmx:
                continue
            rb = int(bone_map[pb])
            if rb < 0:
                rb = 0
            local = pos[vi] - pmx_head[pb]
            acc += w * (robin_head[rb] + R[pb] @ local)
            acc_n += w * (R[pb] @ nrm[vi])
            wsum += w
        if wsum < 1e-5:
            continue
        out[vi] = acc / wsum
        nn = acc_n / wsum
        ln = float(np.linalg.norm(nn))
        if ln > 1e-6:
            out_n[vi] = nn / ln
        moved += 1
    print(f"retargeted arm/hand verts={moved}")
    # Report left hand bbox after retarget.
    hand = out[(out[:, 0] > 0.30) & (out[:, 1] < 1.05) & (out[:, 1] > 0.75)]
    if len(hand):
        print("left hand bbox", hand.min(0), hand.max(0))
    return out, out_n


def native_calf_points(body, sign):
    """Porcelain-free calf lookup: native lower-leg points on one side."""
    ids = []
    for p in range(body["n_points"]):
        if body["pos"][p, 0] * sign <= 0.02:
            continue
        y = float(body["pos"][p, 1])
        if y < 0.16 or y > 0.82:
            continue
        bone = int(body["bones"][p, 0])
        name = body["names"][bone] if 0 <= bone < len(body["names"]) else ""
        if "Calf" in name or "Knee" in name:
            ids.append(p)
    return ids


def place_legs_to_ankles(pos, body):
    """Slide each donor leg so the ankle meets the bare-feet loop.

    The 1.51 knee is already a smooth shell. Matching every slice to the native
    calf radius is what cut the stair-step, so this only translates the leg.
    The move is zero at the upper thigh and full at the ankle.
    """
    out = pos.copy()
    left, right = bare_foot_ankle_targets(body)
    for sign, side in ((1.0, left), (-1.0, right)):
        ankle_y = ANKLE_Y[1 if sign > 0 else -1]
        band = pos[
            (pos[:, 0] * sign > 0.03)
            & (np.abs(pos[:, 0]) < 0.20)
            & (np.abs(pos[:, 1] - ankle_y) < 0.016)
            & (pos[:, 1] > ankle_y - 0.012)
        ]
        if len(band) < 8 or len(side) < 3:
            print(f"place leg sign={sign:.0f} skipped band={len(band)} seam={len(side)}")
            continue
        graft_c = band.mean(0)
        feet_c = np.mean([body["pos"][int(p)] for p, _vt in side], axis=0)
        delta = (feet_c - graft_c).astype(np.float32)
        delta[1] = 0.0
        moved = 0
        for i, p in enumerate(pos):
            if p[0] * sign <= 0.015 or abs(float(p[0])) > 0.22 or p[1] > 0.90:
                continue
            # Feet stay attached. The ankle shift is full from the ankle down.
            t = 1.0 if p[1] <= ankle_y else (0.90 - float(p[1])) / max(1e-4, 0.90 - ankle_y)
            t = max(0.0, min(1.0, t))
            t = t * t * (3.0 - 2.0 * t)
            out[i] = p + delta * t
            moved += 1
        print(
            f"place leg sign={sign:.0f} delta=({delta[0]:+.3f},{delta[2]:+.3f}) "
            f"ankle_y={ankle_y:.3f} moved={moved}"
        )
    return out


def neck_rim_height(body, rim, p):
    if not rim:
        return 1.312
    ang = math.atan2(float(p[0]), float(p[2]) + 0.018)
    best_y = float(body["pos"][int(rim[0]), 1])
    best_d = 1e9
    for nid in rim:
        q = body["pos"][int(nid)]
        a = math.atan2(float(q[0]), float(q[2]) + 0.018)
        d = abs((ang - a + math.pi) % (2.0 * math.pi) - math.pi)
        if d < best_d:
            best_d = d
            best_y = float(q[1])
    return best_y


def cut_graft(pos, nrm, bones, wgts, tris, body, tex):
    """Keep torso, arms, hands, and continuous legs; drop the donor head and feet."""
    rim = native_neck_rim_points(body, tex)
    keep_v = np.ones(len(pos), dtype=bool)
    for i, p in enumerate(pos):
        # Donor head stays off; native robin.pack head/face/hair remain.
        if p[1] > 1.338 and abs(p[0]) < 0.080:
            keep_v[i] = False
        # Stop the graft under the native collar. The native tube is the
        # visible neck, and graft skin inside it draws the front crease.
        radius = math.hypot(float(p[0]), float(p[2]) + 0.018)
        # Keep the outer graft neck. It sits just outside the native tube and
        # covers the open side edge that otherwise draws the curved seam.
        if radius < 0.027 and abs(float(p[0])) < 0.030 and float(p[1]) > neck_rim_height(body, rim, p) - 0.001:
            keep_v[i] = False
        if p[1] > 1.342 and radius < 0.040 and abs(float(p[0])) < 0.045:
            keep_v[i] = False
        # Keep the 1.51 feet and toes. The only open ring is the neck cut.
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


def boundary_vertex_set(tris):
    edge_count = defaultdict(int)
    for a, b, c in tris:
        for u, v in ((int(a), int(b)), (int(b), int(c)), (int(c), int(a))):
            e = (u, v) if u < v else (v, u)
            edge_count[e] += 1
    border = set()
    for (u, v), n in edge_count.items():
        if n == 1:
            border.add(u)
            border.add(v)
    return border


def weld_open_seams(pos, nrm, bones, wgts, tris, eps=0.00045):
    """Join Arm/Body seam verts that missed the rounded weld and would tear at the shoulder.

    Only open-boundary vertices are candidates, so short interior edges stay intact.
    The 1.51 shoulder seam is split by pairs about 1e-4 apart that straddle a 5-decimal
    rounding boundary; leaving them unwelded is what opens the deltoid gap after retarget.
    """
    border = sorted(boundary_vertex_set(tris))
    parent = {i: i for i in border}

    def find(x):
        while parent[x] != x:
            parent[x] = parent[parent[x]]
            x = parent[x]
        return x

    cell = eps
    grid = defaultdict(list)
    for i in border:
        p = pos[i]
        grid[(int(math.floor(p[0] / cell)), int(math.floor(p[1] / cell)), int(math.floor(p[2] / cell)))].append(i)
    merged = 0
    for i in border:
        p = pos[i]
        cx, cy, cz = int(math.floor(p[0] / cell)), int(math.floor(p[1] / cell)), int(math.floor(p[2] / cell))
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                for dz in (-1, 0, 1):
                    for j in grid.get((cx + dx, cy + dy, cz + dz), []):
                        if j <= i:
                            continue
                        if float(np.linalg.norm(pos[j] - p)) <= eps:
                            ri, rj = find(i), find(j)
                            if ri != rj:
                                parent[rj] = ri
                                merged += 1
    groups = defaultdict(list)
    for i in border:
        groups[find(i)].append(i)
    remap = np.arange(len(pos), dtype=np.int32)
    drop = set()
    for members in groups.values():
        if len(members) < 2:
            continue
        root = members[0]
        pos[root] = np.mean(pos[members], axis=0)
        nrm[root] = np.mean(nrm[members], axis=0)
        nl = float(np.linalg.norm(nrm[root]))
        if nl > 1e-8:
            nrm[root] /= nl
        acc = defaultdict(float)
        for i in members:
            for k in range(4):
                acc[int(bones[i][k])] += float(wgts[i][k])
        items = sorted(acc.items(), key=lambda kv: -kv[1])[:4]
        s = sum(w for _, w in items) or 1.0
        bones[root] = [0, 0, 0, 0]
        wgts[root] = [0.0, 0.0, 0.0, 0.0]
        for k, (b, w) in enumerate(items):
            bones[root][k] = b
            wgts[root][k] = w / s
        for i in members[1:]:
            remap[i] = root
            drop.add(i)
    if not drop:
        print("boundary seam weld merged=0")
        return pos, nrm, bones, wgts, tris
    keep = [i for i in range(len(pos)) if i not in drop]
    compact = {old: new for new, old in enumerate(keep)}
    pos2 = pos[keep]
    nrm2 = nrm[keep]
    bones2 = [bones[i] for i in keep]
    wgts2 = [wgts[i] for i in keep]
    tris2 = []
    for a, b, c in tris:
        t = (compact[int(remap[int(a)])], compact[int(remap[int(b)])], compact[int(remap[int(c)])])
        if t[0] != t[1] and t[1] != t[2] and t[2] != t[0]:
            tris2.append(t)
    print(f"boundary seam weld merged={merged} verts {len(pos)} -> {len(pos2)}")
    return pos2, nrm2, bones2, wgts2, np.array(tris2, np.int32)


def ordered_boundary_cycles(tris):
    """Walk open boundary edges into simple cycles. Branched vertices stay unfilled."""
    adj = defaultdict(list)
    edge_count = defaultdict(int)
    for a, b, c in tris:
        for u, v in ((int(a), int(b)), (int(b), int(c)), (int(c), int(a))):
            e = (u, v) if u < v else (v, u)
            edge_count[e] += 1
    for (u, v), n in edge_count.items():
        if n == 1:
            adj[u].append(v)
            adj[v].append(u)
    used = set()
    cycles = []
    for start in list(adj):
        if len(adj[start]) != 2:
            continue
        for nxt in adj[start]:
            e0 = (start, nxt) if start < nxt else (nxt, start)
            if e0 in used:
                continue
            cycle = [start]
            prev, cur = start, nxt
            used.add(e0)
            guard = 0
            while cur != start and guard < 10000:
                cycle.append(cur)
                nbrs = adj[cur]
                if len(nbrs) != 2:
                    cycle = []
                    break
                cand = nbrs[0] if nbrs[1] == prev else nbrs[1]
                e = (cur, cand) if cur < cand else (cand, cur)
                if e in used and cand != start:
                    cycle = []
                    break
                used.add(e)
                prev, cur = cur, cand
                guard += 1
            if len(cycle) >= 3 and cur == start:
                cycles.append(cycle)
    return cycles


def fill_accessory_holes(pos, nrm, bones, wgts, tris):
    """Cap Body/Arm holes left by omitted accessory materials. Keep neck and ankle weld rings."""
    loops = ordered_boundary_cycles(tris)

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
        cx = float(pts[:, 0].mean())
        # Keep the two ankle weld rings and the neck weld ring open.
        if y1 < 0.230 and abs(cx) > 0.04 and xspan > 0.015:
            continue
        if y0 > 1.22 and xspan > 0.04:
            continue
        if len(loop) < 3:
            continue
        # Cycle walk already orders the ring. Do not re-sort by centroid angle:
        # a non-planar hole folds over itself and the cap leaves a slit.
        ordered = list(loop)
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


def order_boundary_cycle(ids, edges):
    """Walk one boundary loop. ids are the loop vertices, edges are undirected pairs."""
    want = set(int(i) for i in ids)
    adj = defaultdict(list)
    for u, v in edges:
        if u in want and v in want:
            adj[u].append(v)
            adj[v].append(u)
    if not want or any(len(adj[i]) != 2 for i in want):
        return []
    start = min(want)
    cycle = [start]
    prev = None
    cur = start
    while True:
        nxts = [n for n in adj[cur] if n != prev]
        if not nxts:
            return []
        nxt = nxts[0]
        if nxt == start:
            break
        if nxt in cycle:
            return []
        cycle.append(nxt)
        prev, cur = cur, nxt
        if len(cycle) > len(want):
            return []
    return cycle if len(cycle) == len(want) else []


def boundary_edge_pairs(tris):
    edge_count = defaultdict(int)
    for a, b, c in tris:
        for u, v in ((int(a), int(b)), (int(b), int(c)), (int(c), int(a))):
            edge_count[(u, v) if u < v else (v, u)] += 1
    return [e for e, n in edge_count.items() if n == 1]


def snap_neck_loop(pos, uv, tris, graft_ids, rim_ids, body, pt_to_vt, seams):
    """Weld each graft collar vertex to the nearest unused native collar point.

    The collar already lies within 2 cm of the native neck. A ring-index map
    onto the split native rim threw vertices across the neck and shredded the
    trapezius. Unique nearest assignment keeps every move local, and refusing
    a shared target stops the later coincident weld from pinching the neck.
    """
    del tris
    if len(graft_ids) < 8 or len(rim_ids) < 8:
        print("neck loop snap skipped")
        return 0
    rim_pos = body["pos"][rim_ids]
    center = rim_pos.mean(axis=0)

    def angle_of(p):
        return math.atan2(float(p[2] - center[2]), float(p[0] - center[0]))

    # Walk both rings in angle order. Nearest-point assignment jumped some
    # collar verts onto a higher rim point while the neighbors stayed low,
    # which spiked the trapezius and opened the dark collar gaps.
    graft_ordered = sorted(graft_ids, key=lambda gi: angle_of(pos[gi]))
    rim_ordered = sorted(rim_ids, key=lambda nid: angle_of(body["pos"][nid]))
    used = set()
    snapped = 0
    rim_cursor = 0
    for gi in graft_ordered:
        gang = angle_of(pos[gi])
        best = None
        best_score = 1e9
        for nid in rim_ordered:
            if nid in used:
                continue
            dang = abs((gang - angle_of(body["pos"][nid]) + math.pi) % (2.0 * math.pi) - math.pi)
            dist = float(np.linalg.norm(body["pos"][nid] - pos[gi]))
            if dist > 0.080:
                continue
            # Angle keeps the ring monotonic. A small height term stops a
            # side vertex from climbing onto the high rim while its neighbor
            # stays on the front collar.
            score = dang * 2.4 + dist + abs(float(body["pos"][nid, 1] - pos[gi, 1])) * 1.6
            if score < best_score:
                best_score = score
                best = nid
        if best is None:
            print(f"neck collar vert {gi} has no local native point")
            continue
        vt = pt_to_vt.get(int(best))
        if vt is None:
            continue
        pos[gi] = body["pos"][best]
        uv[gi] = SKIN_TORSO
        used.add(best)
        seams.append((int(gi), int(vt)))
        snapped += 1
        rim_cursor += 1
    print(f"local neck weld {snapped}/{len(graft_ids)} candidates={len(rim_ids)}")
    return snapped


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


def bare_foot_ankle_targets(body):
    """Body_1 vertex ids of the ankle loops the v3.8.9 bare feet already weld to."""
    hdr = (ROOT / "engine/robin_core/robin_bare_feet_data.h").read_text()
    import re
    m = re.search(r"ROBIN_BF_SEAM_ROBIN_VT\[.*?\]\s*=\s*\{(.*?)\};", hdr, re.S)
    if not m:
        raise SystemExit("missing bare-foot ankle seam table")
    vts = [int(x) for x in m.group(1).replace("\n", " ").split(",") if x.strip()]
    left, right = [], []
    for vt in vts:
        p = int(body["vt_point"][vt])
        (left if body["pos"][p, 0] > 0 else right).append((p, vt))
    return left, right


def snap_seams(pos, nrm, uv, tris, body, keep_pts, tex):
    """Snap neck and ankle rings onto native skin and record runtime weld pairs."""
    keep_ids = np.where(keep_pts)[0]
    # native vertex index (Body_1 local vert) for each point: pick first vert
    pt_to_vt = {}
    for v, p in enumerate(body["vt_point"]):
        if int(p) not in pt_to_vt:
            pt_to_vt[int(p)] = v

    ankle_ids = boundary_loops(pos, tris, lambda p: p[1] < 0.230 and abs(p[0]) > 0.03)

    seams = []  # (graft_idx, robin_vt)

    def ring_targets(pred):
        ids = [int(p) for p in keep_ids if pred(body["pos"][p])]
        return ids

    def snap_ring(graft_ids, native_ids, uv_fallback, max_dist, unique=False):
        """Match a graft boundary to a native ring by angle so the weld cannot collapse."""
        if not graft_ids or not native_ids:
            return 0
        npos = body["pos"][native_ids]
        gc = pos[graft_ids].mean(axis=0)
        nc = npos.mean(axis=0)
        snapped = 0
        used = set()
        order = list(graft_ids)
        if unique:
            order.sort(key=lambda gi: math.atan2(float(pos[gi, 2] - gc[2]), float(pos[gi, 0] - gc[0])))
        for gi in order:
            gang = math.atan2(float(pos[gi, 2] - gc[2]), float(pos[gi, 0] - gc[0]))
            best = None
            best_d = 1e9
            for k, nid in enumerate(native_ids):
                # Neck ring must stay one graft vertex per native rim point.
                # Sharing a target collapsed 28 neck verts onto 9 points.
                if unique and nid in used:
                    continue
                nang = math.atan2(float(npos[k, 2] - nc[2]), float(npos[k, 0] - nc[0]))
                dang = abs((gang - nang + math.pi) % (2.0 * math.pi) - math.pi)
                dist = float(np.linalg.norm(body["pos"][nid] - pos[gi]))
                score = dang * (0.40 if unique else 0.08) + dist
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
            used.add(nid)
            snapped += 1
        return snapped

    neck_ids = boundary_loops(pos, tris, lambda p: p[1] > 1.22 and abs(p[0]) < 0.09)
    rim = native_neck_rim_points(body, tex)
    neck_native = [int(p) for p in rim]
    # Only the lower collar welds to the native rim. Boundary verts above the
    # rim stay as a cover over the open side edge.
    rim_pos = body["pos"][neck_native] if neck_native else None
    if rim_pos is not None and len(rim_pos):
        kept_ids = []
        for gi in neck_ids:
            d = float(np.min(np.linalg.norm(rim_pos - pos[gi], axis=1)))
            if d < 0.012 and float(pos[gi, 1]) < 1.336:
                kept_ids.append(gi)
        print(f"neck weld ids {len(kept_ids)}/{len(neck_ids)} cover left {len(neck_ids)-len(kept_ids)}")
        neck_ids = kept_ids
    print(f"neck collar border={len(neck_ids)} native_rim={len(neck_native)}")
    if neck_ids:
        P = pos[neck_ids]
        print(f"  collar y {float(P[:,1].min()):.3f}..{float(P[:,1].max()):.3f} radius {float(np.sqrt(P[:,0]**2+(P[:,2]+0.018)**2).mean()):.3f}")
    ankle_l, ankle_r = bare_foot_ankle_targets(body)
    calf_l = [p for p, _vt in ankle_l]
    calf_r = [p for p, _vt in ankle_r]
    # Feet seam table stores Body_1 vertex ids; snap_ring looks up point -> vert.
    for p, vt in ankle_l + ankle_r:
        pt_to_vt[int(p)] = int(vt)
    print(f"seam candidates neck={len(neck_ids)} ankle={len(ankle_ids)}")
    print(f"native ankle edge L={len(calf_l)} R={len(calf_r)}")
    n_neck = snap_neck_loop(pos, uv, tris, neck_ids, neck_native, body, pt_to_vt, seams)
    # The 1.51 feet stay closed. No ankle or forearm seam is recorded.
    print(f"snapped seams={len(seams)} neck={n_neck}/{len(neck_ids)} ankle=0 native_neck={len(neck_native)}")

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
    # Light smooth only next to the ankle. A long Laplacian pull wrinkles the calf.
    # Neck cover verts above the rim stay put so they can hide the open side edge.
    for ring in range(1, 4):
        nxt = pos.copy()
        for i in range(len(pos)):
            if dist[i] != ring or not adj[i]:
                continue
            if float(pos[i, 1]) > 1.318:
                continue
            avg = np.mean(pos[adj[i]], axis=0)
            t = 0.28 * (1.0 - (ring - 1) / 3.0)
            nxt[i] = pos[i] * (1.0 - t) + avg * t
        pos = nxt
    return pos, uv, seams


def _closest_on_segment(p, a, b):
    ab = b - a
    denom = float(np.dot(ab, ab))
    if denom < 1e-12:
        return a.copy()
    t = float(np.dot(p - a, ab)) / denom
    t = max(0.0, min(1.0, t))
    return a + ab * t


def pin_ankle_ring_to_feet(pos, tris, seams, body):
    """Put every graft ankle-boundary vertex on the bare-feet seam loop.

    The feet weld to 26 native calf verts. The graft ring is denser, and the
    earlier angle snap left some feet seam points up to 3 cm off the graft
    boundary, which reads as a dark ankle slit. Project the graft ring onto
    that loop and snap one graft vertex onto each feet seam point.
    """
    left, right = bare_foot_ankle_targets(body)
    border = set(boundary_loops(pos, tris, lambda p: p[1] < 0.230 and abs(p[0]) > 0.03))
    ankle_seams = [(g, r) for g, r in seams if pos[g, 1] >= 0.28]
    pinned = 0
    for side in (left, right):
        if len(side) < 3:
            continue
        targets = []
        for p, vt in side:
            targets.append((body["pos"][int(p)].astype(np.float32), int(vt)))
        ring = [g for g in border if (pos[g, 0] > 0) == (targets[0][0][0] > 0)]
        if len(ring) < 3:
            print(f"ankle pin skipped, ring={len(ring)} targets={len(targets)}")
            continue
        # Project the graft boundary onto the feet loop so the two rings share one curve.
        loop = [t[0] for t in targets]
        for gi in ring:
            best = None
            best_d = 1e9
            for k in range(len(loop)):
                q = _closest_on_segment(pos[gi], loop[k], loop[(k + 1) % len(loop)])
                d = float(np.linalg.norm(q - pos[gi]))
                if d < best_d:
                    best_d = d
                    best = q
            if best is not None and best_d < 0.045:
                pos[gi] = best
        used = set()
        for target, vt in targets:
            cand = [g for g in ring if g not in used]
            if not cand:
                break
            gi = min(cand, key=lambda g: float(np.linalg.norm(pos[g] - target)))
            if float(np.linalg.norm(pos[gi] - target)) > 0.045:
                continue
            pos[gi] = target
            used.add(gi)
            ankle_seams.append((gi, vt))
            pinned += 1
        # Remaining boundary verts stay on the loop and follow the nearest feet seam bone target.
        for gi in ring:
            if gi in used:
                continue
            vt = min(targets, key=lambda tv: float(np.linalg.norm(pos[gi] - tv[0])))[1]
            ankle_seams.append((gi, vt))
    print(f"ankle pin feet targets={pinned} ankle seams={sum(1 for g, _ in ankle_seams if pos[g, 1] < 0.28)}")
    return pos, ankle_seams


def collapse_slivers(pos, nrm, uv, bones, wgts, tris, seams, eps=0.00022):
    """Weld vertices closer than the outline can hide, then drop zero-area triangles.

    Shoulder relaxation leaves edges of a few quantization units. Those slivers
    fold the inverted-hull outline into a jagged deltoid crease even when the
    shaded surface looks closed.
    """
    bones = np.asarray(bones)
    wgts = np.asarray(wgts, np.float32)
    parent = np.arange(len(pos), dtype=np.int32)

    def find(x):
        while parent[x] != x:
            parent[x] = parent[parent[x]]
            x = int(parent[x])
        return x

    # Only collapse inside a triangle, so nearby fingers and seam rings stay separate
    # unless the triangle itself has already degenerated.
    merged = 0
    for a, b, c in tris:
        ids = (int(a), int(b), int(c))
        for i in range(3):
            u, v = ids[i], ids[(i + 1) % 3]
            if float(np.linalg.norm(pos[u] - pos[v])) > eps:
                continue
            # Collapse only the deltoid. A global weld eats calf and hip edges and opens the legs.
            pu, pv = pos[u], pos[v]
            if not (
                abs(float(pu[0])) > 0.07 and abs(float(pv[0])) > 0.07
                and 1.10 < float(pu[1]) < 1.30 and 1.10 < float(pv[1]) < 1.30
            ):
                continue
            ru, rv = find(u), find(v)
            if ru == rv:
                continue
            parent[rv] = ru
            merged += 1
    if merged == 0:
        print("sliver collapse merged=0")
        return pos, nrm, uv, bones, wgts, tris, seams

    groups = defaultdict(list)
    for i in range(len(pos)):
        groups[find(i)].append(i)
    remap = np.empty(len(pos), np.int32)
    keep = []
    pos2, nrm2, uv2, bones2, wgts2 = [], [], [], [], []
    for root, members in groups.items():
        remap[members] = len(keep)
        keep.append(root)
        pos2.append(np.mean(pos[members], axis=0))
        nn = np.mean(nrm[members], axis=0)
        nl = float(np.linalg.norm(nn))
        nrm2.append(nn / nl if nl > 1e-8 else nn)
        uv2.append(np.mean(uv[members], axis=0))
        acc = defaultdict(float)
        for i in members:
            for k in range(4):
                acc[int(bones[i, k])] += float(wgts[i, k])
        items = sorted(acc.items(), key=lambda kv: -kv[1])[:4]
        s = sum(w for _, w in items) or 1.0
        bb = np.zeros(4, np.int16)
        ww = np.zeros(4, np.float32)
        for k, (b, w) in enumerate(items):
            bb[k] = b
            ww[k] = w / s
        bones2.append(bb)
        wgts2.append(ww)
    tris2 = []
    seen = set()
    for a, b, c in tris:
        t = (int(remap[int(a)]), int(remap[int(b)]), int(remap[int(c)]))
        if t[0] == t[1] or t[1] == t[2] or t[2] == t[0]:
            continue
        key = tuple(sorted(t))
        if key in seen:
            continue
        seen.add(key)
        tris2.append(t)
    seams2 = []
    seam_seen = set()
    for g, r in seams:
        ng = int(remap[int(g)])
        if ng in seam_seen:
            continue
        seam_seen.add(ng)
        seams2.append((ng, int(r)))
    print(f"sliver collapse merged={merged} verts {len(pos)} -> {len(pos2)} tris {len(tris)} -> {len(tris2)}")
    return (
        np.asarray(pos2, np.float32),
        np.asarray(nrm2, np.float32),
        np.asarray(uv2, np.float32),
        np.asarray(bones2, np.int16),
        np.asarray(wgts2, np.float32),
        np.asarray(tris2, np.int32),
        seams2,
    )


def _weight_dict(bone_row, wgt_row):
    acc = {}
    for k in range(4):
        b = int(bone_row[k])
        w = float(wgt_row[k])
        if b < 0 or b > 60000 or w <= 1e-5:
            continue
        acc[b] = acc.get(b, 0.0) + w
    return acc


def _store_weight_dict(acc):
    items = sorted(acc.items(), key=lambda kv: -kv[1])[:4]
    out_b = np.zeros(4, np.int16)
    out_w = np.zeros(4, np.float32)
    s = sum(w for _, w in items) or 1.0
    for k, (b, w) in enumerate(items):
        out_b[k] = b
        out_w[k] = w / s
    if out_w.sum() < 1e-5:
        out_w[0] = 1.0
    return out_b, out_w


def _blend_weight_dicts(a, b, t):
    acc = {}
    for bone, w in a.items():
        acc[bone] = acc.get(bone, 0.0) + w * (1.0 - t)
    for bone, w in b.items():
        acc[bone] = acc.get(bone, 0.0) + w * t
    return acc


def transfer_calf_weights(pos, bones, wgts, body):
    """Ease native calf weights through the knee instead of a hard cut at mid-thigh.

    A hard copy below y=0.54 left the thigh on twist bones and the calf on knee-fix
    bones. Those two rings separate as soon as the knee bends, which is the
    stair-step above the knee. Blend from the lower thigh into the native knee
    weights, then keep the native calf weights down to the ankle seam.
    """
    for sign in (1.0, -1.0):
        ids = native_calf_points(body, sign)
        if len(ids) < 8:
            continue
        npos = body["pos"][ids]
        for i, p in enumerate(pos):
            if p[0] * sign < 0.03 or p[1] > 0.64 or p[1] < 0.16 or abs(p[0]) > 0.20:
                continue
            d = np.linalg.norm(npos - p, axis=1)
            k = int(np.argmin(d))
            if float(d[k]) > 0.055:
                continue
            src = ids[k]
            native = _weight_dict(body["bones"][src, :4], body["wgts"][src, :4])
            if not native:
                continue
            # 0 at the lower thigh, 1 from the knee down through the calf.
            t = 1.0 if p[1] <= 0.50 else (0.64 - float(p[1])) / 0.14
            t = max(0.0, min(1.0, t))
            t = t * t * (3.0 - 2.0 * t)
            cur = _weight_dict(bones[i], wgts[i])
            bones[i], wgts[i] = _store_weight_dict(_blend_weight_dicts(cur, native, t))
    return bones, wgts


def smooth_knee_weights(pos, bones, wgts, tris):
    """Average leg weights across the knee so a bent pose cannot open a ring.

    More iterations and a wider band keep the knee continuous under large bends.
    """
    adj = [[] for _ in range(len(pos))]
    for a, b, c in tris:
        adj[int(a)].extend((int(b), int(c)))
        adj[int(b)].extend((int(a), int(c)))
        adj[int(c)].extend((int(a), int(b)))
    mask = (np.abs(pos[:, 0]) > 0.03) & (np.abs(pos[:, 0]) < 0.22) & (pos[:, 1] > 0.36) & (pos[:, 1] < 0.70)
    for _ in range(12):
        nxt_b = bones.copy()
        nxt_w = wgts.copy()
        for i in np.where(mask)[0]:
            if not adj[i]:
                continue
            acc = _weight_dict(bones[i], wgts[i])
            for j in adj[i]:
                for bone, w in _weight_dict(bones[j], wgts[j]).items():
                    acc[bone] = acc.get(bone, 0.0) + 0.70 * w
            nxt_b[i], nxt_w[i] = _store_weight_dict(acc)
        bones, wgts = nxt_b, nxt_w
    print(f"smoothed knee weight verts={int(mask.sum())}")
    return bones, wgts


def smooth_shoulder_surface(pos, nrm, tris):
    """Relax the deltoid so the outline cannot draw a pinched shoulder step."""
    adj = [[] for _ in range(len(pos))]
    for a, b, c in tris:
        adj[int(a)].extend((int(b), int(c)))
        adj[int(b)].extend((int(a), int(c)))
        adj[int(c)].extend((int(a), int(b)))
    mask = (np.abs(pos[:, 0]) > 0.075) & (np.abs(pos[:, 0]) < 0.185) & (pos[:, 1] > 1.145) & (pos[:, 1] < 1.275)
    out = pos.copy()
    for _ in range(8):
        nxt = out.copy()
        for i in np.where(mask)[0]:
            if not adj[i]:
                continue
            avg = np.mean(out[adj[i]], axis=0)
            # Keep the outer arm from shrinking; only relax the join.
            t = 0.42 if abs(float(out[i, 0])) < 0.145 else 0.22
            nxt[i] = out[i] * (1.0 - t) + avg * t
        out = nxt
    # Rebuild local normals on the relaxed join.
    nn = rebuild_normals(out, tris)
    nrm = nn
    print(f"smoothed shoulder verts={int(mask.sum())}")
    return out, nrm


def native_arm_skin_points(body, sign):
    """Native deltoid and upper-arm skin. Clothing and breast joints are excluded."""
    ids = []
    for p in range(body["n_points"]):
        if body["pos"][p, 0] * sign <= 0.04:
            continue
        y = float(body["pos"][p, 1])
        if y < 1.02 or y > 1.32:
            continue
        bone = int(body["bones"][p, 0])
        best_w = float(body["wgts"][p, 0])
        for k in range(1, body["max_infl"]):
            if float(body["wgts"][p, k]) > best_w:
                best_w = float(body["wgts"][p, k])
                bone = int(body["bones"][p, k])
        name = body["names"][bone] if 0 <= bone < len(body["names"]) else ""
        if any(tag in name for tag in ("Sleeve", "Glove", "Hand", "Finger", "Chest_Cj")):
            continue
        if not any(tag in name for tag in ("Clavicle", "UpperArm", "UpArm", "Spine2", "Neck", "Forearm", "ForeArm")):
            continue
        ids.append(p)
    return ids


def transfer_upper_arm_weights(pos, bones, wgts, body):
    """Skin the deltoid and armpit with robin.pack's own shoulder gradient.

    There is no Skn_*_UpperArm_Adv. The native deltoid follows
    Skn_*_UpArm_Twist01/02 and the clavicle, then blends into chest and Spine2
    across the armpit. A nearest-arm copy put Twist weights on one side of a
    7 mm edge and chest weights on the other, and the raised arm tore that edge
    open. Inverse-distance sampling keeps that blend continuous.
    """
    moved = 0
    keep_tags = ("Clavicle", "UpperArm", "UpArm", "Forearm", "ForeArm", "Spine2", "Spine1", "Chest", "Neck")
    skip_tags = ("Sleeve", "Glove", "Hand", "Finger")
    for sign in (1.0, -1.0):
        ids = []
        for p in range(body["n_points"]):
            x = float(body["pos"][p, 0])
            y = float(body["pos"][p, 1])
            if x * sign < 0.035 or y < 1.04 or y > 1.33:
                continue
            name = _dominant_bone_name(body, p)
            if any(tag in name for tag in skip_tags):
                continue
            if not any(tag in name for tag in keep_tags):
                continue
            ids.append(p)
        if len(ids) < 8:
            continue
        npos = body["pos"][ids]
        for i, p in enumerate(pos):
            if p[0] * sign < 0.052 or p[1] < 1.06 or p[1] > 1.315 or abs(float(p[0])) > 0.26:
                continue
            d = np.linalg.norm(npos - p, axis=1)
            order = np.argsort(d)[:8]
            if float(d[order[0]]) > 0.048:
                continue
            acc = defaultdict(float)
            wsum = 0.0
            for k in order:
                dist = float(d[k])
                if dist > 0.055:
                    continue
                w = 1.0 / max(dist, 0.0025) ** 2
                native = _weight_dict(body["bones"][ids[k]], body["wgts"][ids[k]])
                if not native:
                    continue
                for bone, ww in native.items():
                    acc[bone] += w * ww
                wsum += w
            if wsum <= 1e-8:
                continue
            native = {bone: ww / wsum for bone, ww in acc.items()}
            # Full native blend on the deltoid. Ease out before the wrist, and
            # ease in from the chest so the armpit does not jump.
            ax = abs(float(p[0]))
            t = 1.0 if ax < 0.20 else max(0.0, (0.26 - ax) / 0.06)
            if ax < 0.078:
                t *= max(0.0, (ax - 0.052) / 0.026)
            if t <= 1e-4:
                continue
            cur = _weight_dict(bones[i], wgts[i])
            bones[i], wgts[i] = _store_weight_dict(_blend_weight_dicts(cur, native, t))
            moved += 1
    print(f"transferred native upper-arm weights verts={moved}")
    return bones, wgts


def native_neck_surface(body, tex):
    """Porcelain points of the native neck tube, used as the graft cross-section."""
    porcelain = point_porcelain_mask(body, tex)
    ids = []
    for p in range(body["n_points"]):
        if not porcelain[p]:
            continue
        x, y, z = (float(body["pos"][p, 0]), float(body["pos"][p, 1]), float(body["pos"][p, 2]))
        if y < 1.236 or y > 1.340 or abs(x) > 0.062:
            continue
        bone = int(body["bones"][p, 0])
        name = body["names"][bone] if 0 <= bone < len(body["names"]) else ""
        if name not in ("Bip001 Neck", "Bip001 Spine2", "Bip001 Head"):
            continue
        if (x * x + (z + 0.018) ** 2) ** 0.5 >= 0.066:
            continue
        ids.append(p)
    return ids


def _angle_sample(band, center, ang):
    rel = band - center
    bang = np.arctan2(rel[:, 2], rel[:, 0])
    order = np.argsort(bang)
    bang = bang[order]
    pts = band[order]
    bang_ext = np.concatenate(([bang[-1] - 2.0 * math.pi], bang, [bang[0] + 2.0 * math.pi]))
    pts_ext = np.vstack((pts[-1], pts, pts[0]))
    k = int(np.searchsorted(bang_ext, ang, side="right"))
    k = max(1, min(k, len(bang_ext) - 1))
    a0, a1 = float(bang_ext[k - 1]), float(bang_ext[k])
    span = a1 - a0
    u = 0.0 if span < 1e-8 else (ang - a0) / span
    u = max(0.0, min(1.0, u))
    return pts_ext[k - 1] * (1.0 - u) + pts_ext[k] * u


def fit_neck_to_native(pos, body, tex, locked=None):
    """Leave the graft neck tube unchanged.

    Nearest-point seating folded the collar into a crumpled ring.
    """
    del body, tex, locked
    print("neck fit skipped")
    return pos
    ids = native_neck_surface(body, tex)
    if len(ids) < 16:
        print("neck fit skipped")
        return pos
    npos = body["pos"][ids]
    locked = set() if locked is None else set(int(i) for i in locked)
    out = pos.copy()
    moved = 0
    neck_ids = []
    for i, p in enumerate(pos):
        if i in locked:
            continue
        if p[1] < 1.246 or p[1] > 1.290 or abs(float(p[0])) > 0.052:
            continue
        radius = math.hypot(float(p[0]), float(p[2]) + 0.018)
        if radius > 0.056 or radius < 0.002:
            continue
        d = np.linalg.norm(npos - p, axis=1)
        k = int(np.argmin(d))
        if float(d[k]) > 0.016:
            continue
        # Full seat in the middle of the tube. Fade at the jaw and at the
        # trapezius so neither join jumps into a step.
        ty = 1.0
        if p[1] < 1.256:
            ty = (float(p[1]) - 1.246) / 0.010
        elif p[1] > 1.282:
            ty = (1.290 - float(p[1])) / 0.008
        ty = max(0.0, min(1.0, ty))
        tx = 1.0 - max(0.0, (abs(float(p[0])) - 0.038) / 0.014)
        t = 0.85 * ty * max(0.0, min(1.0, tx))
        if t <= 1e-4:
            continue
        delta = (npos[k] - p) * t
        dist = float(np.linalg.norm(delta))
        if dist > 0.012:
            delta *= 0.012 / dist
        out[i] = p + delta
        neck_ids.append(i)
        moved += 1
    # Smooth the seated tube so a noisy nearest point cannot leave a crease.
    if neck_ids:
        adj = [[] for _ in range(len(out))]
        # Caller recomputes triangles later; smooth from current positions only
        # by averaging nearby neck verts. A 6 mm neighborhood is one ring.
        neck_pos = out[neck_ids]
        for _ in range(3):
            nxt = out.copy()
            for i in neck_ids:
                d = np.linalg.norm(neck_pos - out[i], axis=1)
                near = [neck_ids[j] for j in range(len(neck_ids)) if 1e-6 < float(d[j]) < 0.008]
                if len(near) < 2:
                    continue
                avg = out[near].mean(axis=0)
                nxt[i] = out[i] * 0.45 + avg * 0.55
            out = nxt
            neck_pos = out[neck_ids]
    print(f"seated neck verts={moved} native={len(ids)}")
    return out


def strip_neck_foreign_weights(pos, bones, wgts, body, seams):
    """Keep the neck on Neck/Spine2. Breast and arm weights crease it in idle and raised poses."""
    locked = {int(g) for g, _ in seams if pos[int(g), 1] > 1.22}
    neck = find_bone(body, "Bip001 Neck")
    spine = find_bone(body, "Bip001 Spine2")
    head = find_bone(body, "Bip001 Head")
    bad_tags = ("Chest_Cj", "UpperArm", "UpArm", "Forearm", "ForeArm", "Clavicle", "Hand", "Finger")
    moved = 0
    for i, p in enumerate(pos):
        if i in locked:
            continue
        if p[1] < 1.242 or p[1] > 1.338 or abs(float(p[0])) > 0.052:
            continue
        radius = math.hypot(float(p[0]), float(p[2]) + 0.018)
        if radius > 0.058:
            continue
        acc = _weight_dict(bones[i], wgts[i])
        removed = 0.0
        for bone in list(acc):
            name = body["names"][bone] if 0 <= bone < len(body["names"]) else ""
            if any(tag in name for tag in bad_tags):
                removed += acc.pop(bone)
        if removed <= 1e-5:
            continue
        # Lower neck stays with the chest. Upper neck follows the welded collar.
        t = (float(p[1]) - 1.250) / 0.055
        t = max(0.0, min(1.0, t))
        if neck >= 0:
            acc[neck] = acc.get(neck, 0.0) + removed * (0.35 + 0.55 * t)
        if spine >= 0:
            acc[spine] = acc.get(spine, 0.0) + removed * (0.65 - 0.55 * t)
        if head >= 0 and t > 0.75:
            acc[head] = acc.get(head, 0.0) + removed * 0.10 * t
        bones[i], wgts[i] = _store_weight_dict(acc)
        moved += 1
    print(f"stripped neck foreign weights verts={moved}")
    return bones, wgts


def clear_neck_overlap(pos, seams, body, tex):
    """Push graft verts back under the native collar so they cannot cover the neck tube."""
    rim = native_neck_rim_points(body, tex)
    locked = {int(g) for g, _ in seams if pos[int(g), 1] > 1.22}
    out = pos.copy()
    moved = 0
    for i, p in enumerate(pos):
        if i in locked:
            continue
        radius = math.hypot(float(p[0]), float(p[2]) + 0.018)
        if radius >= 0.040 or abs(float(p[0])) >= 0.040:
            continue
        limit = neck_rim_height(body, rim, p) - 0.0015
        if float(p[1]) <= limit:
            continue
        out[i, 1] = limit
        moved += 1
    print(f"cleared neck overlap verts={moved}")
    return out


def fill_neck_front_groove(pos, tris, seams):
    """Push a recessed front-neck centerline forward so idle shading cannot draw a crease."""
    locked = {int(g) for g, _ in seams}
    out = pos.copy()
    moved = 0
    for i, p in enumerate(pos):
        if i in locked:
            continue
        if not (1.255 < p[1] < 1.308 and abs(float(p[0])) < 0.012 and p[2] > -0.01):
            continue
        side = []
        for j, q in enumerate(pos):
            if abs(float(q[1] - p[1])) > 0.006:
                continue
            if not (0.012 <= abs(float(q[0])) <= 0.024):
                continue
            if q[2] < -0.005:
                continue
            side.append(float(q[2]))
        if len(side) < 2:
            continue
        target = float(np.mean(side))
        if target <= float(p[2]) + 0.0006:
            continue
        out[i, 2] = float(p[2]) * 0.25 + target * 0.75
        moved += 1
    print(f"filled neck front groove verts={moved}")
    del tris
    return out


def transfer_neck_weights(pos, bones, wgts, body):
    """Skin the graft neck with the same Neck/Head bones as the welded jaw."""
    ids = []
    for p in range(body["n_points"]):
        y = float(body["pos"][p, 1])
        x = float(body["pos"][p, 0])
        if y < 1.230 or y > 1.370 or abs(x) > 0.070:
            continue
        bone = int(body["bones"][p, 0])
        name = body["names"][bone] if 0 <= bone < len(body["names"]) else ""
        if name not in ("Bip001 Neck", "Bip001 Head", "Bip001 Spine2"):
            continue
        ids.append(p)
    if len(ids) < 8:
        print("neck weight transfer skipped")
        return bones, wgts
    npos = body["pos"][ids]
    moved = 0
    for i, p in enumerate(pos):
        if p[1] < 1.236 or p[1] > 1.320 or abs(float(p[0])) > 0.058:
            continue
        radius = math.hypot(float(p[0]), float(p[2]) + 0.016)
        if radius > 0.062:
            continue
        d = np.linalg.norm(npos - p, axis=1)
        k = int(np.argmin(d))
        if float(d[k]) > 0.040:
            continue
        native = _weight_dict(body["bones"][ids[k]], body["wgts"][ids[k]])
        if not native:
            continue
        t = (float(p[1]) - 1.236) / 0.040
        t = max(0.0, min(1.0, t))
        cur = _weight_dict(bones[i], wgts[i])
        bones[i], wgts[i] = _store_weight_dict(_blend_weight_dicts(cur, native, 0.35 + 0.65 * t))
        moved += 1
    print(f"transferred native neck weights verts={moved}")
    return bones, wgts


def blend_shoulder_weights(pos, bones, wgts, body):
    """Blend chest/clavicle into upper-arm weights across the deltoid so idle cannot open a gap."""
    specs = [
        (1.0, "Bip001 L Clavicle", "Bip001 L UpperArm", "Skn_L_Chest"),
        (-1.0, "Bip001 R Clavicle", "Bip001 R UpperArm", "Skn_R_Chest"),
    ]
    for sign, clav_n, arm_n, chest_n in specs:
        clav = find_bone(body, clav_n)
        arm = find_bone(body, arm_n)
        chest = find_bone(body, chest_n)
        if clav < 0 or arm < 0:
            continue
        head = body["heads"][arm]
        # Shoulder join sits between the chest and the upper arm.
        for i, p in enumerate(pos):
            if p[0] * sign < 0.055 or p[1] < 1.12 or p[1] > 1.30:
                continue
            # 0 at the torso side of the deltoid, 1 out on the upper arm.
            axis = float(np.linalg.norm(p - head))
            t = (float(p[0]) * sign - 0.07) / 0.09
            t = max(0.0, min(1.0, t))
            t = t * t * (3.0 - 2.0 * t)
            if axis > 0.16 and t > 0.85:
                continue
            acc = {int(bones[i, k]): float(wgts[i, k]) for k in range(4) if wgts[i, k] > 1e-4}
            # Pull the join toward a clavicle/upper-arm blend instead of a hard chest-to-twist cut.
            acc[chest] = acc.get(chest, 0.0) * (1.0 - 0.55 * t) + (1.0 - t) * 0.15
            acc[clav] = acc.get(clav, 0.0) * 0.45 + (1.0 - t) * 0.35
            acc[arm] = acc.get(arm, 0.0) * 0.55 + t * 0.70
            items = sorted(acc.items(), key=lambda kv: -kv[1])[:4]
            s = sum(w for _, w in items) or 1.0
            bones[i] = 0
            wgts[i] = 0
            for k, (b, w) in enumerate(items):
                bones[i, k] = b
                wgts[i, k] = w / s
    return bones, wgts


def match_seam_weights(pos, bones, wgts, seams, body, tris=None):
    """Give ankle-seam neighborhoods the native calf weights so idle flexion cannot open a ridge."""
    seam = {g for g, _ in seams if pos[g, 1] < 0.28 or pos[g, 1] > 1.22}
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
    if tris is None:
        return bones, wgts
    # The seam ring is locked to the feet. Neighbors must share those weights,
    # otherwise the next ring skins away and draws a dark ankle ridge.
    adj = [[] for _ in range(len(pos))]
    for a, b, c in tris:
        adj[int(a)].extend((int(b), int(c)))
        adj[int(b)].extend((int(a), int(c)))
        adj[int(c)].extend((int(a), int(b)))
    dist = [-1] * len(pos)
    q = deque(seam)
    for g in seam:
        dist[g] = 0
    while q:
        i = q.popleft()
        if dist[i] >= 4:
            continue
        for j in adj[i]:
            if dist[j] < 0:
                dist[j] = dist[i] + 1
                q.append(j)
    for ring in range(1, 5):
        t = 0.72 * (1.0 - (ring - 1) / 4.0)
        for i in range(len(pos)):
            if dist[i] != ring:
                continue
            acc = _weight_dict(bones[i], wgts[i])
            pulled = {}
            n = 0
            for j in adj[i]:
                if dist[j] < 0 or dist[j] >= ring:
                    continue
                n += 1
                for bone, w in _weight_dict(bones[j], wgts[j]).items():
                    pulled[bone] = pulled.get(bone, 0.0) + w
            if n == 0:
                continue
            pulled = {b: w / n for b, w in pulled.items()}
            bones[i], wgts[i] = _store_weight_dict(_blend_weight_dicts(acc, pulled, t))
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


def flatten_neck_seam_ring(pos, nrm, tris, seams, body):
    """Put the graft's neck seam loop on ONE horizontal plane (same Y for every ring vert).

    The seam ring follows the native neck-collar rim, which climbs the sides of the neck, so
    the added ring reads as a curved "collar" instead of a flat cut.  Snap the loop to a given
    plane and relax the first few rings below it so the neck stays continuous.
    """
    neck = [(int(g), int(r)) for g, r in seams if pos[int(g), 1] > 1.22]
    if len(neck) < 8:
        print("flatten neck seam: no neck seam found")
        return pos, nrm
    ring = [g for g, _ in neck]
    ys = []
    for g, r in neck:
        if 0 <= r < len(body["vt_point"]):
            ys.append(float(body["pos"][int(body["vt_point"][r]), 1]))
    if not ys:
        ys = [float(pos[g, 1]) for g in ring]
    y_cut = float(np.mean(ys))
    out = pos.copy()
    for g in ring:
        out[g, 1] = y_cut
    # Relax the next few rings below so the neck surface climbs smoothly to the cut.
    adj = [[] for _ in range(len(pos))]
    for a, b, c in tris:
        adj[int(a)].extend((int(b), int(c)))
        adj[int(b)].extend((int(a), int(c)))
        adj[int(c)].extend((int(a), int(b)))
    locked = set(ring)
    # BFS rings from seam
    dist = [-1] * len(pos)
    q = deque()
    for g in ring:
        dist[g] = 0
        q.append(g)
    while q:
        i = q.popleft()
        if dist[i] >= 5:
            continue
        for j in adj[i]:
            if dist[j] < 0:
                dist[j] = dist[i] + 1
                q.append(j)
    for it in range(8):
        nxt = out.copy()
        for i in range(len(pos)):
            if i in locked:
                continue
            d = dist[i]
            if d < 1 or d > 5:
                continue
            if abs(float(out[i, 1]) - y_cut) > 0.05:
                continue
            w = 0.35 * (1.0 - (d - 1) / 5.0)
            acc = np.zeros(3)
            n = 0
            for j in adj[i]:
                if dist[j] == 0 or (0 < dist[j] < d):
                    acc += out[j]
                    n += 1
            if n:
                nxt[i] = out[i] * (1 - w) + (acc / n) * w
            # pull the ring's neighbours' Y toward the plane a bit
            if abs(float(nxt[i, 1]) - y_cut) < 0.03:
                nxt[i, 1] = float(out[i, 1]) * (1 - w) + y_cut * w
        out = nxt
    print(f"flat neck seam y_cut={y_cut:.4f} ring={len(ring)}")
    return out, nrm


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
    # Horizontal neck cut plane.  The runtime flattens the native neck rim to this Y too,
    # so the seam is a straight horizontal line (rest space, metres).
    neck = [(int(g), int(r)) for g, r in seams if pos[int(g), 1] > 1.22]
    y_list = []
    for g, r in neck:
        if 0 <= r < len(body["vt_point"]):
            y_list.append(float(body["pos"][int(body["vt_point"][r]), 1]))
    y_cut = float(np.mean(y_list)) if y_list else 0.0
    text.append(f"#define ROBIN_BB_NECK_CUT_Y {y_cut:.6f}f")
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


def _edge_table(tris):
    edge = defaultdict(list)
    for ti, (a, b, c) in enumerate(tris):
        for u, v in ((int(a), int(b)), (int(b), int(c)), (int(c), int(a))):
            e = (u, v) if u < v else (v, u)
            edge[e].append(ti)
    return edge


def weld_near_vertices(pos, nrm, uv, bones, wgts, tris, seams, eps=0.00018):
    """Merge vertices closer than eps. Shoulder relaxation and hole caps left
    coincident copies that skin apart and open the deltoid and groin."""
    bones = np.asarray(bones)
    wgts = np.asarray(wgts, np.float32)
    parent = np.arange(len(pos), dtype=np.int32)
    seam_of = {int(g): int(r) for g, r in seams}

    def find(x):
        while parent[x] != x:
            parent[x] = parent[parent[x]]
            x = int(parent[x])
        return x

    cell = eps
    grid = defaultdict(list)
    for i, p in enumerate(pos):
        grid[(int(math.floor(p[0] / cell)), int(math.floor(p[1] / cell)), int(math.floor(p[2] / cell)))].append(i)
    merged = 0
    for i, p in enumerate(pos):
        cx, cy, cz = int(math.floor(p[0] / cell)), int(math.floor(p[1] / cell)), int(math.floor(p[2] / cell))
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                for dz in (-1, 0, 1):
                    for j in grid.get((cx + dx, cy + dy, cz + dz), []):
                        if j <= i:
                            continue
                        if float(np.linalg.norm(pos[j] - p)) > eps:
                            continue
                        # Never weld a pinned seam vertex. Collapsing the neck or ankle
                        # ring opens the native join even when both copies share a target.
                        if i in seam_of or j in seam_of:
                            continue
                        ri, rj = find(i), find(j)
                        if ri == rj:
                            continue
                        # The groin cleft walls sit closer than the weld epsilon.
                        # Gluing them makes midline edges non-manifold.
                        if (
                            abs(float(p[0])) < 0.025 and abs(float(pos[j, 0])) < 0.025
                            and 0.80 < float(p[1]) < 0.92 and 0.80 < float(pos[j, 1]) < 0.92
                        ):
                            continue
                        parent[rj] = ri
                        merged += 1
    if merged == 0:
        print("near-vertex weld merged=0")
        return pos, nrm, uv, bones, wgts, tris, seams

    groups = defaultdict(list)
    for i in range(len(pos)):
        groups[find(i)].append(i)
    remap = np.empty(len(pos), np.int32)
    pos2, nrm2, uv2, bones2, wgts2 = [], [], [], [], []
    for members in groups.values():
        remap[members] = len(pos2)
        pos2.append(np.mean(pos[members], axis=0))
        nn = np.mean(nrm[members], axis=0)
        nl = float(np.linalg.norm(nn))
        nrm2.append(nn / nl if nl > 1e-8 else nn)
        uv2.append(np.mean(uv[members], axis=0))
        acc = defaultdict(float)
        for i in members:
            for k in range(4):
                acc[int(bones[i, k])] += float(wgts[i, k])
        items = sorted(acc.items(), key=lambda kv: -kv[1])[:4]
        s = sum(w for _, w in items) or 1.0
        bb = np.zeros(4, np.int16)
        ww = np.zeros(4, np.float32)
        for k, (b, w) in enumerate(items):
            bb[k] = b
            ww[k] = w / s
        bones2.append(bb)
        wgts2.append(ww)
    tris2 = []
    seen = set()
    for a, b, c in tris:
        t = (int(remap[int(a)]), int(remap[int(b)]), int(remap[int(c)]))
        if t[0] == t[1] or t[1] == t[2] or t[2] == t[0]:
            continue
        key = tuple(sorted(t))
        if key in seen:
            continue
        seen.add(key)
        tris2.append(t)
    seams2 = []
    seam_seen = set()
    for g, r in seams:
        ng = int(remap[int(g)])
        if ng in seam_seen:
            continue
        seam_seen.add(ng)
        seams2.append((ng, int(r)))
    print(f"near-vertex weld merged={merged} verts {len(pos)} -> {len(pos2)} tris {len(tris)} -> {len(tris2)}")
    return (
        np.asarray(pos2, np.float32),
        np.asarray(nrm2, np.float32),
        np.asarray(uv2, np.float32),
        np.asarray(bones2, np.int16),
        np.asarray(wgts2, np.float32),
        np.asarray(tris2, np.int32),
        seams2,
    )


def orient_outward(pos, tris):
    """Make shared edges oppose, then flip the shell if the chest faces -Z."""
    tris = np.asarray(tris, np.int32).copy()
    edge_tris = defaultdict(list)
    for ti, (a, b, c) in enumerate(tris):
        for u, v in ((int(a), int(b)), (int(b), int(c)), (int(c), int(a))):
            e = (u, v) if u < v else (v, u)
            edge_tris[e].append(ti)
    adj = [[] for _ in range(len(tris))]
    for owners in edge_tris.values():
        if len(owners) != 2:
            continue
        adj[owners[0]].append(owners[1])
        adj[owners[1]].append(owners[0])

    def directed(ti):
        a, b, c = (int(x) for x in tris[ti])
        return {(a, b), (b, c), (c, a)}

    seen = np.zeros(len(tris), dtype=bool)
    flipped = 0
    for start in range(len(tris)):
        if seen[start]:
            continue
        seen[start] = True
        q = deque([start])
        while q:
            ti = q.popleft()
            have = directed(ti)
            for nb in adj[ti]:
                if seen[nb]:
                    continue
                # Consistent winding uses the shared edge in opposite directions.
                if directed(nb) & have:
                    tris[nb] = tris[nb][[0, 2, 1]]
                    flipped += 1
                seen[nb] = True
                q.append(nb)
    chest = []
    for a, b, c in tris:
        p = (pos[a] + pos[b] + pos[c]) / 3.0
        if 1.12 < p[1] < 1.22 and abs(p[0]) < 0.08 and p[2] > 0.04:
            n = np.cross(pos[b] - pos[a], pos[c] - pos[a])
            chest.append(float(n[2]))
    if chest and float(np.mean(chest)) < 0.0:
        tris = tris[:, [0, 2, 1]]
        flipped += len(tris)
        print("oriented shell so chest faces +Z")
    print(f"oriented triangles flipped={flipped}")
    return tris


def drop_nonmanifold_slivers(pos, tris):
    """Remove the smallest face on any edge shared by more than two triangles.

    The 1.51 groin cleft has micron slivers on the midline. Welding coincident
    UV splits makes those slivers a third face, and deleting a real wall opens a crack.
    """
    tris = [tuple(map(int, t)) for t in tris]
    dropped = 0
    for _ in range(8):
        edge = _edge_table(tris)
        kill = set()
        for owners in edge.values():
            if len(owners) <= 2:
                continue
            def area(ti):
                a, b, c = tris[ti]
                return float(np.linalg.norm(np.cross(pos[b] - pos[a], pos[c] - pos[a])))
            kill.add(min(owners, key=area))
        if not kill:
            break
        tris = [t for i, t in enumerate(tris) if i not in kill]
        dropped += len(kill)
    print(f"dropped nonmanifold slivers={dropped}")
    return np.asarray(tris, np.int32)


def drop_nonmanifold_faces(pos, tris):
    """Keep the two best faces on an edge used more than twice."""
    tris = [tuple(map(int, t)) for t in tris]
    changed = True
    dropped = 0
    while changed:
        changed = False
        edge = _edge_table(tris)
        bad = [e for e, owners in edge.items() if len(owners) > 2]
        if not bad:
            break
        # Drop the face whose normal disagrees most with the others on that edge.
        kill = set()
        for e in bad:
            owners = edge[e]
            print(f"  nonmanifold edge {e} faces={len(owners)} pos={pos[e[0]]} {pos[e[1]]}")
            normals = []
            for ti in owners:
                a, b, c = tris[ti]
                n = np.cross(pos[b] - pos[a], pos[c] - pos[a])
                ln = float(np.linalg.norm(n))
                normals.append(n / ln if ln > 1e-12 else n)
            best = None
            best_score = -1e9
            for i in range(len(owners)):
                for j in range(i + 1, len(owners)):
                    score = float(np.dot(normals[i], normals[j]))
                    if score > best_score:
                        best_score = score
                        best = (i, j)
            keep = {owners[best[0]], owners[best[1]]} if best else set(owners[:2])
            for ti in owners:
                if ti not in keep:
                    kill.add(ti)
        if kill:
            tris = [t for i, t in enumerate(tris) if i not in kill]
            dropped += len(kill)
            changed = True
    print(f"dropped nonmanifold faces={dropped}")
    return np.asarray(tris, np.int32)


def fill_nonseam_holes(pos, nrm, uv, bones, wgts, tris):
    """Cap every open loop that is not the neck or an ankle weld."""
    loops = ordered_boundary_cycles(tris)
    pos_l = [p.copy() for p in pos]
    nrm_l = [n.copy() for n in nrm]
    uv_l = [u.copy() for u in uv]
    bones_l = [list(map(int, b)) for b in bones]
    wgts_l = [list(map(float, w)) for w in wgts]
    tris_l = [tuple(map(int, t)) for t in tris]
    filled = 0
    kept = 0
    for loop in loops:
        pts = pos[loop]
        y0, y1 = float(pts[:, 1].min()), float(pts[:, 1].max())
        xspan = float(pts[:, 0].max() - pts[:, 0].min())
        cx = float(pts[:, 0].mean())
        if y1 < 0.230 and abs(cx) > 0.04 and xspan > 0.015:
            kept += 1
            continue
        if y0 > 1.22 and xspan > 0.04:
            kept += 1
            continue
        if len(loop) < 3:
            continue
        cpos = np.mean(pos[loop], axis=0)
        cnrm = np.mean(nrm[loop], axis=0)
        nl = float(np.linalg.norm(cnrm))
        cnrm = cnrm / nl if nl > 1e-6 else np.array([0.0, 1.0, 0.0], np.float32)
        acc = defaultdict(float)
        for i in loop:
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
        uv_l.append(np.mean(uv[loop], axis=0).astype(np.float32))
        bones_l.append(cb)
        wgts_l.append(cw)
        for i in range(len(loop)):
            tris_l.append((loop[i], loop[(i + 1) % len(loop)], ci))
        filled += 1
    print(f"filled non-seam holes={filled} kept seam loops={kept} scanned={len(loops)}")
    return (
        np.asarray(pos_l, np.float32),
        np.asarray(nrm_l, np.float32),
        np.asarray(uv_l, np.float32),
        np.asarray(bones_l, np.int16),
        np.asarray(wgts_l, np.float32),
        np.asarray(tris_l, np.int32),
    )


def assert_seam_manifold(pos, tris, seams):
    """Fail the bake unless every open edge belongs to the neck or ankle loops."""
    edge = _edge_table(tris)
    open_edges = [e for e, owners in edge.items() if len(owners) == 1]
    nonman = [e for e, owners in edge.items() if len(owners) > 2]
    seam = {int(g) for g, _ in seams}
    bad = []
    for u, v in open_edges:
        pu, pv = pos[u], pos[v]
        neck = pu[1] > 1.22 and pv[1] > 1.22 and abs(pu[0]) < 0.14 and abs(pv[0]) < 0.14
        ankle = pu[1] < 0.24 and pv[1] < 0.24 and abs(pu[0]) > 0.03 and abs(pv[0]) > 0.03
        cover = pu[1] > 1.330 and pv[1] > 1.330 and abs(pu[0]) < 0.06 and abs(pv[0]) < 0.06
        if cover:
            continue
        if not (neck or ankle) or u not in seam or v not in seam:
            bad.append((u, v, pu, pv))
    deg = 0
    for a, b, c in tris:
        if a == b or b == c or c == a:
            deg += 1
            continue
        area = float(np.linalg.norm(np.cross(pos[b] - pos[a], pos[c] - pos[a])))
        if area < 1e-12:
            deg += 1
    border = set()
    adjb = defaultdict(list)
    for u, v in open_edges:
        border.add(u)
        border.add(v)
        adjb[u].append(v)
        adjb[v].append(u)
    branched = [i for i in border if len(adjb[i]) != 2]
    print(
        f"manifold open={len(open_edges)} nonseam_or_unseamed={len(bad)} "
        f"nonmanifold={len(nonman)} degenerate={deg} seams={len(seam)} "
        f"border={len(border)} branched={len(branched)} loops={len(ordered_boundary_cycles(tris))}"
    )
    for i in branched[:12]:
        print("  branched", i, pos[i], "deg", len(adjb[i]))
    if bad or nonman or deg:
        for row in bad[:8]:
            print("  bad open edge", row[0], row[1], row[2], row[3])
        np.savez("/tmp/bare_fail.npz", pos=pos, tris=tris, seams=np.array(seams, np.int32))
        raise SystemExit("bare-body mesh is not a seam-only manifold")
    return len(open_edges)


def strip_breast_arm_weights(pos, bones, wgts, body):
    """Breasts must follow chest bones. Clavicle bleed is what spikes a nipple when the arm rises."""
    arm = set()
    for name in (
        "Bip001 L Clavicle", "Bip001 R Clavicle",
        "Bip001 L UpperArm", "Bip001 R UpperArm",
        "Skn_L_UpArm_Twist01", "Skn_L_UpArm_Twist02",
        "Skn_R_UpArm_Twist01", "Skn_R_UpArm_Twist02",
        "Skn_L_Clavicle_A", "Skn_R_Clavicle_A",
        "Skn_L_Clavicle_C", "Skn_R_Clavicle_C",
        "Bip001 L Forearm", "Bip001 R Forearm",
    ):
        bi = find_bone(body, name)
        if bi >= 0:
            arm.add(bi)
    chest_l = find_bone(body, "Skn_L_Chest")
    chest_r = find_bone(body, "Skn_R_Chest")
    stripped = 0
    for i, p in enumerate(pos):
        if not (1.08 < p[1] < 1.24 and abs(p[0]) < 0.105 and p[2] > 0.025):
            continue
        acc = _weight_dict(bones[i], wgts[i])
        moved = 0.0
        for b in list(acc):
            if b in arm:
                moved += acc.pop(b)
        if moved <= 1e-5:
            continue
        chest = chest_l if p[0] >= 0.0 else chest_r
        acc[chest] = acc.get(chest, 0.0) + moved
        bones[i], wgts[i] = _store_weight_dict(acc)
        stripped += 1
    print(f"stripped arm weights from breast verts={stripped}")
    return bones, wgts


def diffuse_joint_weights(pos, bones, wgts, tris, seams, passes=10):
    """Laplacian weight diffusion across shoulders, armpits, neck, waist, and hips."""
    adj = [[] for _ in range(len(pos))]
    for a, b, c in tris:
        adj[int(a)].extend((int(b), int(c)))
        adj[int(b)].extend((int(a), int(c)))
        adj[int(c)].extend((int(a), int(b)))
    locked = {int(g) for g, _ in seams}
    mask = np.zeros(len(pos), dtype=bool)
    for i, p in enumerate(pos):
        shoulder = 1.08 < p[1] < 1.32 and abs(p[0]) > 0.035
        neck = p[1] > 1.22 and abs(p[0]) < 0.10
        waist = 0.78 < p[1] < 1.02 and abs(p[0]) < 0.16
        if shoulder or neck or waist:
            mask[i] = True
    for _ in range(passes):
        nxt_b = bones.copy()
        nxt_w = wgts.copy()
        for i in np.where(mask)[0]:
            if i in locked or not adj[i]:
                continue
            acc = defaultdict(float)
            n = 0
            for j in adj[i]:
                n += 1
                for b, w in _weight_dict(bones[j], wgts[j]).items():
                    acc[b] += w
            if n == 0:
                continue
            avg = {b: w / n for b, w in acc.items()}
            blended = _blend_weight_dicts(_weight_dict(bones[i], wgts[i]), avg, 0.45)
            nxt_b[i], nxt_w[i] = _store_weight_dict(blended)
        bones, wgts = nxt_b, nxt_w
    print(f"diffused joint weights verts={int(mask.sum())} passes={passes}")
    return bones, wgts


def smooth_region_normals(pos, nrm, tris):
    """Average area-weighted normals across chest, groin, armpit, shoulder, and neck."""
    adj = [[] for _ in range(len(pos))]
    for a, b, c in tris:
        adj[int(a)].extend((int(b), int(c)))
        adj[int(b)].extend((int(a), int(c)))
        adj[int(c)].extend((int(a), int(b)))
    out = nrm.copy()
    for _ in range(4):
        nxt = out.copy()
        for i, p in enumerate(pos):
            region = (
                (1.08 < p[1] < 1.24 and abs(p[0]) < 0.11)
                or (0.80 < p[1] < 0.92 and abs(p[0]) < 0.08)
                or (1.10 < p[1] < 1.32 and abs(p[0]) > 0.04)
                or (p[1] > 1.24 and abs(p[0]) < 0.12)
            )
            if not region or not adj[i]:
                continue
            avg = out[i] + np.mean(out[adj[i]], axis=0)
            ln = float(np.linalg.norm(avg))
            if ln > 1e-8:
                nxt[i] = avg / ln
        out = nxt
    return out


def weld_coincident_seams(pos, nrm, uv, bones, wgts, tris, seams, eps=1e-7):
    """Merge seam vertices that the native snap placed on the same point."""
    seam_ids = sorted({int(g) for g, _ in seams})
    parent = {i: i for i in seam_ids}

    def find(x):
        while parent[x] != x:
            parent[x] = parent[parent[x]]
            x = parent[x]
        return x

    merged = 0
    for a in range(len(seam_ids)):
        for b in range(a + 1, len(seam_ids)):
            i, j = seam_ids[a], seam_ids[b]
            if float(np.linalg.norm(pos[i] - pos[j])) > eps:
                continue
            ri, rj = find(i), find(j)
            if ri != rj:
                parent[rj] = ri
                merged += 1
    if merged == 0:
        print("coincident seam weld merged=0")
        return pos, nrm, uv, bones, wgts, tris, seams
    remap = np.arange(len(pos), dtype=np.int32)
    drop = set()
    groups = defaultdict(list)
    for i in seam_ids:
        groups[find(i)].append(i)
    for members in groups.values():
        root = members[0]
        for i in members[1:]:
            remap[i] = root
            drop.add(i)
    keep = [i for i in range(len(pos)) if i not in drop]
    compact = {old: new for new, old in enumerate(keep)}
    pos2 = pos[keep]
    nrm2 = nrm[keep]
    uv2 = uv[keep]
    bones2 = np.asarray(bones)[keep]
    wgts2 = np.asarray(wgts)[keep]
    tris2 = []
    seen = set()
    for a, b, c in tris:
        t = (compact[int(remap[int(a)])], compact[int(remap[int(b)])], compact[int(remap[int(c)])])
        if t[0] == t[1] or t[1] == t[2] or t[2] == t[0]:
            continue
        key = tuple(sorted(t))
        if key in seen:
            continue
        seen.add(key)
        tris2.append(t)
    robin_of = {int(g): int(r) for g, r in seams}
    seams2 = []
    seam_seen = set()
    for g, r in seams:
        ng = compact[int(remap[int(g)])]
        if ng in seam_seen:
            continue
        seam_seen.add(ng)
        seams2.append((ng, int(robin_of.get(int(g), r))))
    print(f"coincident seam weld merged={merged} verts {len(pos)} -> {len(pos2)} tris {len(tris)} -> {len(tris2)}")
    return pos2, nrm2, uv2, bones2, wgts2, np.asarray(tris2, np.int32), seams2


def cover_seam_loops(pos, tris, seams, body, tex):
    """Every neck and ankle boundary vertex must own a native weld target."""
    pt_to_vt = {}
    for v, p in enumerate(body["vt_point"]):
        pt_to_vt.setdefault(int(p), v)
    ankle_l, ankle_r = bare_foot_ankle_targets(body)
    for p, vt in ankle_l + ankle_r:
        pt_to_vt[int(p)] = int(vt)
    keep_ids = np.where(np.ones(len(body["pos"]), dtype=bool))[0]
    # Leftover neck border verts weld to the native collar rim, not an arbitrary
    # point inside the hidden neck band.
    neck_native = native_neck_rim_points(body, tex)
    targets = {
        "neck": neck_native,
        "L": [int(p) for p, _vt in ankle_l],
        "R": [int(p) for p, _vt in ankle_r],
    }
    border = boundary_vertex_set(tris)
    have = {int(g) for g, _ in seams}
    added = 0
    for gi in sorted(border):
        p = pos[gi]
        if p[1] > 1.22 and abs(p[0]) < 0.14:
            pool = targets["neck"]
        else:
            continue
        if not pool:
            continue
        best = min(pool, key=lambda nid: float(np.linalg.norm(body["pos"][nid] - p)))
        # A neck border vertex that is already more than 2.5 cm from the collar
        # is a shoulder edge, not a weld target. Pulling it onto the neck tore
        # the trapezius.
        if pool is targets["neck"] and float(np.linalg.norm(body["pos"][best] - p)) > 0.050:
            continue
        vt = pt_to_vt.get(int(best))
        if vt is None:
            continue
        pos[gi] = body["pos"][best]
        if gi not in have:
            seams.append((gi, int(vt)))
            have.add(gi)
            added += 1
    print(f"covered seam boundary verts added={added} total={len(have)} border={len(border)}")
    del keep_ids
    return pos, seams



def strip_cloth_bone_weights(pos, bones, wgts, body):
    """Move graft weights off clothing bones (sleeve/skirt/tape/glove...) to skin bones.

    The 1.51 body is bare skin, but its weights were sampled from robin.pack's dressed
    mesh.  Skn_L_SleeveUA_01 etc. drive cloth that gets hidden when the clothes are
    removed, so any skin vertex left on a cloth bone tears away from the body.
    """
    tc = _os.environ.get("ROBIN_CLOTH_TAGS", "Sleeve,Skirt,Tape,Glove,Cuff,Ribbon,Bow,Bag,Frill")
    tags = [t.strip() for t in tc.split(",") if t.strip()]
    cloth = set()
    for i, nm in enumerate(body["names"]):
        if any(t in nm for t in tags):
            cloth.add(i)
    if not cloth:
        return bones, wgts
    # Candidate fallback: nearest "clean" bone by rest head distance, preferring
    # the same side and a skin-ish name.
    skin_ok = set()
    for i, nm in enumerate(body["names"]):
        if i in cloth:
            continue
        if any(k in nm for k in ("Twist", "UpperArm", "Forearm", "ForeArm", "Hand", "Finger",
                                 "Clavicle", "Spine", "Chest", "Neck", "Head", "Pelvis",
                                 "Thigh", "Calf", "Foot", "Shin", "Toe")):
            if "Sleeve" in nm or "Skirt" in nm or "Tape" in nm:
                continue
            skin_ok.add(i)
    heads = body["heads"]
    cleaned = 0
    for i in range(len(pos)):
        acc = _weight_dict(bones[i], wgts[i])
        moved = 0.0
        for b in list(acc):
            if b in cloth:
                moved += acc.pop(b)
        if moved <= 1e-5:
            continue
        if not acc:
            # No clean weight left: fall back to the nearest clean bone.
            p = pos[i]
            best = min(skin_ok, key=lambda b: float(np.linalg.norm(heads[b] - p))) if skin_ok else 0
            acc = {best: 1.0}
        else:
            # Split the removed weight across the surviving bones proportionally.
            total = sum(acc.values())
            if total <= 1e-6:
                best = min(skin_ok, key=lambda b: float(np.linalg.norm(heads[b] - pos[i]))) if skin_ok else 0
                acc = {best: 1.0}
            else:
                for b in list(acc):
                    acc[b] += moved * acc[b] / total
        bones[i], wgts[i] = _store_weight_dict(acc)
        cleaned += 1
    print(f"stripped cloth bone weights verts={cleaned} cloth_bones={len(cloth)}")
    return bones, wgts


def smooth_weight_discontinuities(pos, bones, wgts, tris, iterations=6, alpha=0.55, min_jump=0.12):
    """Diffuse weight jumps across the whole mesh so idle/shoulder poses cannot tear.

    A vertex pair sharing an edge should not differ by >~0.7 in one bone's weight;
    Laplacian smoothing over all edges removes those cliffs.
    """
    adj = [[] for _ in range(len(pos))]
    for a, b, c in tris:
        adj[int(a)].extend((int(b), int(c)))
        adj[int(b)].extend((int(a), int(c)))
        adj[int(c)].extend((int(a), int(b)))
    # Only process vertices that actually sit on a big-jump edge, to keep it local.
    hot = set()
    for a, b, c in tris:
        for u, v in ((int(a), int(b)), (int(b), int(c)), (int(c), int(a))):
            du = _weight_dict(bones[u], wgts[u])
            dv = _weight_dict(bones[v], wgts[v])
            for k in set(du) | set(dv):
                if abs(du.get(k, 0.0) - dv.get(k, 0.0)) > min_jump:
                    hot.add(u); hot.add(v)
                    break
    if not hot:
        print("no weight discontinuities to smooth")
        return bones, wgts
    hot = np.array(sorted(hot), dtype=int)
    for it in range(iterations):
        nb = bones.copy(); nw = wgts.copy()
        for i in hot:
            if not adj[i]:
                continue
            acc = defaultdict(float)
            for j in adj[i]:
                for b, w in _weight_dict(bones[j], wgts[j]).items():
                    acc[b] += w
            if not acc:
                continue
            n = len(adj[i])
            avg = {b: w / n for b, w in acc.items()}
            cur = _weight_dict(bones[i], wgts[i])
            blended = _blend_weight_dicts(cur, avg, alpha)
            nb[i], nw[i] = _store_weight_dict(blended)
        bones, wgts = nb, nw
    print(f"smooth weight discontinuities verts={len(hot)} iters={iterations}")
    return bones, wgts


def weld_short_edges_to_weights(pos, bones, wgts, tris, eps=0.0010):
    """Merge ultra-short edges (<eps) so weighted skinning cannot stretch them 20x+.

    These come from the 1.51 donor's dense micro-triangles, scaled down to Robin's
    rest space.  Their vertices share the same bone set but differ in blend weights,
    so any rotation of the chest_jiggle/twist bones splits the pair by centimetres.
    Merging to one vertex with the averaged weights removes the crack completely.
    """
    n = len(pos)
    parent = list(range(n))

    def find(x):
        while parent[x] != x:
            parent[x] = parent[parent[x]]
            x = parent[x]
        return x

    for a, b, c in tris:
        for u, v in ((int(a), int(b)), (int(b), int(c)), (int(c), int(a))):
            if np.linalg.norm(pos[u] - pos[v]) < eps:
                ru, rv = find(u), find(v)
                if ru != rv:
                    parent[rv] = ru
    groups = defaultdict(list)
    for i in range(n):
        groups[find(i)].append(i)
    if all(len(g) == 1 for g in groups.values()):
        print("no ultra-short edges to weld")
        return pos, bones, wgts, tris
    remap = np.zeros(n, dtype=np.int32)
    new_pos = []; new_b = []; new_w = []
    for root, members in groups.items():
        rep = len(new_pos)
        for m in members:
            remap[m] = rep
        new_pos.append(pos[members].mean(axis=0).astype(np.float32))
        acc = defaultdict(float)
        for m in members:
            for b, w in _weight_dict(bones[m], wgts[m]).items():
                acc[b] += w / len(members)
        if not acc:
            acc = {int(bones[members[0], 0]): 1.0}
        bb, ww = _store_weight_dict(acc)
        new_b.append(bb); new_w.append(ww)
    tris = np.asarray([(int(remap[a]), int(remap[b]), int(remap[c])) for a, b, c in tris], np.int32)
    tris = tris[(tris[:, 0] != tris[:, 1]) & (tris[:, 1] != tris[:, 2]) & (tris[:, 0] != tris[:, 2])]
    print(f"welded ultra-short edges merged={n - len(new_pos)} verts {n} -> {len(new_pos)} tris -> {len(tris)}")
    return np.asarray(new_pos, np.float32), np.asarray(new_b), np.asarray(new_w, np.float32), tris, remap


def finalize_manifold(pos, nrm, uv, bones, wgts, tris, seams, body, keep_pts, tex):
    pos, nrm, uv, bones, wgts, tris, seams = weld_near_vertices(pos, nrm, uv, bones, wgts, tris, seams)
    tris = drop_nonmanifold_slivers(pos, tris)
    tris = drop_nonmanifold_faces(pos, tris)
    pos, nrm, uv, bones, wgts, tris = fill_nonseam_holes(pos, nrm, uv, bones, wgts, tris)
    tris = orient_outward(pos, tris)
    # Welding can pull a seam vertex off the native ring. Snap the recorded pairs back.
    pt_to_vt = {}
    for v, p in enumerate(body["vt_point"]):
        pt_to_vt.setdefault(int(p), v)
    for gi, rv in seams:
        # rv is a Body_1 vertex id. Rest position lives on the welded point.
        if 0 <= rv < len(body["vt_point"]):
            pos[gi] = body["pos"][int(body["vt_point"][rv])]
    nrm = rebuild_normals(pos, tris)
    nrm = smooth_region_normals(pos, nrm, tris)
    bones, wgts = strip_breast_arm_weights(pos, bones, wgts, body)
    bones, wgts = diffuse_joint_weights(pos, bones, wgts, tris, seams)
    bones, wgts = strip_breast_arm_weights(pos, bones, wgts, body)
    bones, wgts = transfer_upper_arm_weights(pos, bones, wgts, body)
    bones, wgts = transfer_neck_weights(pos, bones, wgts, body)
    bones, wgts = match_seam_weights(pos, bones, wgts, seams, body, tris)
    # Seam snap can recreate a short edge. Weld once more, then reassert.
    pos, nrm, uv, bones, wgts, tris, seams = weld_near_vertices(pos, nrm, uv, bones, wgts, tris, seams, eps=0.00012)
    tris = drop_nonmanifold_slivers(pos, tris)
    tris = drop_nonmanifold_faces(pos, tris)
    pos, nrm, uv, bones, wgts, tris = fill_nonseam_holes(pos, nrm, uv, bones, wgts, tris)
    tris = orient_outward(pos, tris)
    pos, seams = cover_seam_loops(pos, tris, seams, body, tex)
    # Seam snap can place two ring verts on one native point. Weld those copies
    # so the zero-area triangles disappear without opening the loop.
    pos, nrm, uv, bones, wgts, tris, seams = weld_coincident_seams(pos, nrm, uv, bones, wgts, tris, seams)
    nrm = rebuild_normals(pos, tris)
    nrm = smooth_region_normals(pos, nrm, tris)
    locked = {g for g, _ in seams if pos[g, 1] > 1.22}
    pos = fit_neck_to_native(pos, body, tex, locked)
    for gi, rv in seams:
        if gi in locked and 0 <= rv < len(body["vt_point"]):
            pos[gi] = body["pos"][int(body["vt_point"][rv])]
    nrm = rebuild_normals(pos, tris)
    nrm = smooth_region_normals(pos, nrm, tris)
    bones, wgts = transfer_upper_arm_weights(pos, bones, wgts, body)
    bones, wgts = transfer_neck_weights(pos, bones, wgts, body)
    bones, wgts = match_seam_weights(pos, bones, wgts, seams, body, tris)
    # The torn clavicle shelf is no longer kept, so lifting the trapezius onto
    # that shelf would recreate the collar cavity.
    for gi, rv in seams:
        if pos[gi, 1] > 1.22 and 0 <= rv < len(body["vt_point"]):
            pos[gi] = body["pos"][int(body["vt_point"][rv])]
    # close_neck_collar(pos, tris, seams)
    for gi, rv in seams:
        if pos[gi, 1] > 1.22 and 0 <= rv < len(body["vt_point"]):
            pos[gi] = body["pos"][int(body["vt_point"][rv])]
    pos = fill_neck_front_groove(pos, tris, seams)
    # Leave the outer graft neck above the rim. Pushing it down onto the
    # climbing collar puts the open native edge back on the skin.
    # pos = clear_neck_overlap(pos, seams, body, tex)
    nrm = rebuild_normals(pos, tris)
    nrm = smooth_region_normals(pos, nrm, tris)
    bones, wgts = strip_neck_foreign_weights(pos, bones, wgts, body, seams)
    assert_seam_manifold(pos, tris, seams)
    return pos, nrm, uv, bones, wgts, tris, seams


def close_neck_collar(pos, tris, seams):
    """Lift the graft rings under the welded collar so the chest meets the native rim.

    The collar verts sit on the native rim, but the next rings stayed lower.
    The camera then sees a black cavity under the native collar shelf, plus a
    stair-step where that shelf ends on the trapezius.
    """
    seam = [int(g) for g, _ in seams if pos[int(g), 1] > 1.22]
    if len(seam) < 8:
        return pos
    adj = [[] for _ in range(len(pos))]
    for a, b, c in tris:
        adj[int(a)].extend((int(b), int(c)))
        adj[int(b)].extend((int(a), int(c)))
        adj[int(c)].extend((int(a), int(b)))
    ring = [-1] * len(pos)
    q = deque()
    for g in seam:
        ring[g] = 0
        q.append(g)
    while q:
        i = q.popleft()
        if ring[i] >= 6:
            continue
        for j in adj[i]:
            if ring[j] < 0 and pos[j, 1] > 1.18 and abs(float(pos[j, 0])) < 0.12:
                ring[j] = ring[i] + 1
                q.append(j)
    # Spread the collar lift over several rings. Moving only the welded border
    # left a vertical wall and the trapezius stair-steps.
    falloff = {1: 0.48, 2: 0.34, 3: 0.22, 4: 0.12, 5: 0.06, 6: 0.03}
    out = pos.copy()
    moved = 0
    for _ in range(3):
        nxt = out.copy()
        for i in range(len(pos)):
            w = falloff.get(ring[i])
            if not w or not adj[i]:
                continue
            targets = [j for j in adj[i] if ring[j] == ring[i] - 1]
            if not targets:
                continue
            goal = np.mean(out[targets], axis=0)
            nxt[i] = out[i] * (1.0 - w) + goal * w
            moved += 1
        out = nxt
    # Relax the neck and trapezius so the slope stays continuous. Seam verts
    # stay on the native rim.
    locked = set(seam)
    mask = [
        i for i in range(len(pos))
        if i not in locked and 1.235 < float(out[i, 1]) < 1.335 and abs(float(out[i, 0])) < 0.090
    ]
    for _ in range(6):
        nxt = out.copy()
        for i in mask:
            if not adj[i]:
                continue
            avg = np.mean(out[adj[i]], axis=0)
            nxt[i] = out[i] * 0.62 + avg * 0.38
        out = nxt
    print(f"closed neck collar rings verts={moved}")
    return out


def seat_collar_shelf(pos, seams, body, keep_pts):
    """Raise the graft trapezius until it meets the native collar shelf.

    The welded ring follows the native rim, but the shoulder beside that rim
    stayed lower. The camera then sees under the shelf: a black corner cavity
    and a stair-step where the shelf ends.
    """
    locked = {int(g) for g, _ in seams}
    shelf = []
    for p in np.where(keep_pts)[0]:
        x, y, z = (float(body["pos"][p, 0]), float(body["pos"][p, 1]), float(body["pos"][p, 2]))
        if y < 1.246 or y > 1.292:
            continue
        radius = math.hypot(x, z + 0.018)
        if radius < 0.048 or radius > 0.086:
            continue
        shelf.append(int(p))
    if len(shelf) < 8:
        print("collar shelf seat skipped")
        return pos
    shelf_pos = body["pos"][shelf]
    out = pos.copy()
    moved = 0
    for i, p in enumerate(pos):
        if i in locked:
            continue
        if p[1] < 1.225 or p[1] > 1.292 or abs(float(p[0])) > 0.110:
            continue
        radius = math.hypot(float(p[0]), float(p[2]) + 0.018)
        if radius < 0.046 or radius > 0.108:
            continue
        d = np.linalg.norm(shelf_pos - p, axis=1)
        k = int(np.argmin(d))
        dist = float(d[k])
        if dist > 0.022:
            continue
        target = shelf_pos[k]
        # Only close a cavity. A graft point already above the shelf stays put.
        if float(target[1]) <= float(p[1]) + 0.0015 and dist < 0.006:
            continue
        t = 0.82 * max(0.0, 1.0 - dist / 0.022)
        if t <= 0.05:
            continue
        out[i] = p * (1.0 - t) + target * t
        moved += 1
    print(f"seated collar shelf verts={moved} shelf={len(shelf)}")
    return out


def bind_feet_and_toes(pos, bones, wgts, body):
    """Keep the foot on the foot bone and the toes on Toe0.

    Donor toe bones used to inherit the calf, so the idle ankle bend folded
    the toes into each other and the outline filled the gaps with brown.
    """
    moved = 0
    for sign, foot_n, toe_n, calf_n in (
        (1.0, "Bip001 L Foot", "Bip001 L Toe0", "Bip001 L Calf"),
        (-1.0, "Bip001 R Foot", "Bip001 R Toe0", "Bip001 R Calf"),
    ):
        foot = find_bone(body, foot_n)
        toe = find_bone(body, toe_n)
        calf = find_bone(body, calf_n)
        if foot < 0 or toe < 0:
            continue
        toe_z = float(body["heads"][toe, 2])
        for i, p in enumerate(pos):
            if p[0] * sign < 0.02 or p[1] > 0.150 or abs(float(p[0])) > 0.20:
                continue
            t = 1.0 if p[1] <= 0.095 else (0.150 - float(p[1])) / 0.055
            t = max(0.0, min(1.0, t))
            t = t * t * (3.0 - 2.0 * t)
            toe_w = 0.0
            if p[2] > toe_z - 0.018 and p[1] < 0.055:
                toe_w = min(1.0, max(0.0, (float(p[2]) - (toe_z - 0.018)) / 0.028))
                if p[1] > 0.032:
                    toe_w *= max(0.0, (0.055 - float(p[1])) / 0.023)
            target = {foot: 1.0 - toe_w, toe: toe_w}
            cur = _weight_dict(bones[i], wgts[i])
            if calf >= 0:
                cur.pop(calf, None)
            bones[i], wgts[i] = _store_weight_dict(_blend_weight_dicts(cur, target, t))
            moved += 1
    print(f"bound foot/toe verts={moved}")
    return bones, wgts


def slice_neck_plane(pos, nrm, uv, bones, wgts, tris, y_cut):
    """Clip the graft to y <= y_cut and leave one horizontal neck ring."""
    pos = np.asarray(pos, np.float32)
    nrm = np.asarray(nrm, np.float32)
    uv = np.asarray(uv, np.float32)
    bones = np.asarray(bones)
    wgts = np.asarray(wgts, np.float32)
    new_pos, new_nrm, new_uv, new_b, new_w = [], [], [], [], []
    remap_edge = {}

    def emit_cross(i, j):
        key = (i, j) if i < j else (j, i)
        if key in remap_edge:
            return remap_edge[key]
        a, b = key
        ya, yb = float(pos[a, 1]), float(pos[b, 1])
        t = 0.0 if abs(yb - ya) < 1e-8 else (y_cut - ya) / (yb - ya)
        t = max(0.0, min(1.0, t))
        p = pos[a] * (1.0 - t) + pos[b] * t
        p[1] = y_cut
        n = nrm[a] * (1.0 - t) + nrm[b] * t
        ln = float(np.linalg.norm(n))
        n = n / ln if ln > 1e-8 else nrm[a]
        acc = defaultdict(float)
        for src, wsrc in ((a, 1.0 - t), (b, t)):
            for k in range(4):
                acc[int(bones[src, k])] += float(wgts[src, k]) * wsrc
        bb, ww = _store_weight_dict(acc)
        idx = len(pos) + len(new_pos)
        new_pos.append(p.astype(np.float32))
        new_nrm.append(np.asarray(n, np.float32))
        new_uv.append((uv[a] * (1.0 - t) + uv[b] * t).astype(np.float32))
        new_b.append(bb)
        new_w.append(ww)
        remap_edge[key] = idx
        return idx

    out_tris = []
    for a, b, c in tris:
        ids = [int(a), int(b), int(c)]
        below = [float(pos[i, 1]) <= y_cut + 1e-5 for i in ids]
        if all(below):
            out_tris.append(tuple(ids))
            continue
        if not any(below):
            continue
        poly = []
        for k in range(3):
            i, j = ids[k], ids[(k + 1) % 3]
            if below[k]:
                poly.append(i)
            if below[k] != below[(k + 1) % 3]:
                poly.append(emit_cross(i, j))
        for k in range(1, len(poly) - 1):
            tri = (poly[0], poly[k], poly[k + 1])
            if tri[0] != tri[1] and tri[1] != tri[2] and tri[2] != tri[0]:
                out_tris.append(tri)
    if new_pos:
        pos = np.vstack([pos, np.asarray(new_pos, np.float32)])
        nrm = np.vstack([nrm, np.asarray(new_nrm, np.float32)])
        uv = np.vstack([uv, np.asarray(new_uv, np.float32)])
        bones = np.vstack([bones, np.asarray(new_b)])
        wgts = np.vstack([wgts, np.asarray(new_w, np.float32)])
    used = sorted({i for tri in out_tris for i in tri})
    compact = {old: n for n, old in enumerate(used)}
    tris = np.asarray([(compact[a], compact[b], compact[c]) for a, b, c in out_tris], np.int32)
    print(f"neck plane slice y={y_cut:.4f} verts={len(used)} tris={len(tris)} new_ring={len(new_pos)}")
    return pos[used], nrm[used], uv[used], bones[used], wgts[used], tris


def seat_neck_ring(pos, nrm, tris, body, tex, y_cut):
    """Place the cut ring on one horizontal circle and pair it to native neck verts."""
    border = sorted(boundary_vertex_set(tris))
    ring = [i for i in border if abs(float(pos[i, 1]) - y_cut) < 0.0025 and abs(float(pos[i, 0])) < 0.08]
    native = list(native_neck_rim_points(body, tex))
    if len(native) < 8:
        native = []
        for p in range(body["n_points"]):
            q = body["pos"][p]
            radius = math.hypot(float(q[0]), float(q[2]) + 0.018)
            if abs(float(q[1]) - y_cut) > 0.016 or abs(float(q[0])) > 0.055 or radius > 0.050 or radius < 0.012:
                continue
            native.append(p)
    if len(ring) < 8 or len(native) < 8:
        raise SystemExit(f"neck ring too small graft={len(ring)} native={len(native)}")
    npos = body["pos"][native]
    center = npos.mean(axis=0)
    radius = float(np.mean(np.hypot(npos[:, 0] - center[0], npos[:, 2] - center[2])))
    pt_to_vt = {}
    for v, p in enumerate(body["vt_point"]):
        pt_to_vt.setdefault(int(p), v)
    seams = []
    for gi in ring:
        ang = math.atan2(float(pos[gi, 2] - center[2]), float(pos[gi, 0] - center[0]))
        pos[gi, 0] = float(center[0] + radius * math.cos(ang))
        pos[gi, 1] = y_cut
        pos[gi, 2] = float(center[2] + radius * math.sin(ang))
        best = None
        best_d = 1e9
        for p in native:
            q = body["pos"][p]
            dang = abs((ang - math.atan2(float(q[2] - center[2]), float(q[0] - center[0])) + math.pi) % (2.0 * math.pi) - math.pi)
            if dang < best_d:
                best_d = dang
                best = p
        if best is None or best not in pt_to_vt:
            continue
        seams.append((int(gi), int(pt_to_vt[best])))
    for gi in ring:
        n = np.array([pos[gi, 0] - center[0], 0.12, pos[gi, 2] - center[2]], np.float32)
        ln = float(np.linalg.norm(n))
        if ln > 1e-8:
            nrm[gi] = n / ln
    print(
        f"seated neck ring verts={len(ring)} seams={len(seams)} "
        f"radius={radius:.4f} center=({float(center[0]):.4f},{float(center[2]):.4f})"
    )
    return pos, nrm, seams


def main():
    if not PMX_PATH.exists():
        raise SystemExit(f"missing {PMX_PATH}")
    if not BODY1_BIN.exists():
        raise SystemExit(f"missing {BODY1_BIN}")
    tex = np.array(Image.open(TEX_PATH).convert("RGB"))
    body = load_body1(BODY1_BIN)
    verts, indices, mats, pmx_bones, ver = load_pmx(PMX_PATH)
    print(f"PMX ver={ver} verts={len(verts)} bones={len(pmx_bones)}")
    verts = apply_flatfoot_morph(PMX_PATH, verts)
    keep_pts, roots = classify_keep_points(body, tex)
    bone_map = pmx_to_robin_bone_map(pmx_bones, body)
    pos, nrm, bones, wgts, tris = extract_donor(verts, indices, mats)
    # Weld only identical rest positions. Rounding to 5 decimals glued the groin
    # cleft shut and made midline edges non-manifold.
    key_to_i = {}
    remap = np.zeros(len(pos), dtype=np.int32)
    wpos, wnrm, wbones, wwgts = [], [], [], []
    for i in range(len(pos)):
        key = (float(pos[i, 0]), float(pos[i, 1]), float(pos[i, 2]))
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
    tris = drop_nonmanifold_slivers(pos, tris)
    pos, nrm, bones, wgts, tris = weld_open_seams(pos, nrm, bones, wgts, tris)
    tris = drop_nonmanifold_slivers(pos, tris)

    pos, nrm, scale, zshift = align_donor_to_robin(pos, nrm, pmx_bones, body)
    pmx_neck = pmx_bone_head(pmx_bones, "首")
    robin_neck = body["heads"][find_bone(body, "Bip001 Neck")]
    pos, nrm = retarget_arms_to_robin(pos, nrm, bones, wgts, pmx_bones, bone_map, body, scale, pmx_neck, robin_neck, zshift)
    pos = place_legs_to_ankles(pos, body)
    nrm = rebuild_normals(pos, tris)
    pos, nrm, bones, wgts, tris = cut_graft(pos, nrm, bones, wgts, tris, body, tex)
    pos, nrm, bones, wgts, tris = fill_accessory_holes(pos, nrm, bones, wgts, tris)
    nrm = rebuild_normals(pos, tris)
    uv, bad = assign_uvs(pos, tex)
    pos, uv, seams = snap_seams(pos, nrm, uv, tris, body, keep_pts, tex)
    locked = {g for g, _ in seams if pos[g, 1] > 1.22}
    pos = fit_neck_to_native(pos, body, tex, locked)
    for gi, rv in seams:
        if gi in locked and 0 <= rv < len(body["vt_point"]):
            pos[gi] = body["pos"][int(body["vt_point"][rv])]
    nrm = rebuild_normals(pos, tris)
    # Keep the donor deltoid. Laplacian relaxation collapsed the shoulder into
    # coincident copies that later skinned apart.
    rb, rw = remap_weights(bones, wgts, bone_map, body)
    rb, rw = smooth_joint_weights(pos, rb, rw, body)
    rb, rw = transfer_calf_weights(pos, rb, rw, body)
    rb, rw = smooth_knee_weights(pos, rb, rw, tris)
    rb, rw = transfer_upper_arm_weights(pos, rb, rw, body)
    rb, rw = transfer_neck_weights(pos, rb, rw, body)
    rb, rw = match_seam_weights(pos, rb, rw, seams, body, tris)
    pos, nrm, uv, rb, rw, tris, seams = finalize_manifold(
        pos, nrm, uv, rb, rw, tris, seams, body, keep_pts, tex
    )
    # --- skin-weight hardening for the bare graft (v3.9.4) ---
    # 1) graft skin must never follow robin.pack's clothing bones (sleeve/skirt/tape)
    rb, rw = strip_cloth_bone_weights(pos, rb, rw, body)
    # 2) tame weight cliffs (Skn_*_UpArm_Twist01 vs 02 was 0.7 jumps at idle)
    rb, rw = smooth_weight_discontinuities(pos, rb, rw, tris, iterations=10)
    # 3) merge the donor's sub-millimetre micro edges so skinning cannot crack them
    pos, rb, rw, tris, wremap = weld_short_edges_to_weights(pos, rb, rw, tris)
    nrm = rebuild_normals(pos, tris)
    uv, _bad = assign_uvs(pos, tex)
    seams = [(int(wremap[int(g)]), int(r)) for g, r in seams if int(g) < len(wremap)]
    # re-run the seam pair sync on the merged mesh
    for gi, rv in seams:
        if 0 <= gi < len(pos) and 0 <= rv < len(body["vt_point"]):
            pos[gi] = body["pos"][int(body["vt_point"][rv])]
    # --- flat horizontal neck seam (v3.9.4) ---
    # The seam loop followed the climbing native collar rim (y 1.307..1.334), which reads as
    # a curved "collar" in the app.  Snap the whole loop onto one horizontal plane.
    pos, nrm = flatten_neck_seam_ring(pos, nrm, tris, seams, body)
    # flattening pulled ring verts closer together; merge any new sub-millimetre edges
    pos, rb, rw, tris, wremap2 = weld_short_edges_to_weights(pos, rb, rw, tris)
    nrm = rebuild_normals(pos, tris)
    uv, _bad = assign_uvs(pos, tex)
    seams = [(int(wremap2[int(g)]), int(r)) for g, r in seams if int(g) < len(wremap2)]
    # re-snap the (possibly merged) ring verts to the native rim X/Z but keep the flat Y
    neck_y = [float(pos[g, 1]) for g, _ in seams if pos[g, 1] > 1.22]
    if neck_y:
        plane = float(np.mean(neck_y))
        for gi, rv in seams:
            if pos[gi, 1] > 1.22 and 0 <= rv < len(body["vt_point"]):
                nat = body["pos"][int(body["vt_point"][rv])]
                pos[gi, 0] = nat[0]
                pos[gi, 2] = nat[2]
                pos[gi, 1] = plane
    nrm = rebuild_normals(pos, tris)
    # The seam ring is drawn at the NATIVE rim positions while ring+1 uses graft
    # weights.  Re-match the ring + neighbours to native weights so the neck seam
    # cannot open a 4cm gap when the neck bends (smoothing above broke the match).
    rb, rw = match_seam_weights(pos, rb, rw, seams, body, tris)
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
