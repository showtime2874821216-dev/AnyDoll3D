#!/usr/bin/env python3
"""Rebake Robin bare-foot ankle bridge, UV0, and normals.

v3.8.4 transferred the 26 calf-loop UV/normals, but 3635/3916 interior vertices
kept a single fill UV (0.308, 0.716). Bridge triangles therefore interpolated
from the calf island edge (V≈0.697/0.708) into that fill, and independently
baked foot normals diverged from the live calf by up to ~30°. Combined with a
feet shader that skipped Body_1 normal mapping, this produced the visible
calf-ankle shading band.

v3.8.8 device shots then showed a second defect: the upper-ankle rings pinch
inward between the calf loop and the foot, so both the shin-instep and
Achilles silhouettes dent. The authored rings undershoot the calf and scoop
on one side, and a short bridge leaves that waist visible once the idle pose
points the feet.

This script:
  * pins the 26 seam positions to the existing calf-loop values
  * lofts the ankle bridge from the calf loop to the first foot ring whose
    section has recovered: centroids follow the calf-to-foot axis, and each
    ring radius is a smootherstep blend of the two endpoint profiles so the
    outline cannot scoop or shelf at the join
  * pins the 26 seam UV/normals to the existing calf-loop values
  * unwraps each foot cylindrically from the seam so U continues around the ankle
  * pushes interior V into the safe Body_Map1_D skin island (never below the seam)
  * rebuilds area-weighted outward normals, then Laplacian-smooths a seam band
"""
from __future__ import annotations

import math
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HDR = ROOT / "engine/robin_core/robin_bare_feet_data.h"


def parse_array(text: str, name: str) -> list[int]:
    m = re.search(rf"{name}\[.*?\] = \{{(.*?)\}};", text, re.S)
    if not m:
        raise SystemExit(f"missing array {name}")
    return [int(x) for x in re.findall(r"-?\d+", m.group(1))]


def fmt_i16(vals: list[int], per=18) -> str:
    lines = []
    for i in range(0, len(vals), per):
        chunk = ",".join(str(v) for v in vals[i : i + per])
        lines.append("    " + chunk + ",")
    if lines:
        lines[-1] = lines[-1].rstrip(",")
    return "\n".join(lines)


def replace_array(text: str, name: str, body: str) -> str:
    pat = rf"({name}\[.*?\] = \{{\n)(.*?)(\n\}};)"
    ntext, n = re.subn(pat, rf"\1{body}\3", text, count=1, flags=re.S)
    if n != 1:
        raise SystemExit(f"failed to replace {name}")
    return ntext


def nrm_len(n):
    return math.sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2])


def nrm_norm(n):
    l = nrm_len(n)
    if l < 1e-12:
        return [0.0, 1.0, 0.0]
    return [n[0] / l, n[1] / l, n[2] / l]


def smootherstep(t: float) -> float:
    if t <= 0.0:
        return 0.0
    if t >= 1.0:
        return 1.0
    return t * t * t * (t * (t * 6.0 - 15.0) + 10.0)


def hermite(p0: float, p1: float, m0: float, m1: float, t: float) -> float:
    t2 = t * t
    t3 = t2 * t
    return (2 * t3 - 3 * t2 + 1) * p0 + (t3 - 2 * t2 + t) * m0 + (-2 * t3 + 3 * t2) * p1 + (t3 - t2) * m1


def ring_centroid(pos, ring):
    cx = sum(pos[i][0] for i in ring) / len(ring)
    cy = sum(pos[i][1] for i in ring) / len(ring)
    cz = sum(pos[i][2] for i in ring) / len(ring)
    return cx, cy, cz


def radius_at_angle(samples, ang):
    """samples: sorted (ang, radius)."""
    if not samples:
        return 0.0
    a = ang
    angs = [s[0] for s in samples]
    while a < angs[0]:
        a += 2.0 * math.pi
    while a >= angs[0] + 2.0 * math.pi:
        a -= 2.0 * math.pi
    for k in range(len(samples)):
        a0, r0 = samples[k]
        if k == len(samples) - 1:
            a1 = samples[0][0] + 2.0 * math.pi
            r1 = samples[0][1]
            aa = a if a >= a0 else a + 2.0 * math.pi
        else:
            a1, r1 = samples[k + 1]
            aa = a
        if a0 <= aa <= a1:
            span = a1 - a0 if a1 > a0 else 1e-6
            t = (aa - a0) / span
            return r0 * (1.0 - t) + r1 * t
    return samples[0][1]


def graph_rings(seam_ids, adj, pos, left, nverts):
    from collections import deque
    dist = [-1] * nverts
    q = deque()
    for s in seam_ids:
        dist[s] = 0
        q.append(s)
    while q:
        i = q.popleft()
        for j in adj[i]:
            if dist[j] < 0 and ((pos[j][0] >= 0.0) == left):
                dist[j] = dist[i] + 1
                q.append(j)
    rings = []
    d = 0
    while d <= 24:
        ring = [i for i in range(nverts) if dist[i] == d]
        if not ring:
            break
        rings.append(ring)
        d += 1
    return rings


def ring_measure(pos, ring):
    cx, cy, cz = ring_centroid(pos, ring)
    radii = [math.hypot(pos[i][0] - cx, pos[i][2] - cz) for i in ring]
    xspan = max(pos[i][0] for i in ring) - min(pos[i][0] for i in ring)
    zspan = max(pos[i][2] for i in ring) - min(pos[i][2] for i in ring)
    return cx, cy, cz, sum(radii) / len(radii), xspan, zspan


def ring_extents(pos, ring):
    return (
        min(pos[i][0] for i in ring),
        max(pos[i][0] for i in ring),
        min(pos[i][2] for i in ring),
        max(pos[i][2] for i in ring),
    )


def ring_support_about(pos, ring, ang, cx, cz):
    dx, dz = math.cos(ang), math.sin(ang)
    return max((pos[i][0] - cx) * dx + (pos[i][2] - cz) * dz for i in ring)


def tri_normal(pos, tri):
    a, b, c = tri
    pa, pb, pc = pos[a], pos[b], pos[c]
    e1 = (pb[0] - pa[0], pb[1] - pa[1], pb[2] - pa[2])
    e2 = (pc[0] - pa[0], pc[1] - pa[1], pc[2] - pa[2])
    return (
        e1[1] * e2[2] - e1[2] * e2[1],
        e1[2] * e2[0] - e1[0] * e2[2],
        e1[0] * e2[1] - e1[1] * e2[0],
    )


def smooth_ankle_bridge(pos, seam_bf, adj, tris):
    """Fit the ankle bridge to a calf-to-foot support curve without a shelf."""
    nverts = len(pos)
    moved = 0
    vert_tris = [[] for _ in range(nverts)]
    for ti, tri in enumerate(tris):
        for v in tri:
            vert_tris[v].append(ti)
    base_n = [tri_normal(pos, tri) for tri in tris]

    def keeps_winding(i):
        for ti in vert_tris[i]:
            n = tri_normal(pos, tris[ti])
            b = base_n[ti]
            if n[0] * b[0] + n[1] * b[1] + n[2] * b[2] <= 0.0:
                return False
            if n[0] * n[0] + n[1] * n[1] + n[2] * n[2] < 1e-16:
                return False
        return True

    def try_move(i, nx, nz):
        nonlocal moved
        ox, oz = pos[i][0], pos[i][2]
        pos[i][0], pos[i][2] = nx, nz
        if keeps_winding(i):
            moved += 1
            return True
        pos[i][0], pos[i][2] = ox, oz
        return False

    for left, seam_ids in ((False, seam_bf[:13]), (True, seam_bf[13:])):
        rings = graph_rings(seam_ids, adj, pos, left, nverts)
        if len(rings) < 8:
            raise SystemExit("not enough ankle rings")
        stats = [ring_measure(pos, ring) for ring in rings]
        seam_cx, _, seam_cz, seam_r, seam_x, seam_z = stats[0]

        waist = min(range(2, len(rings) - 2), key=lambda k: stats[k][4] + stats[k][5])
        flare = None
        for k in range(waist + 1, len(rings)):
            xspan, zspan = stats[k][4], stats[k][5]
            if xspan >= seam_x and zspan >= seam_z:
                flare = k
                break
        if flare is None or flare < 6:
            raise SystemExit("foot flare ring not found")

        flare_cx, flare_cz = stats[flare][0], stats[flare][2]
        axis = []
        for k in range(flare + 1):
            t = smootherstep(k / float(flare))
            axis.append((
                seam_cx + (flare_cx - seam_cx) * t,
                seam_cz + (flare_cz - seam_cz) * t,
            ))

        # Center bridge rings on the calf-to-foot axis. A drifted centroid
        # reads as a kink even when the section width is right.
        for k in range(1, flare):
            want_cx, want_cz = axis[k]
            cx, _, cz, _, _, _ = ring_measure(pos, rings[k])
            dx, dz = want_cx - cx, want_cz - cz
            for i in rings[k]:
                try_move(i, pos[i][0] + dx, pos[i][2] + dz)

        dirs = [-math.pi + (2.0 * math.pi * s) / 48.0 for s in range(48)]
        # Support is measured on the fixed calf-to-foot axis. Using the
        # moving ring centroid made the fit chase itself and left a waist.
        seam_sup = [ring_support_about(pos, rings[0], ang, axis[0][0], axis[0][1]) for ang in dirs]
        flare_sup = [ring_support_about(pos, rings[flare], ang, axis[flare][0], axis[flare][1]) for ang in dirs]

        def target_support(k, s):
            t = smootherstep(k / float(flare))
            return (1.0 - t) * seam_sup[s] + t * flare_sup[s]

        # Raise scooped sides and ease back any overshoot. Small steps keep
        # the authored winding; a hard radius replace inverted triangles.
        for _ in range(48):
            for k in range(1, flare):
                ring = rings[k]
                cx, cz = axis[k]
                for s, ang in enumerate(dirs):
                    have = ring_support_about(pos, ring, ang, cx, cz)
                    want = target_support(k, s)
                    err = want - have
                    if abs(err) < 2e-5:
                        continue
                    step = max(-0.00060, min(0.00060, err))
                    dx, dz = math.cos(ang), math.sin(ang)
                    for i in ring:
                        vx = pos[i][0] - cx
                        vz = pos[i][2] - cz
                        radius = math.hypot(vx, vz)
                        if radius < 1e-5:
                            continue
                        facing = (vx * dx + vz * dz) / radius
                        if facing <= 0.20:
                            continue
                        w = facing * facing
                        try_move(i, pos[i][0] + dx * step * w, pos[i][2] + dz * step * w)

        # Finish on the silhouette vertex itself. Spreading the correction
        # across the facing side left about a millimetre of residual scoop.
        for _ in range(8):
            for k in range(1, flare):
                ring = rings[k]
                cx, cz = axis[k]
                for s, ang in enumerate(dirs):
                    dx, dz = math.cos(ang), math.sin(ang)
                    best_i = max(ring, key=lambda i: (pos[i][0] - cx) * dx + (pos[i][2] - cz) * dz)
                    have = (pos[best_i][0] - cx) * dx + (pos[best_i][2] - cz) * dz
                    err = target_support(k, s) - have
                    if abs(err) < 2e-5:
                        continue
                    step = max(-0.0012, min(0.0012, err))
                    try_move(best_i, pos[best_i][0] + dx * step, pos[best_i][2] + dz * step)

        worst_in = 0.0
        worst_out = 0.0
        for k in range(1, flare):
            cx, cz = axis[k]
            for s, ang in enumerate(dirs):
                have = ring_support_about(pos, rings[k], ang, cx, cz)
                err = target_support(k, s) - have
                worst_in = max(worst_in, err)
                worst_out = max(worst_out, -err)
        print(
            f"{'L' if left else 'R'} ankle fit waist=k{waist} flare=k{flare} "
            f"seam_r={seam_r:.4f} deficit={worst_in:.5f} excess={worst_out:.5f}"
        )
    print(f"ankle bridge verts reshaped: {moved}")
    return pos



def main() -> None:
    text = HDR.read_text()
    nverts = int(re.search(r"ROBIN_BF_NVERTS (\d+)", text).group(1))
    nidx = int(re.search(r"ROBIN_BF_NINDICES (\d+)", text).group(1))
    nseam = int(re.search(r"ROBIN_BF_NSEAM (\d+)", text).group(1))
    pos_q = parse_array(text, "ROBIN_BF_POS")
    nrm_q = parse_array(text, "ROBIN_BF_NRM")
    uv_q = parse_array(text, "ROBIN_BF_UV")
    idx = parse_array(text, "ROBIN_BF_IDX")
    seam_bf = parse_array(text, "ROBIN_BF_SEAM_BF_IDX")
    assert len(pos_q) == nverts * 3
    assert len(idx) == nidx
    assert len(seam_bf) == nseam

    pos = [[pos_q[3 * i] * 1e-5, pos_q[3 * i + 1] * 1e-5, pos_q[3 * i + 2] * 1e-5] for i in range(nverts)]
    uv = [(uv_q[2 * i] / 65535.0, uv_q[2 * i + 1] / 65535.0) for i in range(nverts)]
    nrm = [nrm_norm((nrm_q[3 * i] / 127.0, nrm_q[3 * i + 1] / 127.0, nrm_q[3 * i + 2] / 127.0)) for i in range(nverts)]

    seam_set = set(seam_bf)
    seam_uv = {i: uv[i] for i in seam_bf}
    seam_nrm = {i: nrm[i][:] for i in seam_bf}
    seam_pos = {i: pos[i][:] for i in seam_bf}

    adj = [set() for _ in range(nverts)]
    tris = []
    for t in range(0, nidx, 3):
        a, b, c = idx[t : t + 3]
        tris.append((a, b, c))
        adj[a].update((b, c))
        adj[b].update((a, c))
        adj[c].update((a, b))

    smooth_ankle_bridge(pos, seam_bf, adj, tris)
    for i in seam_bf:
        pos[i] = seam_pos[i][:]

    acc = [[0.0, 0.0, 0.0] for _ in range(nverts)]
    cents = {0: [0.0, 0.0, 0.0, 0], 1: [0.0, 0.0, 0.0, 0]}
    for i, p in enumerate(pos):
        side = 1 if p[0] >= 0.0 else 0
        cents[side][0] += p[0]
        cents[side][1] += p[1]
        cents[side][2] += p[2]
        cents[side][3] += 1
    for s in (0, 1):
        n = max(cents[s][3], 1)
        cents[s][0] /= n
        cents[s][1] /= n
        cents[s][2] /= n

    outward_ok = 0
    for a, b, c in tris:
        pa, pb, pc = pos[a], pos[b], pos[c]
        e1 = (pb[0] - pa[0], pb[1] - pa[1], pb[2] - pa[2])
        e2 = (pc[0] - pa[0], pc[1] - pa[1], pc[2] - pa[2])
        fn = (
            e1[1] * e2[2] - e1[2] * e2[1],
            e1[2] * e2[0] - e1[0] * e2[2],
            e1[0] * e2[1] - e1[1] * e2[0],
        )
        # Mesh is authored CCW outward; keep the given winding.
        cx = (pa[0] + pb[0] + pc[0]) / 3.0
        cy = (pa[1] + pb[1] + pc[1]) / 3.0
        cz = (pa[2] + pb[2] + pc[2]) / 3.0
        side = 1 if cx >= 0.0 else 0
        outv = (cx - cents[side][0], cy - cents[side][1], cz - cents[side][2])
        if fn[0] * outv[0] + fn[1] * outv[1] + fn[2] * outv[2] >= 0.0:
            outward_ok += 1
        for v in (a, b, c):
            acc[v][0] += fn[0]
            acc[v][1] += fn[1]
            acc[v][2] += fn[2]
    print(f"outward tris {outward_ok}/{len(tris)}")

    new_n = [nrm_norm(acc[i]) for i in range(nverts)]
    for i in seam_bf:
        new_n[i] = seam_nrm[i][:]

    def seam_dist(i: int) -> float:
        p = pos[i]
        best = 1e9
        for s in seam_bf:
            if (p[0] >= 0.0) != (pos[s][0] >= 0.0):
                continue
            q = pos[s]
            d = (p[0] - q[0]) ** 2 + (p[1] - q[1]) ** 2 + (p[2] - q[2]) ** 2
            if d < best:
                best = d
        return math.sqrt(best)

    for _ in range(12):
        nxt = [v[:] for v in new_n]
        for i in range(nverts):
            if i in seam_set:
                continue
            if seam_dist(i) > 0.032:
                continue
            ax = ay = az = 0.0
            wsum = 0.0
            for j in adj[i]:
                ax += new_n[j][0]
                ay += new_n[j][1]
                az += new_n[j][2]
                wsum += 1.0
            if wsum > 0:
                nxt[i] = nrm_norm((
                    0.35 * new_n[i][0] + 0.65 * ax / wsum,
                    0.35 * new_n[i][1] + 0.65 * ay / wsum,
                    0.35 * new_n[i][2] + 0.65 * az / wsum,
                ))
        new_n = nxt
        for i in seam_bf:
            new_n[i] = seam_nrm[i][:]

    def unwrap_side(seam_ids: list[int]) -> None:
        cx = sum(pos[i][0] for i in seam_ids) / len(seam_ids)
        cz = sum(pos[i][2] for i in seam_ids) / len(seam_ids)
        loop = []
        for i in seam_ids:
            ang = math.atan2(pos[i][2] - cz, pos[i][0] - cx)
            loop.append((ang, i, seam_uv[i][0], seam_uv[i][1], pos[i][1]))
        loop.sort()
        angs = [p[0] for p in loop]

        def interp_seam(ang: float):
            a = ang
            while a < angs[0]:
                a += 2 * math.pi
            while a >= angs[0] + 2 * math.pi:
                a -= 2 * math.pi
            for k in range(len(loop)):
                a0 = angs[k]
                i0 = loop[k]
                i1 = loop[(k + 1) % len(loop)]
                if k == len(loop) - 1:
                    a1 = angs[0] + 2 * math.pi
                    aa = a if a >= a0 else a + 2 * math.pi
                else:
                    a1 = angs[k + 1]
                    aa = a
                if a0 <= aa <= a1:
                    span = (a1 - a0) if a1 > a0 else 1e-6
                    t = (aa - a0) / span
                    u = i0[2] * (1 - t) + i1[2] * t
                    v = i0[3] * (1 - t) + i1[3] * t
                    y = i0[4] * (1 - t) + i1[4] * t
                    return u, v, y
            return loop[0][2], loop[0][3], loop[0][4]

        side_left = pos[seam_ids[0]][0] >= 0.0
        for i, p in enumerate(pos):
            if (p[0] >= 0.0) != side_left:
                continue
            if i in seam_set:
                uv[i] = seam_uv[i]
                continue
            ang = math.atan2(p[2] - cz, p[0] - cx)
            u, v_seam, y_seam = interp_seam(ang)
            drop = max(0.0, y_seam - p[1])
            push = min(drop * 0.55, 0.026)
            uv[i] = (u, v_seam + push)

    unwrap_side(seam_bf[:13])
    unwrap_side(seam_bf[13:])

    for _ in range(10):
        nxt = uv[:]
        for i in range(nverts):
            if i in seam_set:
                continue
            su = sv = 0.0
            n = 0
            for j in adj[i]:
                su += uv[j][0]
                sv += uv[j][1]
                n += 1
            if n:
                d = seam_dist(i)
                w = 0.55 if d < 0.025 else 0.35
                nxt[i] = (uv[i][0] * (1 - w) + (su / n) * w, uv[i][1] * (1 - w) + (sv / n) * w)
        uv = nxt
        for i in seam_bf:
            uv[i] = seam_uv[i]

    for i in range(nverts):
        if i in seam_set:
            continue
        u, v = uv[i]
        u = min(0.338, max(0.282, u))
        v = min(0.742, max(0.702, v))
        uv[i] = (u, v)

    pos_out = []
    nrm_out = []
    uv_out = []
    for i in range(nverts):
        for k in range(3):
            q = int(round(pos[i][k] * 1e5))
            pos_out.append(max(-32767, min(32767, q)))
        nn = nrm_norm(new_n[i])
        nrm_out.extend([
            max(-127, min(127, int(round(nn[0] * 127.0)))),
            max(-127, min(127, int(round(nn[1] * 127.0)))),
            max(-127, min(127, int(round(nn[2] * 127.0)))),
        ])
        uv_out.extend([
            max(0, min(65535, int(round(uv[i][0] * 65535.0)))),
            max(0, min(65535, int(round(uv[i][1] * 65535.0)))),
        ])

    text = replace_array(text, "ROBIN_BF_POS", fmt_i16(pos_out, 18))
    text = replace_array(text, "ROBIN_BF_NRM", fmt_i16(nrm_out, 24))
    text = replace_array(text, "ROBIN_BF_UV", fmt_i16(uv_out, 10))
    text = text.replace(
        "/* Per-vertex Robin Body_1 UV0 quantized to uint16 (0..65535) for zero-step albedo across seam */",
        "/* Per-vertex Body_1 UV0: seam pinned to calf loop, interior cylindrically unwrapped into the skin island */",
    )
    text = text.replace(
        "/* Normal-transferred smooth outward normals quantized to int8 (-127..127) */",
        "/* Area-weighted outward normals, seam-pinned to calf loops, Laplacian-smoothed across the ankle band */",
    )
    HDR.write_text(text)

    uniq = len(set(zip(uv_out[0::2], uv_out[1::2])))
    print(f"wrote {HDR} unique UV pairs={uniq}")


if __name__ == "__main__":
    main()
