#!/usr/bin/env python3
"""Shrinks GoldSrc studio models (.mdl, version 10) without changing the format the game loads.

Usage: python3 shrink_mdl.py <in.mdl> <out.mdl> [--tex 256] [--small 128] [--hands 0.2] [--body 0.35]

What it does (the HD Nades pack is about 95% textures and a very dense hand mesh):
  1. textures: every 8 bit texture is resampled (LANCZOS) to at most --tex px (--small px for sleeve / fuse / world models),
     re-quantised to a 256 colour palette, and the s / t coordinates of every vertex corner are scaled to match.
  2. meshes: a submodel with 300+ vertices is decimated with quadric edge collapse on its idle pose. A vertex only collapses
     into a neighbour that sits on the same bone and has the same texture coordinate (no seams, no open borders), and every
     surviving vertex is an original one, so all animation frames of what is left are exact.
  3. the triangle commands are rewritten as greedy triangle strips; unused vertices / normals are dropped.
Everything before the geometry block (bones, hitboxes, sequences, animation data, attachments) is copied byte for byte.
"""
import sys, struct, heapq, collections
import numpy as np
from PIL import Image
from mdl import MDL


def I(d, o): return struct.unpack_from('<i', d, o)[0]


# ------------------------------------------------------------------------------------------------------- parsing
def parse_models(d):
    nbp, bpi = I(d, 204), I(d, 208)
    skin_off, nref = I(d, 200), I(d, 192)
    skins = [struct.unpack_from('<h', d, skin_off + 2 * k)[0] for k in range(nref)]
    models = []
    for i in range(nbp):
        o = bpi + i * 76
        nmod, _base, mi = struct.unpack_from('<iii', d, o + 64)
        for k in range(nmod):
            mo = mi + k * 112
            nmesh, meshi, nv, vii, vi, nn, nii, ni = struct.unpack_from('<8i', d, mo + 72)
            m = dict(mo=mo,
                     verts=np.frombuffer(d, '<f4', nv * 3, vi).reshape(-1, 3).copy(), vbone=np.frombuffer(d, 'u1', nv, vii).copy(),
                     norms=np.frombuffer(d, '<f4', nn * 3, ni).reshape(-1, 3).copy(), nbone=np.frombuffer(d, 'u1', nn, nii).copy(),
                     meshes=[], offs=[vii, vi, nii, ni, meshi])
            for j in range(nmesh):
                ntri, tri, skinref, _a, _b = struct.unpack_from('<5i', d, meshi + j * 20)
                m['offs'].append(tri)
                tris, p = [], tri
                while True:
                    n = struct.unpack_from('<h', d, p)[0]; p += 2
                    if n == 0: break
                    fan = n < 0; n = abs(n)
                    vs = [struct.unpack_from('<4h', d, p + q * 8) for q in range(n)]; p += n * 8
                    for q in range(n - 2):
                        if fan: t = (vs[0], vs[q + 1], vs[q + 2])
                        elif q % 2: t = (vs[q + 1], vs[q], vs[q + 2])
                        else: t = (vs[q], vs[q + 1], vs[q + 2])
                        tris.append(t)
                m['meshes'].append(dict(skinref=skinref, tris=tris, tex=skins[skinref] if skinref < len(skins) else 0))
            models.append(m)
    return models


# ------------------------------------------------------------------------------------------------------- decimation
def decimate(pos, bone, tris, target, tol):
    """tris: list of 3 corner tuples (vert, norm, s, t). Returns the surviving triangles (same corner format)."""
    if len(tris) <= target: return tris
    n = len(pos)
    cor = [list(t) for t in tris]
    T = [[c[0] for c in t] for t in tris]
    alive = [True] * len(T)
    vt = collections.defaultdict(set)
    uv0, seam, edgecount = {}, set(), collections.Counter()
    for ti, t in enumerate(tris):
        for c in t:
            vt[c[0]].add(ti)
            if c[0] in uv0:
                if abs(uv0[c[0]][0] - c[2]) > tol or abs(uv0[c[0]][1] - c[3]) > tol: seam.add(c[0])
            else: uv0[c[0]] = (c[2], c[3])
        for k in range(3): edgecount[frozenset((T[ti][k], T[ti][(k + 1) % 3]))] += 1
    frozen = set(seam)
    for e, c in edgecount.items():
        if c == 1: frozen.update(e)                                   # open border (wrist): leave it alone
    Q = np.zeros((n, 4, 4))
    def normal(a, b, c):
        return np.cross(pos[b] - pos[a], pos[c] - pos[a])
    for ti, t in enumerate(T):
        nr = normal(*t); ar = np.linalg.norm(nr)
        if ar < 1e-12: continue
        p = np.append(nr / ar, -np.dot(nr / ar, pos[t[0]]))
        K = np.outer(p, p) * ar
        for v in t: Q[v] += K
    ver = collections.Counter()
    heap = []
    def push(a, b):
        if a in frozen or bone[a] != bone[b]: return
        if abs(uv0[a][0] - uv0[b][0]) > 4 * tol or abs(uv0[a][1] - uv0[b][1]) > 4 * tol: return
        v = np.append(pos[b], 1.0)
        cost = float(v @ (Q[a] + Q[b]) @ v) + 1e-6 * float(np.linalg.norm(pos[a] - pos[b]))
        heapq.heappush(heap, (cost, a, b, ver[a], ver[b]))
    for e in edgecount:
        if len(e) != 2: continue                                      # degenerate triangle in the source
        a, b = tuple(e); push(a, b); push(b, a)
    count = len(T)
    while heap and count > target:
        cost, a, b, va, vb = heapq.heappop(heap)
        if va != ver[a] or vb != ver[b] or not vt[a] or not vt[b]: continue
        ok, around = True, []
        for ti in vt[a]:
            if b in T[ti]: continue
            new = [b if v == a else v for v in T[ti]]
            n0, n1 = normal(*T[ti]), normal(*new)
            l0, l1 = np.linalg.norm(n0), np.linalg.norm(n1)
            if l1 < 1e-10 or (l0 > 1e-10 and np.dot(n0, n1) < 0.3 * l0 * l1): ok = False; break
        if not ok: continue
        for ti in list(vt[a]):
            if b in T[ti]:
                alive[ti] = False; count -= 1
                for v in T[ti]: vt[v].discard(ti)
            else:
                T[ti] = [b if v == a else v for v in T[ti]]
                cor[ti] = [(b,) + tuple(c[1:]) if c[0] == a else tuple(c) for c in cor[ti]]
                vt[b].add(ti)
        vt[a] = set()
        Q[b] += Q[a]; ver[a] += 1; ver[b] += 1
        nb = {v for ti in vt[b] for v in T[ti] if v != b}
        for x in nb: push(x, b); push(b, x)
    return [tuple(tuple(c) for c in cor[i]) for i in range(len(T)) if alive[i]]


# ------------------------------------------------------------------------------------------------------- strips
def strips(tris):
    """Greedy triangle strips over corner tuples; returns the tricmd bytes (int16 count + 4 int16 per vertex ... 0)."""
    edge = collections.defaultdict(list)
    for i, t in enumerate(tris):
        for k in range(3): edge[(t[k], t[(k + 1) % 3])].append((i, t[(k + 2) % 3]))
    used = [False] * len(tris)
    out = bytearray()
    def grow(seed, rot, take):
        t = tris[seed]; vs = [t[rot % 3], t[(rot + 1) % 3], t[(rot + 2) % 3]]; ids = [seed]
        loc = {seed}
        while True:
            p, q = vs[-2], vs[-1]; kn = len(vs) - 2
            key = (q, p) if kn % 2 else (p, q)
            nxt = None
            for (i, x) in edge.get(key, ()):
                if not used[i] and i not in loc: nxt = (i, x); break
            if not nxt: break
            ids.append(nxt[0]); loc.add(nxt[0]); vs.append(nxt[1])
        return vs, ids
    for s in range(len(tris)):
        if used[s]: continue
        best = max((grow(s, r, 0) for r in range(3)), key=lambda r: len(r[1]))
        vs, ids = best
        for i in ids: used[i] = True
        out += struct.pack('<h', len(vs))
        for c in vs: out += struct.pack('<4h', *c)
    out += struct.pack('<h', 0)
    return bytes(out)


# ------------------------------------------------------------------------------------------------------- textures
def texture_cap(fname, tname, cap, small):
    t = tname.lower()
    if fname.startswith('w_') or 't_' in t or 'fuse' in t or 'sleeve' in t: return small
    return cap


def resample(pix, pal, w, h, nw, nh, masked):
    img = Image.frombytes('P', (w, h), pix); img.putpalette(pal)
    if masked:
        r = img.resize((nw, nh), Image.NEAREST); return r.tobytes(), bytes(pal)
    rgb = img.convert('RGB').resize((nw, nh), Image.LANCZOS)
    q = rgb.quantize(colors=256, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    p = (q.getpalette() or [])[:768]; p += [0] * (768 - len(p))
    return q.tobytes(), bytes(p)


# ------------------------------------------------------------------------------------------------------- main
def shrink(src, dst, cap=256, small=128, r_hands=0.2, r_body=0.35, minv=300):
    d = open(src, 'rb').read()
    assert d[:4] == b'IDST' and I(d, 4) == 10, 'not a v10 studio model'
    fname = src.replace('\\', '/').split('/')[-1]
    models = parse_models(d)
    ntex, texi = I(d, 180), I(d, 184)
    tex = []
    for i in range(ntex):
        nm, fl, w, h, idx = struct.unpack_from('<64siiii', d, texi + i * 80)
        tex.append(dict(name=nm.split(b'\0')[0].decode('latin1'), flags=fl, w=w, h=h, pix=d[idx:idx + w * h], pal=d[idx + w * h:idx + w * h + 768]))
    for t in tex:
        c = texture_cap(fname, t['name'], cap, small)
        s = min(1.0, c / max(t['w'], t['h']))
        t['nw'], t['nh'] = max(8, int(round(t['w'] * s / 8)) * 8) if s < 1 else t['w'], max(8, int(round(t['h'] * s / 8)) * 8) if s < 1 else t['h']
    geom = min(min(m['offs']) for m in models)
    seq_n, seq_i = I(d, 164), I(d, 168)
    assert all(struct.unpack_from('<i', d, seq_i + k * 176 + 124)[0] < geom for k in range(seq_n)), 'animation data after the geometry'
    assert max(m['mo'] for m in models) + 112 <= geom
    pose = None
    out = bytearray(d[:geom])
    def align():
        while len(out) % 4: out.append(0)
    P = None
    try:
        ref = MDL(src); P = ref.pose(0, 0)
    except Exception as e:
        print('  (no idle pose: %s) -> no decimation' % e)
    before = after = 0
    for m in models:
        nv = len(m['verts'])
        corners_all = []
        for me in m['meshes']:
            t = tex[me['tex']]
            kx, ky = t['nw'] / t['w'], t['nh'] / t['h']
            tris = me['tris']
            before += len(tris)
            if P is not None and nv >= minv:
                pos = np.array([P[m['vbone'][i]][:3, :3] @ m['verts'][i] + P[m['vbone'][i]][:3, 3] for i in range(nv)])
                hand = 'hand' in t['name'].lower() or 't_' in t['name'].lower()
                ratio = r_hands if hand else r_body
                tris = decimate(pos, m['vbone'], tris, int(len(tris) * ratio), tol=max(2, int(t['w'] / 128)))
            tris = [tuple((c[0], c[1], int(round(c[2] * kx)), int(round(c[3] * ky))) for c in tri) for tri in tris]
            after += len(tris)
            me['out'] = tris
        used_v = sorted({c[0] for me in m['meshes'] for tri in me['out'] for c in tri})
        used_n = sorted({c[1] for me in m['meshes'] for tri in me['out'] for c in tri})
        vmap = {v: i for i, v in enumerate(used_v)}; nmap = {v: i for i, v in enumerate(used_n)}
        vii = len(out); out += m['vbone'][used_v].tobytes(); align()
        nii = len(out); out += m['nbone'][used_n].tobytes(); align()
        vi = len(out); out += m['verts'][used_v].astype('<f4').tobytes(); align()
        ni = len(out); out += m['norms'][used_n].astype('<f4').tobytes(); align()
        tri_off = []
        for me in m['meshes']:
            remap = [tuple((vmap[c[0]], nmap[c[1]], c[2], c[3]) for c in tri) for tri in me['out']]
            tri_off.append(len(out)); out += strips(remap); align()
        meshi = len(out)
        for me, to in zip(m['meshes'], tri_off):
            out += struct.pack('<5i', len(me['out']), to, me['skinref'], len(used_n), ni)
        struct.pack_into('<8i', out, m['mo'] + 72, len(m['meshes']), meshi, len(used_v), vii, vi, len(used_n), nii, ni)
    # textures
    align(); texhdr = len(out); out += bytes(80 * ntex)
    skin_off = len(out); nref, nfam = I(d, 192), I(d, 196); out += d[I(d, 200):I(d, 200) + nref * nfam * 2]; align()
    texdata = len(out)
    for i, t in enumerate(tex):
        masked = t['name'].startswith('{')
        if (t['nw'], t['nh']) != (t['w'], t['h']): pix, pal = resample(t['pix'], t['pal'], t['w'], t['h'], t['nw'], t['nh'], masked)
        else: pix, pal = t['pix'], t['pal']
        idx = len(out); out += pix + pal
        struct.pack_into('<64siiii', out, texhdr + i * 80, t['name'].encode('latin1'), t['flags'], t['nw'], t['nh'], idx)
    struct.pack_into('<i', out, 72, len(out)); struct.pack_into('<i', out, 184, texhdr)
    struct.pack_into('<i', out, 188, texdata); struct.pack_into('<i', out, 200, skin_off)
    open(dst, 'wb').write(out)
    print('%-22s %8d -> %7d bytes   triangles %5d -> %5d   textures %s' % (fname, len(d), len(out), before, after,
          ' '.join('%dx%d' % (t['nw'], t['nh']) for t in tex)))


if __name__ == '__main__':
    a = sys.argv[1:]
    opt = dict(cap=256, small=128, r_hands=0.2, r_body=0.35)
    pos = []
    i = 0
    while i < len(a):
        if a[i] in ('--tex', '--small', '--hands', '--body'):
            k = {'--tex': 'cap', '--small': 'small', '--hands': 'r_hands', '--body': 'r_body'}[a[i]]
            opt[k] = int(a[i + 1]) if k in ('cap', 'small') else float(a[i + 1]); i += 2
        else: pos.append(a[i]); i += 1
    shrink(pos[0], pos[1], **opt)
