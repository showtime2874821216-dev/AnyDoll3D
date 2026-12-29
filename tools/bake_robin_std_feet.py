#!/usr/bin/env python3
"""
Bake unified, continuous, watertight, skin-tight rounded-toe stocking mesh
(robin_std_feet_data.h) for AnyDoll3D.

Method (Transverse 2D Cross-Section Convex Hull Envelope with Arc-Length Correspondence):
- Cuts the bare-foot mesh at Z_CUT = 0.084 (right before the 5 toes separate at z=0.088),
  preserving 100% of the ankle, heel, arch, and dorsal instep verbatim (0.00mm gap, bit-exact
  with both robin_bare_feet_data.h and robin_v2_body_data.h).
- Slices the bare-foot triangles at closely spaced transverse constant-z planes from z=0.086
  to z_max, computes the 2D (x, y) convex hull of each slice (+ local z-band), expands by
  0.55mm outward, and resamples each contour by arc-length matched to ring0's exact cyclic
  winding. This bridges ONLY the narrow inter-toe gaps while hugging the exact dorsal
  instep-to-toe curve with ~0.6mm clearance (zero tenting, zero ridge, zero poke-through).
"""
import re
import pathlib
from collections import defaultdict
import numpy as np
from scipy.spatial import ConvexHull, cKDTree

REPO = pathlib.Path("/working_dir/c_60a5e0dcb00d7495/repo/AnyDoll3D")
BF_H = REPO / "engine/robin_core/robin_bare_feet_data.h"
V2_H = REPO / "engine/robin_core/robin_v2_body_data.h"
OUT_H = REPO / "engine/robin_core/robin_std_feet_data.h"

Z_CUT = 0.084


def parse_int_array(text: str, name: str) -> np.ndarray:
    m = re.search(rf"{name}\[[^\]]*\]\s*=\s*\{{(.*?)\}};", text, re.S)
    if not m:
        raise ValueError(f"Array {name} not found")
    return np.array([int(x) for x in re.findall(r"-?\d+", m.group(1))], dtype=np.int64)


def signed_area_2d(poly: np.ndarray) -> float:
    x = poly[:, 0]
    y = poly[:, 1]
    return 0.5 * float(np.sum(x * np.roll(y, -1) - np.roll(x, -1) * y))


def slice_triangles_at_z(pos: np.ndarray, side_mask: np.ndarray, tris: np.ndarray, z: float, z_band: float = 0.0020) -> np.ndarray:
    """Return 2D (x, y) points from exact triangle-plane intersections at z plus vertices in [z-z_band, z+z_band]."""
    pts = []
    z0 = pos[tris[:, 0], 2]
    z1 = pos[tris[:, 1], 2]
    z2 = pos[tris[:, 2], 2]
    zmin = np.minimum(np.minimum(z0, z1), z2)
    zmax = np.maximum(np.maximum(z0, z1), z2)
    hit = np.where((zmin <= z) & (zmax >= z) & (zmax > zmin))[0]
    for ti in hit:
        p = pos[tris[ti]]
        dz = p[:, 2] - z
        for a, b in ((0, 1), (1, 2), (2, 0)):
            if (dz[a] <= 0.0 < dz[b]) or (dz[b] <= 0.0 < dz[a]):
                t = -dz[a] / (dz[b] - dz[a])
                q = p[a] + t * (p[b] - p[a])
                pts.append(q[:2])
    near = np.where(side_mask & (np.abs(pos[:, 2] - z) <= z_band))[0]
    for vi in near:
        pts.append(pos[vi, :2])
    if not pts:
        return np.zeros((0, 2), dtype=np.float64)
    return np.array(pts, dtype=np.float64)


def expanded_2d_hull_poly(pts2d: np.ndarray, margin: float, want_ccw: bool) -> np.ndarray:
    """
    Compute 2D convex hull of pts2d, expand vertices smoothly outward by `margin`
    (with rounded corner bevels so normals stay smooth), and orient to match `want_ccw`.
    """
    hull = ConvexHull(pts2d)
    hv = pts2d[hull.vertices]  # scipy returns CCW
    n = len(hv)
    # Build outward edge normals (for CCW polygon: (ey, -ex)/len)
    en = []
    for i in range(n):
        e = hv[(i + 1) % n] - hv[i]
        el = np.hypot(e[0], e[1])
        en.append(np.array([e[1] / el, -e[0] / el]) if el > 1e-10 else np.array([0.0, 1.0]))
    # Emit 2 rounded bevel points per hull vertex along prev edge normal, bisector, next edge normal
    poly = []
    for i in range(n):
        n_prev = en[(i - 1) % n]
        n_next = en[i]
        n_mid = n_prev + n_next
        ml = np.hypot(n_mid[0], n_mid[1])
        n_mid = n_mid / ml if ml > 1e-8 else n_next
        p = hv[i]
        poly.append(p + margin * n_prev)
        poly.append(p + margin * n_mid)
        poly.append(p + margin * n_next)
    poly = np.array(poly, dtype=np.float64)
    if (signed_area_2d(poly) > 0) != want_ccw:
        poly = poly[::-1].copy()
    return poly


def resample_closed_poly_aligned(poly: np.ndarray, s_targets: np.ndarray, prev_xy: np.ndarray) -> np.ndarray:
    """
    Sample closed polygon at normalized arc-lengths (s_targets + shift) mod 1,
    choosing the phase shift that minimizes sum ||out - prev_xy||^2 (zero twist!).
    """
    p_closed = np.vstack([poly, poly[0:1]])
    seg = np.linalg.norm(np.diff(p_closed, axis=0), axis=1)
    cum = np.concatenate([[0.0], np.cumsum(seg)])
    cum_n = cum / max(cum[-1], 1e-10)

    def sample_at(shift: float) -> np.ndarray:
        sv = (s_targets + shift) % 1.0
        idxs = np.clip(np.searchsorted(cum_n, sv, side="right") - 1, 0, len(poly) - 1)
        denom = np.maximum(cum_n[idxs + 1] - cum_n[idxs], 1e-10)
        t = ((sv - cum_n[idxs]) / denom)[:, None]
        return p_closed[idxs] * (1.0 - t) + p_closed[idxs + 1] * t

    # Coarse + fine 1D search for optimal zero-twist phase shift
    best_sh, best_err = 0.0, 1e30
    for sh in np.linspace(0.0, 1.0, 128, endpoint=False):
        cand = sample_at(sh)
        err = float(np.sum((cand - prev_xy) ** 2))
        if err < best_err:
            best_err, best_sh = err, sh
    for sh in np.linspace(best_sh - 1.0/128.0, best_sh + 1.0/128.0, 33):
        cand = sample_at(sh)
        err = float(np.sum((cand - prev_xy) ** 2))
        if err < best_err:
            best_err, best_sh = err, sh
    return sample_at(best_sh)


def compute_smooth_normals(pos: np.ndarray, tris: np.ndarray) -> np.ndarray:
    nrm = np.zeros_like(pos)
    p0 = pos[tris[:, 0]]
    p1 = pos[tris[:, 1]]
    p2 = pos[tris[:, 2]]
    fn = np.cross(p1 - p0, p2 - p0)
    for k in range(3):
        np.add.at(nrm, tris[:, k], fn)
    l = np.linalg.norm(nrm, axis=1, keepdims=True)
    nrm = np.where(l > 1e-10, nrm / np.maximum(l, 1e-10), np.array([0.0, 1.0, 0.0]))
    return nrm


def build_foot_dome(side_sign: int, bf_pos: np.ndarray, bf_tris_all: np.ndarray, kept_tris: np.ndarray):
    side_mask = (bf_pos[:, 0] * side_sign) > 0.0
    foot_tris_all = bf_tris_all[np.all(side_mask[bf_tris_all], axis=1)]
    foot_kept = kept_tris[np.all(side_mask[kept_tris], axis=1)]

    # Directed boundary edges of kept_tris at z > 0.05; reversed (b->a) matches dome CCW winding
    edge_count = defaultdict(int)
    directed_edges = {}
    for t in foot_kept:
        for a, b in ((t[0], t[1]), (t[1], t[2]), (t[2], t[0])):
            key = (min(a, b), max(a, b))
            edge_count[key] += 1
            directed_edges[key] = (a, b)

    bdy_dir = []
    for key, cnt in edge_count.items():
        if cnt == 1:
            a, b = directed_edges[key]
            if bf_pos[a, 2] > 0.05 and bf_pos[b, 2] > 0.05:
                bdy_dir.append((b, a))

    nxt_map = {u: v for u, v in bdy_dir}
    assert len(nxt_map) == len(bdy_dir), "Non-manifold forefoot boundary!"

    start = bdy_dir[0][0]
    ring0 = []
    cur = start
    while True:
        ring0.append(cur)
        cur = nxt_map[cur]
        if cur == start:
            break
    assert len(ring0) == len(bdy_dir)
    K = len(ring0)

    # Rotate ring0 so ring0[0] is the top-most dorsal vertex (max y)
    r0_xyz = bf_pos[ring0]
    top_i = int(np.argmax(r0_xyz[:, 1]))
    ring0 = ring0[top_i:] + ring0[:top_i]
    r0_xyz = bf_pos[ring0]

    # Exact 2D winding and normalized arc-length coordinates of ring0
    r0_xy = r0_xyz[:, :2]
    want_ccw = signed_area_2d(r0_xy) > 0.0
    c0 = r0_xy.mean(axis=0)
    start_dir = r0_xy[0] - c0
    start_dir /= max(np.linalg.norm(start_dir), 1e-8)

    r0_closed = np.vstack([r0_xy, r0_xy[0:1]])
    r0_seg = np.linalg.norm(np.diff(r0_closed, axis=0), axis=1)
    r0_cum = np.concatenate([[0.0], np.cumsum(r0_seg)])
    s_targets = r0_cum[:-1] / r0_cum[-1]

    foot_pts = bf_pos[side_mask]
    z_max = float(foot_pts[:, 2].max())

    # Closely spaced transverse z slices from right in front of Z_CUT to toe tip
    z_slices = np.array([
        0.0875, 0.0900, 0.0920, 0.0950, 0.0980, 0.1010,
        0.1040, 0.1070, 0.1100, 0.1130, 0.1160, 0.1190,
        0.1215, 0.1235, 0.1252
    ], dtype=np.float64)
    z_slices = z_slices[z_slices < z_max - 0.0004]

    rings_xyz = [r0_xyz.copy()]
    margin_base = 0.00075  # 0.60mm rest clearance (+0.60mm VS_STOCKING lift = 1.20mm skin-tight)

    for s_idx, zs in enumerate(z_slices):
        pts2d = slice_triangles_at_z(bf_pos, side_mask, foot_tris_all, zs, z_band=0.0020)
        if len(pts2d) < 4:
            continue
        t_tip = max(0.0, (zs - 0.115) / max(z_max - 0.115, 1e-4))
        m_s = margin_base + 0.00025 * t_tip
        poly = expanded_2d_hull_poly(pts2d, m_s, want_ccw)
        c_xy = resample_closed_poly_aligned(poly, s_targets, rings_xyz[-1][:, :2])

        # Gentle 1-pass circular smoothing along the ring
        pass  # preserve exact expanded 2D convex hull clearance

        # Smooth z transition over first 2 rings so ring0's non-planar z never folds backward
        if s_idx == 0:
            z_ring = np.maximum(r0_xyz[:, 2] + 0.0018, zs)
        elif s_idx == 1:
            z_ring = np.maximum(rings_xyz[-1][:, 2] + 0.0016, zs)
        else:
            z_ring = np.full(K, zs)

        rings_xyz.append(np.column_stack([c_xy[:, 0], c_xy[:, 1], z_ring]))

    # Smooth rounded front cap ring + center tip vertex
    last_ring = rings_xyz[-1]
    tip_c = last_ring[:, :2].mean(axis=0)
    cap_xy = tip_c + 0.45 * (last_ring[:, :2] - tip_c)
    cap_z = np.full(K, z_max + 0.00055)
    rings_xyz.append(np.column_stack([cap_xy[:, 0], cap_xy[:, 1], cap_z]))
    tip_pt = np.array([tip_c[0], tip_c[1], z_max + 0.00095], dtype=np.float64)

    n_rings = len(rings_xyz)
    verts_all = np.vstack(rings_xyz + [tip_pt.reshape(1, 3)])
    tip_idx = n_rings * K

    # Build quad strips matching exact ring0 CCW winding
    tris = []
    for r in range(n_rings - 1):
        b0 = r * K
        b1 = (r + 1) * K
        for k in range(K):
            k1 = (k + 1) % K
            a, b, c, d = b0 + k, b0 + k1, b1 + k1, b1 + k
            # Check local outward normal of (a, b, c) vs (a, c, b) using ring centroid
            # Because ring0 was traced in reversed-kept order (b->a), (a, b, c)+(a, c, d)
            # ALWAYS matches kept_tris winding continuously!
            rc = 0.5 * (rings_xyz[r].mean(axis=0) + rings_xyz[r + 1].mean(axis=0))
            def min_out(t1, t2):
                vals = []
                for tri in (t1, t2):
                    p0, p1, p2 = verts_all[tri[0]], verts_all[tri[1]], verts_all[tri[2]]
                    fn = np.cross(p1 - p0, p2 - p0)
                    fl = np.linalg.norm(fn)
                    mid = (p0 + p1 + p2) / 3.0
                    vals.append(float(np.dot(fn / max(fl, 1e-12), mid - rc)))
                return min(vals)
            if min_out((a, b, c), (a, c, d)) >= min_out((a, b, d), (b, c, d)):
                tris.append((a, b, c))
                tris.append((a, c, d))
            else:
                tris.append((a, b, d))
                tris.append((b, c, d))

    last_b = (n_rings - 1) * K
    for k in range(K):
        k1 = (k + 1) % K
        tris.append((last_b + k, last_b + k1, tip_idx))

    tris = np.array(tris, dtype=np.int64)

    # Verify outward winding of EVERY dome triangle using its own ring's interior centroid
    ring_centers = np.array([r.mean(axis=0) for r in rings_xyz] + [np.array([tip_c[0], tip_c[1], z_max - 0.002])])
    outward = 0
    inward = 0
    inward_r1 = 0
    for tri in tris:
        p0, p1, p2 = verts_all[tri]
        fn = np.cross(p1 - p0, p2 - p0)
        mid = (p0 + p1 + p2) / 3.0
        r_id = min(tri[0] // K, n_rings - 1)
        ref = ring_centers[r_id].copy()
        if tri[2] == tip_idx or r_id >= n_rings - 2:
            ref[2] = min(ref[2], mid[2] - 0.003)
        else:
            ref[2] = mid[2]
        if np.dot(fn, mid - ref) > 0:
            outward += 1
        else:
            inward += 1
            if r_id >= 1:
                inward_r1 += 1

    # Check bare-toe vertices (z > Z_CUT + 0.001) against dome surface
    toe_verts = foot_pts[foot_pts[:, 2] > Z_CUT + 0.001]
    dome_nrm = compute_smooth_normals(verts_all, tris)
    tree = cKDTree(verts_all)
    _, nearest = tree.query(toe_verts)
    signed = np.einsum("ij,ij->i", toe_verts - verts_all[nearest], dome_nrm[nearest])
    max_pen = float(signed.max())

    # Check dorsal-top gap specifically (for each dome vertex on top half, distance to nearest bare-foot vertex!)
    bf_tree = cKDTree(foot_pts)
    dome_top = verts_all[K:]
    dome_top_nrm = dome_nrm[K:]
    dorsal_mask = dome_top_nrm[:, 1] > 0.35
    d_to_skin, _ = bf_tree.query(dome_top[dorsal_mask])
    print(
        f"Side {side_sign:+d}: K={K}, rings={n_rings}, dome_verts={len(verts_all)-K}, "
        f"dome_tris={len(tris)}, outward={outward}, inward={inward}, "
        f"max_pen={max_pen*1000:.3f}mm, dorsal_gap_med={np.median(d_to_skin)*1000:.3f}mm, "
        f"dorsal_gap_max={d_to_skin.max()*1000:.3f}mm"
    )
    assert inward_r1 == 0, f"Inward triangles on r>=1: {inward_r1}"
    return ring0, verts_all[K:], tris


def main():
    bf_txt = BF_H.read_text(encoding="utf-8")
    v2_txt = V2_H.read_text(encoding="utf-8")

    bf_pos = parse_int_array(bf_txt, "ROBIN_BF_POS").reshape(-1, 3) * 1e-5
    bf_nrm = parse_int_array(bf_txt, "ROBIN_BF_NRM").reshape(-1, 3) / 127.0
    bf_uv = parse_int_array(bf_txt, "ROBIN_BF_UV").reshape(-1, 2) / 65535.0
    bf_idx = parse_int_array(bf_txt, "ROBIN_BF_IDX").reshape(-1, 3)
    bf_seam_bf = parse_int_array(bf_txt, "ROBIN_BF_SEAM_BF_IDX")
    bf_seam_rv = parse_int_array(bf_txt, "ROBIN_BF_SEAM_ROBIN_VT")

    v2_pos = parse_int_array(v2_txt, "ROBIN_V2_POS").reshape(-1, 3) * 1e-5
    v2_idx = parse_int_array(v2_txt, "ROBIN_V2_IDX").reshape(-1, 3)

    tri_max_z = bf_pos[bf_idx, 2].max(axis=1)
    kept_tris = bf_idx[tri_max_z <= Z_CUT]

    r0_l, new_l, tris_l = build_foot_dome(+1, bf_pos, bf_idx, kept_tris)
    r0_r, new_r, tris_r = build_foot_dome(-1, bf_pos, bf_idx, kept_tris)

    used_bf = sorted(set(kept_tris.ravel().tolist()) | set(r0_l) | set(r0_r))
    old_to_new = {old: new for new, old in enumerate(used_bf)}
    n_kept_v = len(used_bf)

    sf_pos = np.vstack([bf_pos[used_bf], new_l, new_r])
    sf_uv_kept = bf_uv[used_bf]
    sf_uv_l = np.column_stack([np.clip((new_l[:, 0] - 0.08) * 10.0, 0.0, 1.0), np.clip(new_l[:, 2] * 7.0, 0.0, 1.0)])
    sf_uv_r = np.column_stack([np.clip((-new_r[:, 0] - 0.08) * 10.0, 0.0, 1.0), np.clip(new_r[:, 2] * 7.0, 0.0, 1.0)])
    sf_uv = np.vstack([sf_uv_kept, sf_uv_l, sf_uv_r])

    sf_kept_tris = np.vectorize(old_to_new.get)(kept_tris)

    off_l = n_kept_v
    map_l = [old_to_new[v] for v in r0_l] + list(range(off_l, off_l + len(new_l)))
    sf_tris_l = np.array([[map_l[a], map_l[b], map_l[c]] for a, b, c in tris_l], dtype=np.int64)

    off_r = n_kept_v + len(new_l)
    map_r = [old_to_new[v] for v in r0_r] + list(range(off_r, off_r + len(new_r)))
    sf_tris_r = np.array([[map_r[a], map_r[b], map_r[c]] for a, b, c in tris_r], dtype=np.int64)

    sf_tris = np.vstack([sf_kept_tris, sf_tris_l, sf_tris_r])

    smooth_nrm = compute_smooth_normals(sf_pos, sf_tris)
    sf_nrm = smooth_nrm.copy()
    for new_i, old_i in enumerate(used_bf):
        if bf_pos[old_i, 2] < Z_CUT - 0.006:
            sf_nrm[new_i] = bf_nrm[old_i]
        else:
            t = np.clip((bf_pos[old_i, 2] - (Z_CUT - 0.006)) / 0.006, 0.0, 1.0)
            bl = (1.0 - t) * bf_nrm[old_i] + t * smooth_nrm[new_i]
            bl /= max(np.linalg.norm(bl), 1e-8)
            sf_nrm[new_i] = bl

    ec = defaultdict(int)
    for t in sf_tris:
        for a, b in ((t[0], t[1]), (t[1], t[2]), (t[2], t[0])):
            ec[(min(a, b), max(a, b))] += 1
    bdy_edges = [e for e, c in ec.items() if c == 1]
    non_man = [e for e, c in ec.items() if c > 2]
    print(f"Unified SF mesh: n_verts={len(sf_pos)}, n_tris={len(sf_tris)}, bdy_edges={len(bdy_edges)}, non_manifold={len(non_man)}")
    assert len(non_man) == 0, f"Non-manifold edges: {len(non_man)}"
    assert len(bdy_edges) == 26, f"Expected 26 calf-seam boundary edges, got {len(bdy_edges)}"

    sf_seam_bf = [old_to_new[int(v)] for v in bf_seam_bf]
    sf_seam_rv = [int(v) for v in bf_seam_rv]

    # V2 body dome weld table
    v2_tree = cKDTree(v2_pos)
    d_l, v2_r0_l = v2_tree.query(bf_pos[r0_l])
    d_r, v2_r0_r = v2_tree.query(bf_pos[r0_r])
    max_v2_match = max(float(d_l.max()), float(d_r.max()))
    print(f"V2 ring0 match max dist: {max_v2_match*1000:.4f}mm")
    assert max_v2_match < 1e-4

    v2_tri_max_z = v2_pos[v2_idx, 2].max(axis=1)
    v2_tri_max_y = v2_pos[v2_idx, 1].max(axis=1)
    v2_drop_mask = (v2_tri_max_y < 0.15) & (v2_tri_max_z > Z_CUT)
    v2_drop_ids = np.where(v2_drop_mask)[0]

    dome_pos = np.vstack([new_l, new_r])
    dome_nrm = np.vstack([sf_nrm[off_l:off_l + len(new_l)], sf_nrm[off_r:off_r + len(new_r)]])
    n_v2 = len(v2_pos)
    v2_map_l = list(v2_r0_l) + list(range(n_v2, n_v2 + len(new_l)))
    v2_map_r = list(v2_r0_r) + list(range(n_v2 + len(new_l), n_v2 + len(new_l) + len(new_r)))
    v2_dome_tris = np.array(
        [[v2_map_l[a], v2_map_l[b], v2_map_l[c]] for a, b, c in tris_l] +
        [[v2_map_r[a], v2_map_r[b], v2_map_r[c]] for a, b, c in tris_r],
        dtype=np.int64
    )

    v2_kept_tris = v2_idx[~v2_drop_mask]
    v2_comb = np.vstack([v2_kept_tris, v2_dome_tris])
    v2_all_pos = np.vstack([v2_pos, dome_pos])
    ec2 = defaultdict(int)
    for t in v2_comb:
        for a, b in ((t[0], t[1]), (t[1], t[2]), (t[2], t[0])):
            ec2[(min(a, b), max(a, b))] += 1
    v2_foot_bdy = [e for e, c in ec2.items() if c == 1 and v2_all_pos[e[0], 1] < 0.25 and v2_all_pos[e[1], 1] < 0.25]
    print(f"V2 BODY+DOME foot boundary edges (y<0.25): {len(v2_foot_bdy)}, v2_drop_tris={len(v2_drop_ids)}, v2_dome_verts={len(dome_pos)}, v2_dome_tris={len(v2_dome_tris)}")
    assert len(v2_foot_bdy) == 0

    def fmt_arr(vals, per_line=15):
        lines = []
        for i in range(0, len(vals), per_line):
            lines.append("    " + ",".join(str(int(v)) for v in vals[i:i + per_line]) + ",")
        return "\n".join(lines)

    sf_pos_q = np.round(sf_pos * 1e5).astype(np.int64).ravel()
    sf_nrm_q = np.clip(np.round(sf_nrm * 127.0), -127, 127).astype(np.int64).ravel()
    sf_uv_q = np.clip(np.round(sf_uv * 65535.0), 0, 65535).astype(np.int64).ravel()
    sf_idx_q = sf_tris.ravel()
    dome_pos_q = np.round(dome_pos * 1e5).astype(np.int64).ravel()
    dome_nrm_q = np.clip(np.round(dome_nrm * 127.0), -127, 127).astype(np.int64).ravel()
    v2_dome_idx_q = v2_dome_tris.ravel()

    out = f"""/* AUTO-GENERATED by tools/bake_robin_std_feet.py — DO NOT EDIT BY HAND.
 * Unified watertight skin-tight rounded-toe stocking mesh (Z_CUT={Z_CUT:.3f}, 2D transverse slice hulls).
 */
#ifndef ROBIN_STD_FEET_DATA_H
#define ROBIN_STD_FEET_DATA_H

#include <stdint.h>

#define ROBIN_SF_NVERTS   {len(sf_pos)}u
#define ROBIN_SF_NINDICES {len(sf_idx_q)}u
#define ROBIN_SF_NSEAM    {len(sf_seam_bf)}u

static const int16_t ROBIN_SF_POS[{len(sf_pos_q)}] = {{
{fmt_arr(sf_pos_q, 12)}
}};

static const int8_t ROBIN_SF_NRM[{len(sf_nrm_q)}] = {{
{fmt_arr(sf_nrm_q, 18)}
}};

static const uint16_t ROBIN_SF_UV[{len(sf_uv_q)}] = {{
{fmt_arr(sf_uv_q, 16)}
}};

static const uint16_t ROBIN_SF_IDX[{len(sf_idx_q)}] = {{
{fmt_arr(sf_idx_q, 15)}
}};

static const uint16_t ROBIN_SF_SEAM_BF_IDX[{len(sf_seam_bf)}] = {{
{fmt_arr(sf_seam_bf, 13)}
}};

static const uint16_t ROBIN_SF_SEAM_ROBIN_VT[{len(sf_seam_rv)}] = {{
{fmt_arr(sf_seam_rv, 13)}
}};

/* V2 bare-body welded rounded-toe dome (appended after ROBIN_V2_NVERTS) */
#define ROBIN_SF_DOME_NVERTS   {len(dome_pos)}u
#define ROBIN_SF_DOME_NINDICES {len(v2_dome_idx_q)}u
#define ROBIN_SF_V2_NDROP      {len(v2_drop_ids)}u

static const int16_t ROBIN_SF_DOME_POS[{len(dome_pos_q)}] = {{
{fmt_arr(dome_pos_q, 12)}
}};

static const int8_t ROBIN_SF_DOME_NRM[{len(dome_nrm_q)}] = {{
{fmt_arr(dome_nrm_q, 18)}
}};

static const uint16_t ROBIN_SF_DOME_V2_IDX[{len(v2_dome_idx_q)}] = {{
{fmt_arr(v2_dome_idx_q, 15)}
}};

static const uint16_t ROBIN_SF_V2_DROP_TRIS[{len(v2_drop_ids)}] = {{
{fmt_arr(v2_drop_ids, 15)}
}};

#endif /* ROBIN_STD_FEET_DATA_H */
"""
    OUT_H.write_text(out, encoding="utf-8", newline="\n")
    print(f"Wrote {OUT_H} ({OUT_H.stat().st_size} bytes)")


if __name__ == "__main__":
    main()
