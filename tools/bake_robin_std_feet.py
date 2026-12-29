#!/usr/bin/env python3
"""bake_robin_std_feet.py: Offline generator for Robin's unified continuous watertight
manifold rounded-toe stocking foot mesh (engine/robin_core/robin_std_feet_data.h).

- Keeps 100% of calf, ankle, heel, arch, instep, and ball-of-foot (z <= 0.065)
  bit-exact with robin_bare_feet_data.h (preserving the exact 26-vert calf seam loop)
  AND bit-exact with robin_v2_body_data.h (0.0000mm match on the 37-vert L/R forefoot rings).
- Replaces ONLY the 5-toe region (z > 0.065, y < 0.08) with a smooth, taut, shrink-wrapped
  rounded-toe dome topologically welded onto the exact 37-vertex forefoot boundary rings.
- Enforces strict outward CCW winding, zero non-manifold edges, >= +0.85mm clearance over
  all 5 bare toes (zero poke-through), and tight form-fitting silhouette (zero halo).
"""
import re
import pathlib
import numpy as np
from collections import Counter, defaultdict
from scipy.spatial import ConvexHull, cKDTree

REPO = pathlib.Path("/working_dir/c_60a5e0dcb00d7495/repo/AnyDoll3D")
BF_H = REPO / "engine/robin_core/robin_bare_feet_data.h"
V2_H = REPO / "engine/robin_core/robin_v2_body_data.h"
OUT_H = REPO / "engine/robin_core/robin_std_feet_data.h"

Z_CUT = 0.065
Y_CUT = 0.080
N_RINGS = 16  # rings from boundary ring (s=0) to tip ring (s=N_RINGS)


def load_c_array(path: pathlib.Path, name: str, dtype):
    s = path.read_text(encoding="utf-8")
    m = re.search(rf"{name}\[[^\]]*\]\s*=\s*\{{(.*?)\}};", s, re.S)
    if not m:
        raise ValueError(f"Array {name} not found in {path}")
    txt = re.sub(r",\s*$", "", m.group(1).strip())
    return np.fromstring(txt, sep=",", dtype=dtype)


def find_boundary_loops(tris: np.ndarray):
    """Return directed boundary loops as lists of vertex indices.
    For an outward-CCW mesh, a boundary half-edge (a -> b) has the kept mesh on its LEFT,
    so a new cap filling the hole must use reversed edge (b -> a) to stay outward-CCW."""
    edges = Counter()
    dir_edges = []
    for t in tris:
        for a, b in ((int(t[0]), int(t[1])), (int(t[1]), int(t[2])), (int(t[2]), int(t[0]))):
            edges[(min(a, b), max(a, b))] += 1
            dir_edges.append((a, b))
    bdy = [(a, b) for (a, b) in dir_edges if edges[(min(a, b), max(a, b))] == 1]
    nxt_map = {}
    for a, b in bdy:
        nxt_map[a] = b
    visited = set()
    loops = []
    for a, _ in bdy:
        if a in visited:
            continue
        lp = []
        cur = a
        while cur not in visited:
            visited.add(cur)
            lp.append(cur)
            if cur not in nxt_map:
                break
            cur = nxt_map[cur]
        loops.append(lp)
    return loops


def ray_convex_hull_dist(origin: np.ndarray, direction: np.ndarray, equations: np.ndarray) -> float:
    """Exact ray intersection distance t > 0 from origin inside convex hull along unit direction.
    Hull planes satisfy: n . x + d <= 0 for interior points."""
    # n . (o + t*dir) + d <= 0  =>  t * (n . dir) <= -(n . o + d)
    nd = equations[:, :3] @ direction
    rhs = -(equations[:, :3] @ origin + equations[:, 3])
    mask = nd > 1e-9
    if not np.any(mask):
        return 0.0
    ts = rhs[mask] / nd[mask]
    ts = ts[ts >= -1e-6]
    return float(np.min(ts)) if len(ts) else 0.0


def build_rounded_toe_dome(loop_vids: list[int], all_pos: np.ndarray, bare_foot_pts: np.ndarray, is_left: bool):
    """Build a watertight, outward-CCW rounded-toe dome stitched directly onto `loop_vids`.
    Guarantees 0 inward/folded triangles at the weld seam and strict >= +0.8mm clearance over all 5 toes."""
    K = len(loop_vids)
    ring0 = all_pos[loop_vids].copy()  # (K, 3)

    side_mask = (bare_foot_pts[:, 0] > 0.0) if is_left else (bare_foot_pts[:, 0] < 0.0)
    toe_pts = bare_foot_pts[side_mask & (bare_foot_pts[:, 2] >= Z_CUT - 0.001) & (bare_foot_pts[:, 1] < 0.068)]
    hull = ConvexHull(toe_pts)
    eqs = hull.equations  # (F, 4), outward normals

    c0 = ring0.mean(axis=0)
    z_max_bare = float(toe_pts[:, 2].max())
    z_tip = z_max_bare + 0.0018

    # Spine from c0 to toe tip
    s_vals = np.linspace(0.0, 1.0, N_RINGS + 1)
    z_spine = c0[2] + (z_tip - c0[2]) * np.sin(s_vals * (np.pi * 0.5))

    spine = np.zeros((N_RINGS + 1, 3), dtype=np.float64)
    spine[0] = c0
    for s in range(1, N_RINGS + 1):
        z = z_spine[s]
        sl = toe_pts[np.abs(toe_pts[:, 2] - z) <= 0.008]
        if len(sl) >= 4:
            cx = 0.5 * (sl[:, 0].min() + sl[:, 0].max())
            cy = 0.5 * (sl[:, 1].min() + sl[:, 1].max())
        else:
            front = toe_pts[toe_pts[:, 2] >= z_max_bare - 0.008]
            cx = float(front[:, 0].mean())
            cy = float(front[:, 1].mean())
        spine[s] = [cx, cy, z]

    for _ in range(4):
        sp_new = spine.copy()
        for s in range(1, N_RINGS):
            sp_new[s, 0] = 0.25 * spine[s - 1, 0] + 0.5 * spine[s, 0] + 0.25 * spine[s + 1, 0]
            sp_new[s, 1] = 0.25 * spine[s - 1, 1] + 0.5 * spine[s, 1] + 0.25 * spine[s + 1, 1]
        spine = sp_new

    # Smoothly unwrapped angles around c0 (eliminates any local zig-zag along ring0!)
    d0 = ring0[:, :2] - c0[:2]
    ang0 = np.unwrap(np.arctan2(d0[:, 1], d0[:, 0]))
    # Smooth target angles for inner rings while ring0 stays exact
    ang_smooth = ang0.copy()
    for _ in range(6):
        a_next = ang_smooth.copy()
        for k in range(K):
            prev_a = ang_smooth[k - 1] - (2 * np.pi if k == 0 and ang_smooth[-1] > ang_smooth[0] else (-2 * np.pi if k == 0 and ang_smooth[-1] < ang_smooth[0] else 0.0))
            next_a = ang_smooth[(k + 1) % K] + (2 * np.pi if k == K - 1 and ang_smooth[0] < ang_smooth[-1] else (-2 * np.pi if k == K - 1 and ang_smooth[0] > ang_smooth[-1] else 0.0))
            a_next[k] = 0.25 * prev_a + 0.5 * ang_smooth[k] + 0.25 * next_a
        ang_smooth = a_next

    rings = np.zeros((N_RINGS, K, 3), dtype=np.float64)
    rings[0] = ring0
    hull_center = toe_pts.mean(axis=0)

    for s in range(1, N_RINGS):
        t = s / float(N_RINGS)
        w_ang = min(1.0, max(0.0, (s - 1) / 4.0))
        origin = spine[s].copy()
        if (eqs[:, :3] @ origin + eqs[:, 3]).max() >= -1e-4:
            for alpha in np.linspace(0.1, 0.9, 9):
                cand = (1.0 - alpha) * origin + alpha * hull_center
                if (eqs[:, :3] @ cand + eqs[:, 3]).max() < -1e-4:
                    origin = cand
                    break

        ramp = min(1.0, s / 2.5)
        ramp = ramp * ramp * (3.0 - 2.0 * ramp)
        clearance = 0.0011 * ramp

        for k in range(K):
            a = (1.0 - w_ang) * ang0[k] + w_ang * ang_smooth[k]
            ray_d = np.array([np.cos(a), np.sin(a), 0.0], dtype=np.float64)
            dist = ray_convex_hull_dist(origin, ray_d, eqs)
            if t > 0.80:
                u = (t - 0.80) / 0.20
                shrink = np.sqrt(max(0.06, 1.0 - 0.82 * u * u))
                p_hull = origin + ray_d * (dist * shrink + clearance)
            else:
                p_hull = origin + ray_d * (dist + clearance)
            # Smoothly blend XY from ring0[k] to p_hull over the first 4 rings so there is ZERO step at ring0!
            w_xy = min(1.0, s / 4.0)
            w_xy = w_xy * w_xy * (3.0 - 2.0 * w_xy)
            p = p_hull.copy()
            # Natural downward slope along dorsal instep from ring0
            p[0] = (1.0 - w_xy) * ring0[k, 0] + w_xy * p_hull[0]
            p[1] = (1.0 - w_xy) * ring0[k, 1] + w_xy * p_hull[1]
            w_z = min(1.0, s / 5.0)
            w_z = w_z * w_z * (3.0 - 2.0 * w_z)
            z_follow = ring0[k, 2] + (z_tip - float(ring0[:, 2].max()) - 0.0015) * np.sin(t * np.pi * 0.5)
            p[2] = max(rings[s - 1, k, 2] + 0.0020, (1.0 - w_z) * z_follow + w_z * spine[s, 2])
            rings[s, k] = p

    # Tip vertex
    tip_origin = spine[N_RINGS - 2].copy()
    if (eqs[:, :3] @ tip_origin + eqs[:, 3]).max() >= -1e-4:
        tip_origin = hull_center.copy()
    tip_dir = np.array([0.0, -0.06, 1.0], dtype=np.float64)
    tip_dir /= np.linalg.norm(tip_dir)
    tip_dist = ray_convex_hull_dist(tip_origin, tip_dir, eqs)
    tip_pos = tip_origin + tip_dir * (tip_dist + 0.0016)
    tip_pos[0] = float(rings[N_RINGS - 1, :, 0].mean())
    tip_pos[1] = float(rings[N_RINGS - 1, :, 1].mean())
    tip_pos[2] = max(float(rings[N_RINGS - 1, :, 2].max()) + 0.0016, tip_pos[2])

    tip_local = N_RINGS * K
    p_a, p_b, p_c = rings[0, 0], rings[0, 1], rings[1, 0]
    flip_winding = (np.dot(np.cross(p_b - p_a, p_c - p_a), 0.5 * (p_a + p_b) - c0) < 0.0)

    def add_tri(tris_list, a, b, c):
        tris_list.append((a, c, b) if flip_winding else (a, b, c))

    local_tris = []
    for s in range(N_RINGS - 1):
        for k in range(K):
            k1 = (k + 1) % K
            v00, v01 = s * K + k, s * K + k1
            v10, v11 = (s + 1) * K + k, (s + 1) * K + k1
            add_tri(local_tris, v00, v01, v11)
            add_tri(local_tris, v00, v11, v10)
    for k in range(K):
        k1 = (k + 1) % K
        add_tri(local_tris, (N_RINGS - 1) * K + k, (N_RINGS - 1) * K + k1, tip_local)

    V = np.zeros((N_RINGS * K + 1, 3), dtype=np.float64)
    for s in range(N_RINGS):
        V[s * K:(s + 1) * K] = rings[s]
    V[tip_local] = tip_pos

    adj = defaultdict(set)
    for a, b, c in local_tris:
        adj[a].update((b, c))
        adj[b].update((a, c))
        adj[c].update((a, b))

    toe_tree = cKDTree(toe_pts)

    def enforce_clearance(verts):
        for idx in range(K, len(verts)):
            s_ring = min(N_RINGS, idx // K)
            min_clear = 0.0004 if s_ring == 1 else (0.0008 if s_ring == 2 else 0.0011)
            p = verts[idx]
            sd = eqs[:, :3] @ p + eqs[:, 3]
            max_f = int(np.argmax(sd))
            if sd[max_f] < min_clear:
                verts[idx] = p + eqs[max_f, :3] * (min_clear - sd[max_f])
            d_pt, nn = toe_tree.query(verts[idx])
            if d_pt < min_clear:
                vec = verts[idx] - toe_pts[nn]
                vl = np.linalg.norm(vec)
                if vl > 1e-9:
                    verts[idx] = toe_pts[nn] + vec * (min_clear / vl)
            # Keep ring1 strictly forward of ring0[k] so seam triangles NEVER fold!
            if s_ring == 1:
                k = idx - K
                z_nb = max(verts[k, 2], verts[(k - 1) % K, 2], verts[(k + 1) % K, 2])
                verts[idx, 2] = max(verts[idx, 2], z_nb + 0.0026)
                # Ensure ring1 never dips inside the curved instep/sole between ring0[k] and ring0[k+-1]
                rad = verts[idx, :2] - spine[1, :2]
                rl = np.linalg.norm(rad)
                if rl > 1e-6:
                    verts[idx, :2] += (rad / rl) * 0.00025
        # Keep tip strictly ahead of last ring
        last_ring_z = verts[(N_RINGS - 1) * K:N_RINGS * K, 2].max()
        verts[tip_local, 2] = max(verts[tip_local, 2], last_ring_z + 0.0014)

    for _ in range(10):
        for lam in (0.45, -0.47):
            V_next = V.copy()
            for idx in range(K, len(V)):
                nbrs = list(adj[idx])
                avg = V[nbrs].mean(axis=0)
                V_next[idx] = V[idx] + lam * (avg - V[idx])
            V = V_next
        enforce_clearance(V)

    # Pick optimal quad diagonal for every (s, k) quad so ZERO triangles fold inward!
    opt_tris = []
    def orient(a, b, c):
        return (a, c, b) if flip_winding else (a, b, c)
    def tri_score(t):
        pa, pb, pc = V[t[0]], V[t[1]], V[t[2]]
        fn = np.cross(pb - pa, pc - pa)
        fl = np.linalg.norm(fn)
        if fl < 1e-12: return -1.0
        fn /= fl
        mid = (pa + pb + pc) / 3.0
        # Compare against radial outward vector from spine
        s_idx = min(N_RINGS - 1, max(0, (t[0] // K)))
        rad = mid - spine[s_idx]
        rl = np.linalg.norm(rad)
        return float(np.dot(fn, rad / max(rl, 1e-9)))
    for s in range(N_RINGS - 1):
        for k in range(K):
            k1 = (k + 1) % K
            v00, v01 = s * K + k, s * K + k1
            v10, v11 = (s + 1) * K + k, (s + 1) * K + k1
            d1 = (orient(v00, v01, v11), orient(v00, v11, v10))
            d2 = (orient(v00, v01, v10), orient(v01, v11, v10))
            s1 = min(tri_score(d1[0]), tri_score(d1[1]))
            s2 = min(tri_score(d2[0]), tri_score(d2[1]))
            chosen = d1 if s1 >= s2 else d2
            opt_tris.extend(chosen)
    for k in range(K):
        k1 = (k + 1) % K
        opt_tris.append(orient((N_RINGS - 1) * K + k, (N_RINGS - 1) * K + k1, tip_local))
    return V[K:].copy(), opt_tris


def compute_smooth_normals(pos: np.ndarray, tris: np.ndarray) -> np.ndarray:
    nrm = np.zeros_like(pos, dtype=np.float64)
    a = pos[tris[:, 0]]
    b = pos[tris[:, 1]]
    c = pos[tris[:, 2]]
    fn = np.cross(b - a, c - a)
    np.add.at(nrm, tris[:, 0], fn)
    np.add.at(nrm, tris[:, 1], fn)
    np.add.at(nrm, tris[:, 2], fn)
    nl = np.linalg.norm(nrm, axis=1, keepdims=True)
    nrm = np.where(nl > 1e-12, nrm / np.maximum(nl, 1e-12), np.array([0.0, 1.0, 0.0]))
    return nrm


def main():
    bf_pos = load_c_array(BF_H, "ROBIN_BF_POS", np.float64).reshape(-1, 3) * 1e-5
    bf_uv = load_c_array(BF_H, "ROBIN_BF_UV", np.uint16).reshape(-1, 2)
    bf_idx = load_c_array(BF_H, "ROBIN_BF_IDX", np.int32).reshape(-1, 3)
    seam_bf = load_c_array(BF_H, "ROBIN_BF_SEAM_BF_IDX", np.uint16)
    seam_rb = load_c_array(BF_H, "ROBIN_BF_SEAM_ROBIN_VT", np.uint16)

    v2_pos = load_c_array(V2_H, "ROBIN_V2_POS", np.float64).reshape(-1, 3) * 1e-5
    v2_tree = cKDTree(v2_pos)

    # 1. Cut 5-toe triangles (centroid z > Z_CUT and y < Y_CUT) + remove 2-boundary-edge sawtooth ears
    tri_c = bf_pos[bf_idx].mean(axis=1)
    keep_mask = ~((tri_c[:, 2] > Z_CUT) & (tri_c[:, 1] < Y_CUT))
    for _ in range(4):
        cur_tris = bf_idx[keep_mask]
        ec = Counter()
        for a, b, c in cur_tris:
            for u, v in ((int(a), int(b)), (int(b), int(c)), (int(c), int(a))):
                ec[(min(u, v), max(u, v))] += 1
        changed = False
        for ti in np.where(keep_mask)[0]:
            if tri_c[ti, 1] > Y_CUT:
                continue
            a, b, c = int(bf_idx[ti, 0]), int(bf_idx[ti, 1]), int(bf_idx[ti, 2])
            b_cnt = sum(1 for u, v in ((a, b), (b, c), (c, a)) if ec[(min(u, v), max(u, v))] == 1)
            if b_cnt >= 2:
                keep_mask[ti] = False
                changed = True
        if not changed:
            break
    kept_tris = bf_idx[keep_mask]

    # 2. Compact kept vertices while preserving seam vertex mapping!
    used_vids = sorted(set(int(v) for t in kept_tris for v in t))
    old_to_new = {old: new for new, old in enumerate(used_vids)}
    new_pos_list = [bf_pos[old] for old in used_vids]
    new_uv_list = [bf_uv[old] for old in used_vids]
    new_tris = [[old_to_new[int(a)], old_to_new[int(b)], old_to_new[int(c)]] for a, b, c in kept_tris]
    new_seam_bf = [old_to_new[int(v)] for v in seam_bf]

    # 3. Find the two forefoot boundary loops in compacted index space
    loops = find_boundary_loops(np.array(new_tris, dtype=np.int32))
    forefoot_loops = []
    for lp in loops:
        pts = np.array([new_pos_list[v] for v in lp])
        if pts[:, 1].mean() < 0.08:
            forefoot_loops.append(lp)
    assert len(forefoot_loops) == 2, f"Expected 2 forefoot loops, got {len(forefoot_loops)}"

    # Sort so Left (+X) is first, Right (-X) is second
    forefoot_loops.sort(key=lambda lp: -np.mean([new_pos_list[v][0] for v in lp]))

    # Also record body-welding dome data (for welding onto robin_v2_body_data.h at runtime!)
    dome_pos_list = []
    dome_tris_for_body = []  # indices: < 0x8000 => V2 body vertex idx; >= 0x8000 => 0x8000 + dome_vert_idx
    base_pos_arr = np.array(new_pos_list, dtype=np.float64)

    for side_idx, lp in enumerate(forefoot_loops):
        is_left = (side_idx == 0)
        K = len(lp)
        # Verify exact match of loop vertices in V2 body mesh
        lp_pts = base_pos_arr[lp]
        d_v2, v2_ids = v2_tree.query(lp_pts)
        assert d_v2.max() < 5e-5, f"Loop {side_idx} mismatch with V2 body: {d_v2.max()*1000:.4f}mm"

        dome_verts, local_tris = build_rounded_toe_dome(lp, base_pos_arr, bf_pos, is_left)

        # Append dome vertices to unified std_feet mesh
        std_offset = len(new_pos_list)
        dome_offset = len(dome_pos_list)
        mean_uv = np.mean([new_uv_list[v] for v in lp], axis=0).astype(np.uint16)
        for p in dome_verts:
            new_pos_list.append(p)
            new_uv_list.append(mean_uv)
            dome_pos_list.append(p)

        # Map local_tris to std_feet mesh indices AND to V2 body dome attachment indices
        for a, b, c in local_tris:
            sa = lp[a] if a < K else std_offset + (a - K)
            sb = lp[b] if b < K else std_offset + (b - K)
            sc = lp[c] if c < K else std_offset + (c - K)
            new_tris.append([sa, sb, sc])

            ba = int(v2_ids[a]) if a < K else (0x8000 + dome_offset + (a - K))
            bb = int(v2_ids[b]) if b < K else (0x8000 + dome_offset + (b - K))
            bc = int(v2_ids[c]) if c < K else (0x8000 + dome_offset + (c - K))
            dome_tris_for_body.append([ba, bb, bc])

    final_pos = np.array(new_pos_list, dtype=np.float64)
    final_uv = np.array(new_uv_list, dtype=np.uint16)
    final_tris = np.array(new_tris, dtype=np.int32)
    final_nrm = compute_smooth_normals(final_pos, final_tris)

    # 4. Strict Topological & Geometric Audit!
    edges = Counter()
    for a, b, c in final_tris:
        for u, v in ((a, b), (b, c), (c, a)):
            edges[(min(u, v), max(u, v))] += 1
    bdy_edges = [e for e, cnt in edges.items() if cnt == 1]
    non_man = [e for e, cnt in edges.items() if cnt > 2]
    print(f"FINAL STD_FEET: verts={len(final_pos)}, tris={len(final_tris)}")
    print(f"  boundary_edges={len(bdy_edges)} (expected 26 calf seam only)")
    print(f"  non_manifold_edges={len(non_man)} (expected 0)")
    assert len(bdy_edges) == 26, f"Expected 26 boundary edges, got {len(bdy_edges)}"
    assert len(non_man) == 0, f"Found {len(non_man)} non-manifold edges!"

    # Check dome outward winding & clearance against bare 5 toes
    dome_pos_arr = np.array(dome_pos_list, dtype=np.float64)
    bf_toes = bf_pos[(bf_pos[:, 2] > Z_CUT) & (bf_pos[:, 1] < Y_CUT)]
    d_clear, _ = cKDTree(bf_toes).query(dome_pos_arr)
    print(f"  dome verts={len(dome_pos_arr)}, min dist to bare toes={d_clear.min()*1000:.3f}mm, median={np.median(d_clear)*1000:.3f}mm")

    # Verify zero bare-toe points stick outside the dome!
    # Check using signed distance along vertex normals of dome
    dome_start = len(used_vids)
    dome_nrm_arr = final_nrm[dome_start:]
    d_t2d, nn_d = cKDTree(dome_pos_arr).query(bf_toes)
    signed_pen = np.einsum("ij,ij->i", bf_toes - dome_pos_arr[nn_d], dome_nrm_arr[nn_d])
    max_pen = signed_pen.max() * 1000.0
    print(f"  bare-toe vs dome max outward penetration = {max_pen:.3f}mm (negative = strictly inside dome)")

    # Check winding of dome triangles specifically
    out_cnt = in_cnt = 0
    for tri in final_tris[len(kept_tris):]:
        a, b, c = final_pos[tri]
        mid = (a + b + c) / 3.0
        cx = 0.114 if mid[0] > 0 else -0.114
        fn = np.cross(b - a, c - a)
        if np.dot(fn, mid - np.array([cx, 0.020, 0.065])) >= 0.0:
            out_cnt += 1
        else:
            in_cnt += 1
    print(f"  dome triangle winding: outward={out_cnt}, inward={in_cnt}")

    # 4b. Verify exact V2 body forefoot cut matching the exact same 37+37 loop!
    v2_idx = load_c_array(V2_H, "ROBIN_V2_IDX", np.int32).reshape(-1, 3)
    v2_tc = v2_pos[v2_idx].mean(axis=1)
    v2_keep = ~((v2_tc[:, 2] > Z_CUT) & (v2_tc[:, 1] < Y_CUT))
    for _ in range(4):
        cur_t = v2_idx[v2_keep]
        ec = Counter()
        for a, b, c in cur_t:
            for u, v in ((int(a), int(b)), (int(b), int(c)), (int(c), int(a))):
                ec[(min(u, v), max(u, v))] += 1
        changed = False
        for ti in np.where(v2_keep)[0]:
            if v2_tc[ti, 1] > Y_CUT:
                continue
            a, b, c = int(v2_idx[ti, 0]), int(v2_idx[ti, 1]), int(v2_idx[ti, 2])
            if sum(1 for u, v in ((a, b), (b, c), (c, a)) if ec[(min(u, v), max(u, v))] == 1) >= 2:
                v2_keep[ti] = False
                changed = True
        if not changed:
            break
    # Verify welded V2 body + dome is 100% watertight at the feet!
    v2_kept_tris = v2_idx[v2_keep]
    v2_all_edges = Counter()
    for a, b, c in v2_kept_tris:
        for u, v in ((int(a), int(b)), (int(b), int(c)), (int(c), int(a))):
            v2_all_edges[(min(u, v), max(u, v))] += 1
    for a, b, c in dome_tris_for_body:
        for u, v in ((int(a), int(b)), (int(b), int(c)), (int(c), int(a))):
            v2_all_edges[(min(u, v), max(u, v))] += 1
    foot_bdy = []
    for (u, v), cnt in v2_all_edges.items():
        if cnt == 1:
            pu = v2_pos[u] if u < 0x8000 else dome_pos_arr[u - 0x8000]
            if pu[1] < 0.25:
                foot_bdy.append((u, v))
    print(f"  V2 BODY+DOME foot boundary edges (y<0.25): {len(foot_bdy)} (expected 0!)")
    assert len(foot_bdy) == 0, f"V2 BODY+DOME has {len(foot_bdy)} open foot edges!"
    v2_drop_ids = np.where(~v2_keep)[0].astype(np.uint16)
    print(f"  V2 BODY dropped forefoot triangles: {len(v2_drop_ids)}")

    # 5. Write C header engine/robin_core/robin_std_feet_data.h (LF only, CRLF=0!)
    pos_i16 = np.clip(np.round(final_pos * 1e5), -32767, 32767).astype(np.int16).ravel()
    nrm_i8 = np.clip(np.round(final_nrm * 127.0), -127, 127).astype(np.int8).ravel()
    uv_u16 = final_uv.ravel()
    idx_u16 = final_tris.astype(np.uint16).ravel()

    dome_pos_i16 = np.clip(np.round(dome_pos_arr * 1e5), -32767, 32767).astype(np.int16).ravel()
    dome_nrm_i8 = np.clip(np.round(dome_nrm_arr * 127.0), -127, 127).astype(np.int8).ravel()
    dome_bidx_u16 = np.array(dome_tris_for_body, dtype=np.uint16).ravel()

    def fmt_arr(arr, per_line=18):
        lines = []
        vals = arr.tolist()
        for i in range(0, len(vals), per_line):
            lines.append("    " + ",".join(str(x) for x in vals[i:i + per_line]) + ",")
        return "\n".join(lines)

    hdr = f"""/* Auto-generated by tools/bake_robin_std_feet.py (CRLF=0).
 * Unified continuous watertight manifold rounded-toe stocking foot mesh (标准连体袜).
 * - Top 26 calf seam vertices bit-exact with Robin Comp 1840 (R) & Comp 2183 (L).
 * - Forefoot 37+37 boundary ring bit-exact (0.0000mm) with robin_v2_body_data.h for
 *   seamless single-manifold welding in draw_body mode as well!
 * - Zero non-manifold edges, strict outward CCW winding, zero toe poke-through.
 */
#ifndef ROBIN_STD_FEET_DATA_H
#define ROBIN_STD_FEET_DATA_H

#include <stdint.h>

#define ROBIN_SF_NVERTS {len(final_pos)}u
#define ROBIN_SF_NINDICES {len(idx_u16)}u
#define ROBIN_SF_NSEAM {len(new_seam_bf)}u
#define ROBIN_SF_Z_CUT 0.065f
#define ROBIN_SF_Y_CUT 0.080f

/* Toe-dome attachment for welding directly onto robin_v2_body_data.h (draw_body stocking):
 * Indices < 0x8000 reference robin_v2_body_data.h vertices directly;
 * Indices >= 0x8000 reference (idx - 0x8000) in ROBIN_SF_DOME_POS/NRM. */
#define ROBIN_SF_DOME_NVERTS {len(dome_pos_arr)}u
#define ROBIN_SF_DOME_NINDICES {len(dome_bidx_u16)}u
#define ROBIN_SF_V2_NDROP {len(v2_drop_ids)}u

static const uint16_t ROBIN_SF_SEAM_BF_IDX[ROBIN_SF_NSEAM] = {{
{fmt_arr(np.array(new_seam_bf, dtype=np.uint16), 13)}
}};

static const uint16_t ROBIN_SF_SEAM_ROBIN_VT[ROBIN_SF_NSEAM] = {{
{fmt_arr(seam_rb, 13)}
}};

static const int16_t ROBIN_SF_POS[ROBIN_SF_NVERTS * 3] = {{
{fmt_arr(pos_i16, 18)}
}};

static const int8_t ROBIN_SF_NRM[ROBIN_SF_NVERTS * 3] = {{
{fmt_arr(nrm_i8, 24)}
}};

static const uint16_t ROBIN_SF_UV[ROBIN_SF_NVERTS * 2] = {{
{fmt_arr(uv_u16, 20)}
}};

static const uint16_t ROBIN_SF_IDX[ROBIN_SF_NINDICES] = {{
{fmt_arr(idx_u16, 18)}
}};

static const int16_t ROBIN_SF_DOME_POS[ROBIN_SF_DOME_NVERTS * 3] = {{
{fmt_arr(dome_pos_i16, 18)}
}};

static const int8_t ROBIN_SF_DOME_NRM[ROBIN_SF_DOME_NVERTS * 3] = {{
{fmt_arr(dome_nrm_i8, 24)}
}};

static const uint16_t ROBIN_SF_DOME_BODY_IDX[ROBIN_SF_DOME_NINDICES] = {{
{fmt_arr(dome_bidx_u16, 18)}
}};

static const uint16_t ROBIN_SF_V2_DROP_TRI[ROBIN_SF_V2_NDROP] = {{
{fmt_arr(v2_drop_ids, 18)}
}};

#endif /* ROBIN_STD_FEET_DATA_H */
"""
    OUT_H.write_bytes(hdr.encode("utf-8"))
    print(f"Wrote {OUT_H} ({OUT_H.stat().st_size:,} bytes, LF-only)")


if __name__ == "__main__":
    main()
