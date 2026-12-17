#!/usr/bin/env python3
"""Compresse les images de make_anim (palette de 256 couleurs par animation, zones vides sautées)."""
import hashlib, struct, sys
import numpy as np

FRAMES = [16, 16, 16, 16, 16, 20, 20, 48]          # comme ANIM_FRAMES (src/core/anim.h)
W, H = 325, 205

def palette(px, rng):
    sample = px[rng.choice(len(px), min(len(px), 30000), replace=False)].astype(np.float32)
    centers = sample[rng.choice(len(sample), 256, replace=False)].copy()
    for _ in range(14):
        idx = nearest(sample, centers)
        n = np.bincount(idx, minlength=256)
        for c in range(4):
            s = np.bincount(idx, weights=sample[:, c], minlength=256)
            centers[:, c] = np.where(n > 0, s / np.maximum(n, 1), centers[:, c])
    return centers

def nearest(px, centers):
    out = np.empty(len(px), np.int64)
    c2 = (centers ** 2).sum(1)
    for i in range(0, len(px), 20000):
        p = px[i:i + 20000].astype(np.float32)
        out[i:i + 20000] = np.argmin(c2 - 2 * p @ centers.T, axis=1)
    return out

raw = np.fromfile(sys.argv[1], np.uint8).reshape(-1, H, W, 4)
assert len(raw) == sum(FRAMES)
rng = np.random.default_rng(1)
head = 8 + len(FRAMES) * 12
blob = bytearray(head)
struct.pack_into('<4sI', blob, 0, b'LAN1', len(FRAMES))
at = 0
for a, n in enumerate(FRAMES):
    frames = raw[at:at + n]; at += n
    used = frames[frames[..., 3] > 0]
    pal = palette(used, rng)
    while len(blob) % 4: blob.append(0)
    pal_at = len(blob)
    q = np.clip(pal + 0.5, 0, 255).astype(int)
    c565 = ((q[:, 0] * 31 + 127) // 255 << 11) | ((q[:, 1] * 63 + 127) // 255 << 5) | ((q[:, 2] * 31 + 127) // 255)
    blob += struct.pack('<256H', *c565) + struct.pack('<256H', *q[:, 3])
    offsets = []
    for im in frames:
        mask = im[..., 3] > 0
        ys, xs = np.nonzero(mask)
        x0, x1, y0, y1 = xs.min(), xs.max() + 1, ys.min(), ys.max() + 1
        idx = np.zeros((H, W), np.uint8)
        idx[mask] = nearest(im[mask], pal)
        offsets.append(len(blob))
        blob += struct.pack('<4H', x0, y0, x1 - x0, y1 - y0)
        for y in range(y0, y1):
            x = x0
            while x < x1:
                s = x
                while s < x1 and not mask[y, s]: s += 1
                e = s
                while e < x1 and mask[y, e]: e += 1
                blob += struct.pack('<HH', s - x, e - s) + idx[y, s:e].tobytes()
                x = e
    while len(blob) % 4: blob.append(0)
    table = len(blob)
    blob += struct.pack('<%dI' % n, *offsets)
    struct.pack_into('<III', blob, 8 + a * 12, n, pal_at, table)
open(sys.argv[2], 'wb').write(blob)
open(sys.argv[3], 'w').write('// Généré par tools/make_anim.sh : empreinte de car_anim.bin\n// %s\n' % hashlib.sha256(blob).hexdigest())
print('%d images, %d Ko' % (len(raw), len(blob) // 1024))
