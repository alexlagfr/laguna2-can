#!/usr/bin/env python3
"""Convertit tools/model_src/laguna2_phase2.glb en src/assets/car_mesh.h : carrosserie allégée,
optiques détaillées (couleurs prises dans les textures), roues simplifiées, pas d'habitacle."""
import heapq, math, os, sys
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import glb

PAINT, GLASS, TIRE, RIM, BLACK, HEAD, TAIL, FOG, CHROME, INTERIOR = range(10)
BODY, DFL, DFR, DRL, DRR, HOOD, HATCH = range(7)
PLATE = 20                           # blanc, traité comme du chrome par le moteur
SCALE = 1.1666                       # le moteur attend une voiture de 5,47 unités de long
COLORS = {PAINT: (82, 82, 85), GLASS: (34, 46, 60), TIRE: (22, 23, 25), RIM: (184, 188, 194),
          BLACK: (28, 30, 34), FOG: (150, 160, 168), CHROME: (196, 200, 208), INTERIOR: (30, 32, 38), PLATE: (232, 234, 236)}
PARTS = {'door_lf_ok': DFL, 'door_rf_ok': DFR, 'door_lr_ok': DRL, 'door_rr_ok': DRR,
         'bonnet_ok': HOOD, 'boot_ok': HATCH}
TARGET = 5200                        # triangles de carrosserie après allègement

def classify(node, name):
    """Matière d'origine -> (classe, texture à échantillonner ?) ou None pour jeter."""
    n = name.lower()
    if node in ('Interior', 'Interior.001', 'dash', 'volan', 'gps', 'aptechka', 'interior', 'engine', 'int_glass') \
            or node.startswith('wheel'):
        return None
    if n in ('boot_ok.8', 'chassis.003', 'chassis.005'): return TAIL, True
    if n == 'fara_glass.0': return HEAD, True
    if n.startswith('headlight'): return FOG, False
    if 'glass' in n: return GLASS, False
    if n.startswith('primary') or n in ('chassis.0', 'chassis.2'): return PAINT, False
    if n in ('boot_ok.1', 'boot_ok.5', 'boot_ok.9', 'bump_front_ok.7'): return CHROME, False
    if n.startswith('door_') and n[-1] in '13467': return None      # garnitures intérieures
    if n in ('bump_front_ok.6', 'bump_rear_ok.2'): return PLATE, False
    if n in ('door_lf_ok.2', 'door_rf_ok.2'): return PAINT, False      # rétroviseurs couleur caisse
    return BLACK, False

def gltf_to_car(p):                  # x droite, y haut, -z avant  ->  x droite, y avant, z haut
    return np.stack([p[..., 0], -p[..., 2], p[..., 1]], -1) * SCALE

def texel(tex, uv):
    h, w = tex.shape[:2]
    u, v = uv[0] % 1, uv[1] % 1
    return tex[int(v * (h - 1)), int(u * (w - 1)), :3].astype(float)

def subdivide(tri, uv, limit):
    e = [np.linalg.norm(tri[(i + 1) % 3] - tri[i]) for i in range(3)]
    i = int(np.argmax(e))
    if e[i] <= limit:
        return [(tri, uv)]
    a, b, c = i, (i + 1) % 3, (i + 2) % 3
    m, mu = (tri[a] + tri[b]) / 2, (uv[a] + uv[b]) / 2
    return (subdivide(np.array([tri[a], m, tri[c]]), np.array([uv[a], mu, uv[c]]), limit) +
            subdivide(np.array([m, tri[b], tri[c]]), np.array([mu, uv[b], uv[c]]), limit))

# ---------------------------------------------------------------- allègement
def simplify(tris, classes, target):
    """Réduction par effondrement d'arêtes (quadriques) ; les contours entre matières sont retenus."""
    index, V, F = {}, [], []
    cls = []
    for t, c in zip(tris, classes):
        ids = []
        for p in t:
            k = tuple(np.round(p, 3))
            if k not in index:
                index[k] = len(V); V.append(np.array(p, float))
            ids.append(index[k])
        if len(set(ids)) == 3:
            F.append(ids); cls.append(c)
    Q = [np.zeros((4, 4)) for _ in V]
    def normal(a, b, c):
        n = np.cross(b - a, c - a); l = np.linalg.norm(n)
        return (n / l, l / 2) if l > 1e-12 else (np.zeros(3), 0)
    edges = {}
    for fi, f in enumerate(F):
        n, area = normal(*(V[i] for i in f))
        plane = np.append(n, -n @ V[f[0]])
        K = np.outer(plane, plane) * area
        for i in f:
            Q[i] += K
        for k in range(3):
            edges.setdefault(tuple(sorted((f[k], f[(k + 1) % 3]))), []).append(fi)
    for (a, b), fs in edges.items():
        if len(fs) == 2 and cls[fs[0]] == cls[fs[1]]:
            continue
        for fi in fs:                                   # plan perpendiculaire : tient le contour
            n, _ = normal(*(V[i] for i in F[fi]))
            d = V[b] - V[a]
            m = np.cross(d, n); l = np.linalg.norm(m)
            if l < 1e-12:
                continue
            m /= l
            plane = np.append(m, -m @ V[a])
            K = np.outer(plane, plane) * (d @ d) * 12
            Q[a] += K; Q[b] += K
    around = [set() for _ in V]
    for fi, f in enumerate(F):
        for i in f:
            around[i].add(fi)
    ver = [0] * len(V)
    alive = [True] * len(F)
    count = len(F)

    def cost(a, b):
        K = Q[a] + Q[b]
        best = None
        for p in (V[a], V[b], (V[a] + V[b]) / 2):
            h = np.append(p, 1)
            e = float(h @ K @ h)
            if best is None or e < best[0]:
                best = (e, p)
        return best

    heap = []
    def push(a, b):
        e, p = cost(a, b)
        heapq.heappush(heap, (e, a, b, ver[a], ver[b]))
    for a, b in edges:
        push(a, b)
    while heap and count > target:
        _, a, b, va, vb = heapq.heappop(heap)
        if ver[a] != va or ver[b] != vb:
            continue
        _, p = cost(a, b)
        ok = True
        for fi in around[a] | around[b]:
            f = F[fi]
            if a in f and b in f:
                continue
            old, _ar = normal(*(V[i] for i in f))
            new, ar = normal(*(p if i in (a, b) else V[i] for i in f))
            if ar == 0 or old @ new < 0.3:
                ok = False
                break
        if not ok:
            continue
        V[a] = p
        Q[a] = Q[a] + Q[b]
        for fi in list(around[b]):
            f = F[fi]
            if a in f:
                alive[fi] = False
                count -= 1
                for i in f:
                    around[i].discard(fi)
            else:
                F[fi] = [a if i == b else i for i in f]
                around[a].add(fi)
        around[b] = set()
        ver[a] += 1
        ver[b] += 1
        nbr = {i for fi in around[a] for i in F[fi]} - {a}
        for i in nbr:
            push(a, i)
    return [(np.array([V[i] for i in F[fi]]), cls[fi]) for fi in range(len(F)) if alive[fi]]

# ---------------------------------------------------------------- roues
def wheel(center, radius, width, side):
    out = []
    cx, cy, cz = center
    def pt(x, r, a):
        return np.array([cx + side * x, cy + r * math.cos(a), cz + r * math.sin(a)])
    def quad(a, b, c, d, mat):
        for t in ((a, b, c), (a, c, d)):
            t = np.array(t)
            n = np.cross(t[1] - t[0], t[2] - t[0])
            mid = t.mean(0) - np.array(center)
            outward = np.array([side, 0, 0]) if abs(n[0]) >= max(abs(n[1]), abs(n[2])) else np.array([0, mid[1], mid[2]])
            out.append((t if n @ outward >= 0 else t[[0, 2, 1]], mat))
    N, half = 20, width / 2
    for i in range(N):
        a, b = 2 * math.pi * i / N, 2 * math.pi * (i + 1) / N
        quad(pt(-half, radius, a), pt(half * 0.8, radius, a), pt(half * 0.8, radius, b), pt(-half, radius, b), TIRE)
        quad(pt(half * 0.8, radius, a), pt(half, radius * 0.70, a), pt(half, radius * 0.70, b), pt(half * 0.8, radius, b), TIRE)
        quad(pt(half, radius * 0.70, a), pt(half, radius * 0.62, a), pt(half, radius * 0.62, b), pt(half, radius * 0.70, b), RIM)
        quad(pt(half * 0.55, radius * 0.62, a), pt(half * 0.55, 0.01, a), pt(half * 0.55, 0.01, b), pt(half * 0.55, radius * 0.62, b), BLACK)
    for i in range(5):                                  # branches (les mêmes que l'animation, ui.cpp)
        a = 2 * math.pi * i / 5
        quad(pt(half * 0.97, radius * 0.15, a - 0.40), pt(half * 0.92, radius * 0.64, a - 0.16),
             pt(half * 0.92, radius * 0.64, a + 0.16), pt(half * 0.97, radius * 0.15, a + 0.40), RIM)
    for i in range(10):                                 # moyeu
        a, b = 2 * math.pi * i / 10, 2 * math.pi * (i + 1) / 10
        quad(pt(half, radius * 0.2, a), pt(half * 1.04, 0.01, a), pt(half * 1.04, 0.01, b), pt(half, radius * 0.2, b), CHROME)
    return out

def box(x0, x1, y0, y1, z0, z1, mat):
    v = [np.array((x, y, z), float) for x in (x0, x1) for y in (y0, y1) for z in (z0, z1)]
    faces = [(0,1,3,2), (4,6,7,5), (0,4,5,1), (2,3,7,6), (0,2,6,4), (1,5,7,3)]
    return [(np.array([v[f[k]] for k in t]), mat) for f in faces for t in ((0,1,2), (0,2,3))]

# ----------------------------------------------------------------
def main():
    parts, mats, images = glb.load(os.path.join(HERE, 'model_src', 'laguna2_phase2.glb'))
    body = {}       # pièce -> ([triangles], [classes])
    lamps = []      # (triangle, classe, couleur, pièce)
    wheels = []
    for node, mi, pos, uv in parts:
        P = gltf_to_car(pos)
        if node.startswith('wheel'):
            lo, hi = P.reshape(-1, 3).min(0), P.reshape(-1, 3).max(0)
            if hi[2] - lo[2] > 0.5:
                if not any(np.linalg.norm((lo + hi) / 2 - w[0]) < 0.2 for w in wheels):
                    wheels.append(((lo + hi) / 2, (hi[2] - lo[2]) / 2, hi[0] - lo[0]))
            continue
        c = classify(node, mats[mi]['name'])
        if c is None:
            continue
        cl, textured = c
        part = PARTS.get(node, BODY)
        if textured:
            tex = images[mats[mi]['image']][1]
            for t, u in zip(P, uv):
                for st, su in subdivide(t, u, 0.085 if cl == TAIL else 0.095):
                    col = np.mean([texel(tex, su.T @ np.array(w)) for w in
                                   ((1/3, 1/3, 1/3), (.6, .2, .2), (.2, .6, .2), (.2, .2, .6))], axis=0)
                    lamps.append((st, cl, col, part))
        elif cl == GLASS:                 # peu de triangles : gardées intactes, bords nets
            lamps.extend((t, cl, COLORS[GLASS], part) for t in P)
        else:
            g = body.setdefault(part, ([], []))
            g[0].extend(P); g[1].extend([cl] * len(P))

    total = sum(len(g[0]) for g in body.values())
    mesh = []       # (triangle, classe, couleur, pièce)
    for part, (tris, classes) in sorted(body.items()):
        res = simplify(tris, classes, max(60, round(TARGET * len(tris) / total)))
        print(f'pièce {part}: {len(tris)} -> {len(res)}')
        mesh += [(t, CHROME if c == PLATE else c, COLORS[c], part) for t, c in res]
    mesh += lamps
    for center, radius, width in wheels:
        mesh += [(t, c, COLORS[c], BODY) for t, c in wheel(center, radius, width, 1 if center[0] > 0 else -1)]
    # un plancher sombre évite de voir à travers quand une porte est ouverte
    mesh += [(t, c, COLORS[c], BODY) for t, c in box(-0.86, 0.86, -1.25, 1.20, 0.34, 0.50, INTERIOR)]
    print(f'optiques {len(lamps)}, roues {len(wheels)}')

    # normales lissées : moyenne des faces voisines de même classe sous 40°
    fn = [np.cross(t[1] - t[0], t[2] - t[0]) for t, *_ in mesh]
    unit = [n / (np.linalg.norm(n) + 1e-12) for n in fn]
    key = lambda p: tuple(np.round(p, 3))
    around = {}
    for i, (t, *_) in enumerate(mesh):
        for p in t:
            around.setdefault(key(p), []).append(i)
    limit = math.cos(math.radians(40))
    verts, index, tris = [], {}, []
    for i, (t, cl, col, part) in enumerate(mesh):
        ids = []
        for p in t:
            acc = np.zeros(3)
            for j in around[key(p)]:
                if mesh[j][1] == cl and unit[i] @ unit[j] >= limit:
                    acc += fn[j]
            n = acc / (np.linalg.norm(acc) + 1e-12)
            v = tuple(int(round(c * 1000)) for c in p) + tuple(int(round(c * 127)) for c in n) + (part,)
            if v not in index:
                index[v] = len(verts); verts.append(v)
            ids.append(index[v])
        if len(set(ids)) == 3:
            r, g, b = (int(round(min(255, max(0, c)))) for c in col)
            tris.append((ids[0], ids[1], ids[2], (r >> 3) << 11 | (g >> 2) << 5 | b >> 3, cl, part))
    assert len(verts) < 65536
    tris.sort(key=lambda t: t[5])

    out = os.path.join(HERE, '..', 'src', 'assets', 'car_mesh.h')
    with open(out, 'w') as f:
        f.write('// Généré par tools/make_mesh.py — ne pas modifier à la main\n#pragma once\n#include <stdint.h>\n\n')
        f.write('struct MeshVert { int16_t x, y, z; int8_t nx, ny, nz; uint8_t part; };\n')
        f.write('struct MeshTri { uint16_t a, b, c, color; uint8_t mat, part; };\n\n')
        f.write(f'static const int CAR_NVERT = {len(verts)};\nstatic const int CAR_NTRI = {len(tris)};\n\n')
        f.write('static const MeshVert CAR_VERT[] = {\n')
        for i in range(0, len(verts), 6):
            f.write(''.join('{%d,%d,%d,%d,%d,%d,%d},' % v for v in verts[i:i+6]) + '\n')
        f.write('};\n\nstatic const MeshTri CAR_TRI[] = {\n')
        for i in range(0, len(tris), 6):
            f.write(''.join('{%d,%d,%d,%d,%d,%d},' % t for t in tris[i:i+6]) + '\n')
        f.write('};\n\n// roues : centre, rayon, largeur\n')
        f.write('static const float CAR_WHEELS[%d][5] = {\n' % len(wheels))
        for c, r, w in wheels:
            f.write('{%.3ff,%.3ff,%.3ff,%.3ff,%.3ff},\n' % (c[0], c[1], c[2], r, w))
        f.write('};\n')
    print(f'{len(verts)} sommets, {len(tris)} triangles')

if __name__ == '__main__':
    main()
