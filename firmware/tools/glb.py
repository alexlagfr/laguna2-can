"""Lecture d'un GLB : triangles en repère modèle, UV, matières, textures."""
import io, json, struct
import numpy as np
from PIL import Image

def load(path):
    d = open(path, 'rb').read()
    n = struct.unpack_from('<I', d, 12)[0]
    j = json.loads(d[20:20 + n])
    blob = d[20 + n + 8:]
    types = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
    comps = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4}

    def acc(i):
        a = j['accessors'][i]
        v = j['bufferViews'][a['bufferView']]
        t, c = types[a['componentType']], comps[a['type']]
        size = np.dtype(t).itemsize * c
        stride = v.get('byteStride') or size
        start = v.get('byteOffset', 0) + a.get('byteOffset', 0)
        raw = np.frombuffer(blob, np.uint8, stride * (a['count'] - 1) + size, start)
        rows = np.lib.stride_tricks.as_strided(raw, (a['count'], size), (stride, 1))
        return np.ascontiguousarray(rows).view(t).reshape(a['count'], c)

    def matrix(nd):
        if 'matrix' in nd:
            return np.array(nd['matrix'], float).reshape(4, 4).T
        m = np.eye(4)
        x, y, z, w = nd.get('rotation', [0, 0, 0, 1])
        r = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                      [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                      [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])
        m[:3, :3] = r * np.array(nd.get('scale', [1, 1, 1]))
        m[:3, 3] = nd.get('translation', [0, 0, 0])
        return m

    parts = []   # (nom, matière, positions[n,3,3], uv[n,3,2])

    def walk(i, parent):
        nd = j['nodes'][i]
        m = parent @ matrix(nd)
        if 'mesh' in nd:
            for p in j['meshes'][nd['mesh']]['primitives']:
                pos = acc(p['attributes']['POSITION']).astype(float)
                pos = pos @ m[:3, :3].T + m[:3, 3]
                uv = acc(p['attributes']['TEXCOORD_0']).astype(float) if 'TEXCOORD_0' in p['attributes'] else np.zeros((len(pos), 2))
                idx = acc(p['indices']).ravel() if 'indices' in p else np.arange(len(pos))
                idx = idx.reshape(-1, 3).astype(int)
                parts.append((nd.get('name', ''), p.get('material', 0), pos[idx], uv[idx]))
        for c in nd.get('children', []):
            walk(c, m)

    for root in j['scenes'][j.get('scene', 0)]['nodes']:
        walk(root, np.eye(4))

    images = []
    for im in j.get('images', []):
        v = j['bufferViews'][im['bufferView']]
        b = blob[v.get('byteOffset', 0):v.get('byteOffset', 0) + v['byteLength']]
        images.append((im.get('name', ''), np.asarray(Image.open(io.BytesIO(b)).convert('RGBA'))))

    mats = []
    for m in j['materials']:
        pbr = m.get('pbrMetallicRoughness', {})
        tex = pbr.get('baseColorTexture')
        mats.append(dict(name=m.get('name', ''), color=pbr.get('baseColorFactor', [1, 1, 1, 1]),
                         image=j['textures'][tex['index']]['source'] if tex else None, alpha=m.get('alphaMode', 'OPAQUE')))
    return parts, mats, images
