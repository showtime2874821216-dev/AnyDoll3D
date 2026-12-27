"""Native-glove-calibrated 1.51 finger shape/weight normalization (v3.9.7)."""
import re
from pathlib import Path
import numpy as np

FINGER_GLOVE_NORM = {
    'thumb':  {'f1': (0.372357, 0.909712, -0.017884), 'u': (0.392375, -0.708808, 0.586202), 'mn': 0.00333, 'mx': 0.08112, 'b1': 0.039525, 'b2': 0.062295},
    'index':  {'f1': (0.421467, 0.872109, -0.009926), 'u': (0.659386, -0.747538, 0.079976), 'mn': 0.00564, 'mx': 0.06451, 'b1': 0.029375, 'b2': 0.048425},
    'middle': {'f1': (0.422880, 0.874376, -0.025376), 'u': (0.681902, -0.731242, -0.017173), 'mn': 0.00698, 'mx': 0.07257, 'b1': 0.031125, 'b2': 0.052545},
    'ring':   {'f1': (0.418168, 0.874446, -0.040003), 'u': (0.669803, -0.729549, -0.138282), 'mn': 0.00349, 'mx': 0.06741, 'b1': 0.029400, 'b2': 0.050665},
    'pinky':  {'f1': (0.407609, 0.873817, -0.052230), 'u': (0.613291, -0.766211, -0.191821), 'mn': -0.00001, 'mx': 0.05511, 'b1': 0.023190, 'b2': 0.037645},
}

def _fmt(vals, per=18):
    vals = [str(int(v)) for v in vals]
    return '\n'.join('    ' + ','.join(vals[i:i + per]) + ',' for i in range(0, len(vals), per)).rstrip(',')

def normalize_fingers_to_glove_proportions(header_path):
    s = Path(header_path).read_text(encoding='utf-8')
    def getarr(name):
        m = re.search(r'ROBIN_BB_' + name + r'\[\]\s*=\s*\{(.*?)\};', s, re.S)
        return np.array([int(x) for x in m.group(1).replace('\n', '').split(',') if x.strip()])
    pos = getarr('POS').reshape(-1, 3).astype(np.float64) / 1e5
    bones = getarr('BONE').reshape(-1, 4).copy()
    wgt = getarr('WGT').reshape(-1, 4).astype(np.float64) / 255.0
    idx = getarr('IDX').reshape(-1, 3)
    order = ['thumb', 'index', 'middle', 'ring', 'pinky']
    h = 0.0038
    def smoothstep(x):
        x = np.clip(x, 0.0, 1.0)
        return x * x * (3.0 - 2.0 * x)
    for side, off in (('L', 0), ('R', 132)):
        for ci, nm in enumerate(order):
            d = FINGER_GLOVE_NORM[nm]
            ids = np.array([38, 39, 40]) + ci * 3 + off
            f1 = np.array(d['f1'], np.float64); u = np.array(d['u'], np.float64)
            if side == 'R':
                f1[0] *= -1.0; u[0] *= -1.0
            sel = np.isin(bones[:, 0], ids)
            ss = (pos[sel] - f1) @ u
            mn, mx = float(ss.min()), float(ss.max())
            sc = (d['mx'] - d['mn']) / (mx - mn); of = d['mn'] - sc * mn
            b1, b2 = d['b1'], d['b2']
            for vi in np.where(sel)[0]:
                old_s = float((pos[vi] - f1) @ u); ns = old_s * sc + of
                pos[vi] += u * (ns - old_s)
                w0 = 1.0 - smoothstep((ns - (b1 - h)) / (2.0 * h))
                w2 = smoothstep((ns - (b2 - h)) / (2.0 * h))
                w1 = max(0.0, 1.0 - w0 - w2)
                tw = sum(float(wgt[vi, k]) for k in range(4) if int(bones[vi, k]) in ids)
                dd = {int(bones[vi, k]): float(wgt[vi, k]) for k in range(4) if wgt[vi, k] > 0 and int(bones[vi, k]) not in ids}
                for bb, ww in zip(ids, (w0, w1, w2)):
                    if ww * tw > 1e-5:
                        dd[int(bb)] = dd.get(int(bb), 0.0) + ww * tw
                items = sorted(dd.items(), key=lambda kv: -kv[1])[:4]
                tot = sum(v for _, v in items) or 1.0
                bones[vi] = 0; wgt[vi] = 0
                for k, (bb, ww) in enumerate(items):
                    bones[vi, k] = bb; wgt[vi, k] = ww / tot
    n = np.zeros_like(pos)
    v0 = pos[idx[:, 0]]; v1 = pos[idx[:, 1]]; v2 = pos[idx[:, 2]]
    fn = np.cross(v1 - v0, v2 - v0)
    fn = fn / (np.linalg.norm(fn, axis=1, keepdims=True) + 1e-20)
    for k in range(3):
        np.add.at(n, idx[:, k], fn)
    ln = np.linalg.norm(n, axis=1, keepdims=True)
    n = n / np.maximum(ln, 1e-9)
    n[ln[:, 0] < 1e-9] = [0, 0, 1]
    posq = np.clip(np.round(pos * 1e5), -2000000000, 2000000000).astype(np.int64).reshape(-1).tolist()
    nrmq = np.clip(np.round(n * 127.0), -127, 127).astype(np.int8).reshape(-1).tolist()
    bq = bones.astype(np.int16).reshape(-1).tolist()
    wq = np.clip(np.round(wgt * 255.0), 0, 255).astype(np.uint8).reshape(-1).tolist()
    s = re.sub(r'(static const int32_t ROBIN_BB_POS\[\] = \{).*?(\};)', lambda m: m.group(1) + '\n' + _fmt(posq) + '\n' + m.group(2), s, count=1, flags=re.S)
    s = re.sub(r'(static const int8_t ROBIN_BB_NRM\[\] = \{).*?(\};)', lambda m: m.group(1) + '\n' + _fmt(nrmq) + '\n' + m.group(2), s, count=1, flags=re.S)
    s = re.sub(r'(static const int16_t ROBIN_BB_BONE\[\] = \{).*?(\};)', lambda m: m.group(1) + '\n' + _fmt(bq) + '\n' + m.group(2), s, count=1, flags=re.S)
    s = re.sub(r'(static const uint8_t ROBIN_BB_WGT\[\] = \{).*?(\};)', lambda m: m.group(1) + '\n' + _fmt(wq) + '\n' + m.group(2), s, count=1, flags=re.S)
    Path(header_path).write_text(s, encoding='utf-8', newline='\n')
    print('finger glove-proportion normalization applied')
