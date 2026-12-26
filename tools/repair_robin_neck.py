"""Top-only neck-gap repair for the 1.51 body shell (v3.9.9)."""
import re
from pathlib import Path
import numpy as np

def repair_robin_neck_gap(header_path):
    hp = Path(header_path); s = hp.read_text(encoding='utf-8')
    def getarr(name):
        m = re.search(r'ROBIN_BB_' + name + r'\[\]\s*=\s*\{(.*?)\};', s, re.S)
        return np.array([int(x) for x in m.group(1).replace('\n', '').split(',') if x.strip()])
    pos = getarr('POS').reshape(-1, 3).astype(np.float64) / 1e5
    idx = getarr('IDX').reshape(-1, 3)
    m = (pos[:, 1] > 1.27) & (np.abs(pos[:, 0]) < 0.065)
    y = pos[m, 1]; t = np.clip((y - 1.27) / (1.352 - 1.27), 0.0, 1.0)
    k = 1.0 + 2.5 * t * t
    y2 = 1.27 + (y - 1.27) * 1.85
    pos[m, 0] *= k; pos[m, 2] = -0.025 + (pos[m, 2] + 0.025) * k; pos[m, 1] = y2
    n = np.zeros_like(pos); v0 = pos[idx[:, 0]]; v1 = pos[idx[:, 1]]; v2 = pos[idx[:, 2]]
    fn = np.cross(v1 - v0, v2 - v0); fn /= (np.linalg.norm(fn, axis=1, keepdims=True) + 1e-20)
    for kk in range(3): np.add.at(n, idx[:, kk], fn)
    ln = np.linalg.norm(n, axis=1, keepdims=True); n /= np.maximum(ln, 1e-9); n[ln[:, 0] < 1e-9] = [0, 0, 1]
    def fmt(vals, per=18):
        vals = [str(int(v)) for v in vals]
        return '\n'.join('    ' + ','.join(vals[i:i + per]) + ',' for i in range(0, len(vals), per)).rstrip(',')
    posq = np.clip(np.round(pos * 1e5), -2000000000, 2000000000).astype(np.int64).reshape(-1).tolist()
    nrmq = np.clip(np.round(n * 127), -127, 127).astype(np.int8).reshape(-1).tolist()
    s = re.sub(r'(static const int32_t ROBIN_BB_POS\[\] = \{).*?(\};)', lambda m: m.group(1) + '\n' + fmt(posq) + '\n' + m.group(2), s, count=1, flags=re.S)
    s = re.sub(r'(static const int8_t ROBIN_BB_NRM\[\] = \{).*?(\};)', lambda m: m.group(1) + '\n' + fmt(nrmq) + '\n' + m.group(2), s, count=1, flags=re.S)
    hp.write_text(s, encoding='utf-8', newline='\n')
    print('neck gap repair applied:', int(m.sum()), 'verts')