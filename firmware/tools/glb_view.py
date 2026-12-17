#!/usr/bin/env python3
"""Rendu de contrôle du modèle source : glb_view.py modele.glb sortie.png"""
import math, sys
import numpy as np
from PIL import Image
sys.path.insert(0, __file__.rsplit('/', 1)[0])
import glb

parts, mats, images = glb.load(sys.argv[1])
allp = np.concatenate([p[2].reshape(-1, 3) for p in parts])
lo, hi = allp.min(0), allp.max(0)
mid = (lo + hi) / 2
print('bornes', lo.round(2), hi.round(2))
for i, m in enumerate(mats):
    if m['image'] is not None:
        im = images[m['image']]
        print(i, m['name'], '->', m['image'], im[0], im[1].shape[:2])

W, H = 640, 400
sheet = Image.new('RGB', (W * 2, H * 2))
for view, (yaw, pitch) in enumerate([(35, 14), (145, 16), (90, 4), (180, 12)]):
    ya, pi = math.radians(yaw), math.radians(pitch)
    fwd = -np.array([math.sin(ya) * math.cos(pi), math.sin(pi), math.cos(ya) * math.cos(pi)])
    right = np.cross(fwd, [0, 1, 0]); right /= np.linalg.norm(right)
    up = np.cross(right, fwd)
    img = np.zeros((H, W, 3), np.float32) + (30, 36, 48)
    zb = np.full((H, W), np.inf)
    scale = W / (np.linalg.norm((hi - lo)[[0, 2]]) * 1.02)
    for name, mi, pos, uv in parts:
        m = mats[mi]
        if m['alpha'] == 'BLEND' and 'glass' in m['name']:
            base = np.array([40, 50, 62.])
        else:
            base = None
        rel = pos - mid
        xs = W / 2 + (rel @ right) * scale
        ys = H / 2 - (rel @ up) * scale
        zs = rel @ fwd
        nrm = np.cross(pos[:, 1] - pos[:, 0], pos[:, 2] - pos[:, 0])
        nrm /= np.linalg.norm(nrm, axis=1)[:, None] + 1e-12
        light = 0.45 + 0.55 * np.abs(nrm @ np.array([0.35, 0.8, 0.45]))
        tex = images[m['image']][1] if m['image'] is not None else None
        col = np.array(m['color'][:3]) ** (1 / 2.2) * 255
        for t in range(len(pos)):
            x, y, z = xs[t], ys[t], zs[t]
            x0, x1 = max(int(x.min()), 0), min(int(x.max()) + 2, W)
            y0, y1 = max(int(y.min()), 0), min(int(y.max()) + 2, H)
            area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0])
            if x1 <= x0 or y1 <= y0 or abs(area) < 1e-9:
                continue
            gx, gy = np.meshgrid(np.arange(x0, x1) + 0.5, np.arange(y0, y1) + 0.5)
            w0 = ((x[1] - gx) * (y[2] - gy) - (x[2] - gx) * (y[1] - gy)) / area
            w1 = ((x[2] - gx) * (y[0] - gy) - (x[0] - gx) * (y[2] - gy)) / area
            w2 = 1 - w0 - w1
            zz = w0 * z[0] + w1 * z[1] + w2 * z[2]
            sub = zb[y0:y1, x0:x1]
            hit = (w0 >= -1e-6) & (w1 >= -1e-6) & (w2 >= -1e-6) & (zz < sub)
            if not hit.any():
                continue
            c = np.broadcast_to(col if base is None else base, hit.shape + (3,))
            if tex is not None and base is None:
                u = (w0 * uv[t, 0, 0] + w1 * uv[t, 1, 0] + w2 * uv[t, 2, 0]) % 1
                v = (w0 * uv[t, 0, 1] + w1 * uv[t, 1, 1] + w2 * uv[t, 2, 1]) % 1
                th, tw = tex.shape[:2]
                c = tex[(v * (th - 1)).astype(int), (u * (tw - 1)).astype(int), :3] * np.array(m['color'][:3]) ** (1 / 2.2)
            sub[hit] = zz[hit]
            img[y0:y1, x0:x1][hit] = c[hit] * light[t]
    sheet.paste(Image.fromarray(np.clip(img, 0, 255).astype(np.uint8)), ((view % 2) * W, (view // 2) * H))
sheet.save(sys.argv[2])
