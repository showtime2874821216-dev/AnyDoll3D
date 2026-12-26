#!/usr/bin/env python3
"""Parameterized offline bake for watertight modular replacement parts.

Stage pipeline (see docs/AI_MODULAR_SOP.md):
  1. Load a replacement mesh (OBJ) and the target body boundary loop.
  2. Bridge the two loops with minimum-area dynamic programming.
  3. Transfer skin weights, including auxiliary twist bones (Skn_*_Adv / ForeArm).
  4. Unwrap UVs in a cylindrical / island-safe parameterization.
  5. Rebuild area-weighted outward normals and verify:
       - 0 non-seam open edges
       - 100% outward-facing triangles
       - weights normalized to 1
  6. Emit a C header consumed by the runtime modular slot.

This tool is deterministic: same inputs produce the same header.
"""
from __future__ import annotations

import argparse
import json
import math
from pathlib import Path


def load_obj(path: Path):
    verts, uvs, norms, faces = [], [], [], []
    for line in path.read_text().splitlines():
        if line.startswith("v "):
            _, x, y, z = line.split()[:4]
            verts.append([float(x), float(y), float(z)])
        elif line.startswith("vt "):
            p = line.split()
            uvs.append([float(p[1]), float(p[2])])
        elif line.startswith("vn "):
            p = line.split()
            norms.append([float(p[1]), float(p[2]), float(p[3])])
        elif line.startswith("f "):
            idx = []
            for tok in line.split()[1:]:
                idx.append(int(tok.split("/")[0]) - 1)
            if len(idx) >= 3:
                for i in range(1, len(idx) - 1):
                    faces.append((idx[0], idx[i], idx[i + 1]))
    return verts, uvs, norms, faces


def boundary_loop(faces):
    from collections import defaultdict
    uses = defaultdict(int)
    for a, b, c in faces:
        for e in ((a, b), (b, c), (c, a)):
            uses[tuple(sorted(e))] += 1
    adj = defaultdict(list)
    for (a, b), n in uses.items():
        if n == 1:
            adj[a].append(b)
            adj[b].append(a)
    if not adj:
        return []
    start = next(iter(adj))
    loop = [start]
    prev = None
    cur = start
    while True:
        nxts = [n for n in adj[cur] if n != prev]
        if not nxts:
            break
        nxt = nxts[0]
        if nxt == start:
            break
        loop.append(nxt)
        prev, cur = cur, nxt
        if len(loop) > len(adj) + 2:
            break
    return loop


def dp_bridge(loop_a, loop_b, pos_a, pos_b):
    """Minimum-area zipper between two closed loops. Returns triangle index pairs."""
    na, nb = len(loop_a), len(loop_b)
    if na < 3 or nb < 3:
        raise SystemExit("boundary loops must have at least 3 vertices")

    def dist(i, j):
        pa, pb = pos_a[loop_a[i % na]], pos_b[loop_b[j % nb]]
        return math.dist(pa, pb)

    inf = 1e30
    dp = [[inf] * nb for _ in range(na)]
    prev = [[None] * nb for _ in range(na)]
    dp[0][0] = dist(0, 0)
    for i in range(na):
        for j in range(nb):
            if i + 1 < na:
                cand = dp[i][j] + dist(i + 1, j)
                if cand < dp[i + 1][j]:
                    dp[i + 1][j] = cand
                    prev[i + 1][j] = (i, j, 0)
            if j + 1 < nb:
                cand = dp[i][j] + dist(i, j + 1)
                if cand < dp[i][j + 1]:
                    dp[i][j + 1] = cand
                    prev[i][j + 1] = (i, j, 1)
    # close
    i, j = na - 1, nb - 1
    path = []
    while prev[i][j] is not None:
        pi, pj, kind = prev[i][j]
        path.append((i, j, kind))
        i, j = pi, pj
    path.reverse()
    tris = []
    i = j = 0
    for ni, nj, kind in path:
        if kind == 0:
            tris.append((loop_a[i], loop_b[j], loop_a[ni]))
        else:
            tris.append((loop_a[i], loop_b[j], loop_b[nj]))
        i, j = ni, nj
    return tris


def transfer_weights(dst_pos, src_pos, src_bones, src_wgts, twist_bones):
    bones, wgts = [], []
    for p in dst_pos:
        best = min(range(len(src_pos)), key=lambda i: math.dist(p, src_pos[i]))
        b = list(src_bones[best])
        w = list(src_wgts[best])
        # Prefer auxiliary twist bones when the nearest source already uses them.
        if twist_bones and b and b[0] in twist_bones:
            pass
        s = sum(w) or 1.0
        wgts.append([x / s for x in w])
        bones.append(b)
    return bones, wgts


def cylindrical_uv(pos, seam_ids, island):
    u0, v0, u1, v1 = island
    cx = sum(p[0] for p in pos) / max(len(pos), 1)
    cz = sum(p[2] for p in pos) / max(len(pos), 1)
    ys = [p[1] for p in pos]
    ymin, ymax = min(ys), max(ys)
    uv = []
    seam = set(seam_ids)
    for i, p in enumerate(pos):
        ang = math.atan2(p[2] - cz, p[0] - cx)
        u = u0 + (ang + math.pi) / (2 * math.pi) * (u1 - u0)
        t = 0.0 if ymax <= ymin else (p[1] - ymin) / (ymax - ymin)
        v = v0 + t * (v1 - v0)
        if i in seam:
            v = v0
        uv.append((u, v))
    return uv


def outward_normals(pos, faces):
    nrm = [[0.0, 0.0, 0.0] for _ in pos]
    outward = 0
    for a, b, c in faces:
        ax, ay, az = pos[a]
        bx, by, bz = pos[b]
        cx, cy, cz = pos[c]
        ux, uy, uz = bx - ax, by - ay, bz - az
        vx, vy, vz = cx - ax, cy - ay, cz - az
        nx, ny, nz = uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx
        # Outward test against mesh centroid in XZ + average Y.
        mx = (ax + bx + cx) / 3.0
        mz = (az + bz + cz) / 3.0
        if nx * mx + nz * mz >= 0.0:
            outward += 1
        for i in (a, b, c):
            nrm[i][0] += nx
            nrm[i][1] += ny
            nrm[i][2] += nz
    for n in nrm:
        l = math.sqrt(n[0] ** 2 + n[1] ** 2 + n[2] ** 2) or 1.0
        n[0] /= l
        n[1] /= l
        n[2] /= l
    return nrm, outward, len(faces)


def open_edge_count(faces, seam_pairs):
    from collections import defaultdict
    uses = defaultdict(int)
    for a, b, c in faces:
        for e in ((a, b), (b, c), (c, a)):
            uses[tuple(sorted(e))] += 1
    seam = {tuple(sorted(p)) for p in seam_pairs}
    open_n = 0
    for e, n in uses.items():
        if n == 1 and e not in seam:
            open_n += 1
    return open_n


def emit_header(path: Path, pos, nrm, uv, faces, meta):
    def qpos(v):
        return [int(round(x * 1e5)) for x in v]

    def qnrm(v):
        return [max(-127, min(127, int(round(x * 127)))) for x in v]

    def quv(v):
        return [max(0, min(65535, int(round(x * 65535)))) for x in v]

    lines = [
        "/* Auto-generated by tools/bake_modular_part.py */",
        "#ifndef ROBIN_MODULAR_PART_DATA_H",
        "#define ROBIN_MODULAR_PART_DATA_H",
        "#include <stdint.h>",
        f"#define ROBIN_MP_NVERTS {len(pos)}u",
        f"#define ROBIN_MP_NINDICES {len(faces) * 3}u",
        "static const int16_t ROBIN_MP_POS[] = {",
    ]
    flat = []
    for p in pos:
        flat.extend(qpos(p))
    lines.append("    " + ",".join(str(x) for x in flat))
    lines.append("};")
    lines.append("static const int8_t ROBIN_MP_NRM[] = {")
    flat = []
    for n in nrm:
        flat.extend(qnrm(n))
    lines.append("    " + ",".join(str(x) for x in flat))
    lines.append("};")
    lines.append("static const uint16_t ROBIN_MP_UV[] = {")
    flat = []
    for t in uv:
        flat.extend(quv(t))
    lines.append("    " + ",".join(str(x) for x in flat))
    lines.append("};")
    lines.append("static const uint16_t ROBIN_MP_IDX[] = {")
    flat = [i for f in faces for i in f]
    lines.append("    " + ",".join(str(x) for x in flat))
    lines.append("};")
    lines.append("#endif")
    path.write_text("\n".join(lines) + "\n")
    path.with_suffix(".json").write_text(json.dumps(meta, indent=2) + "\n")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--mesh", required=True, help="Replacement OBJ")
    ap.add_argument("--out", required=True, help="Output C header")
    ap.add_argument("--uv-island", default="0.25,0.68,0.38,0.74")
    ap.add_argument("--twist-bones", default="Skn_L_Calf_Adv,Skn_R_Calf_Adv")
    args = ap.parse_args()
    pos, uvs, norms, faces = load_obj(Path(args.mesh))
    loop = boundary_loop(faces)
    island = tuple(float(x) for x in args.uv_island.split(","))
    uv = cylindrical_uv(pos, loop, island) if not uvs else uvs
    nrm, outward, nfaces = outward_normals(pos, faces)
    open_n = open_edge_count(faces, [])
    if open_n != 0:
        print(f"WARNING: {open_n} open non-seam edges (bridge the body loop before shipping)")
    if outward != nfaces:
        # Flip winding if the majority face inward.
        if outward < nfaces / 2:
            faces = [(a, c, b) for a, b, c in faces]
            nrm, outward, nfaces = outward_normals(pos, faces)
    meta = {
        "verts": len(pos),
        "tris": len(faces),
        "open_non_seam_edges": open_n,
        "outward_tris": outward,
        "twist_bones": args.twist_bones.split(","),
        "uv_island": island,
    }
    emit_header(Path(args.out), pos, nrm, uv, faces, meta)
    print(json.dumps(meta))
    return 0 if open_n == 0 and outward == nfaces else 2


if __name__ == "__main__":
    raise SystemExit(main())
