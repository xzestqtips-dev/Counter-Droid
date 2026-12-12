#!/usr/bin/env python3
"""Writes a tiny valid GoldSrc MDL (2 bones, cube mesh, 16x16 texture, 10-frame animation, 1 attachment)
used by mdl_test. Usage: make_test_mdl.py out.mdl"""
import struct, sys

def pad(s, n): return s.encode().ljust(n, b'\0')

out = sys.argv[1] if len(sys.argv) > 1 else "test.mdl"
HDR = 244
buf = bytearray(HDR)
def here(): return len(buf)

# bones
bone_off = here()
def bone(name, parent, pos, rot, spos, srot):
    return pad(name, 32) + struct.pack("<ii6i6f6f", parent, 0, *([-1]*6), *pos, *rot, *spos, *srot)
buf += bone("root", -1, (0,0,0), (0,0,0), (1,1,1), (.01,.01,.01))
buf += bone("top", 0, (0,0,10), (0,0,0), (1,1,1), (.01,.01,.01))
# sequence group
sg_off = here(); buf += pad("", 32) + pad("", 64) + struct.pack("<ii", 0, 0)
# sequences: "spin" (looping) and "once" (non-looping, has an event at frame 5), sharing one animation block
seq_off = here()
anim_off = seq_off + 2 * 176
vals0 = struct.pack("<BB", 10, 10) + b"".join(struct.pack("<h", k*2) for k in range(10))    # root x position (scale 1) 0..18
vals1 = struct.pack("<BB", 10, 10) + b"".join(struct.pack("<h", k*50) for k in range(10))   # top yaw (scale .01) 0..4.5 rad
a0 = struct.pack("<6H", 24, 0, 0, 0, 0, 0)
a1 = struct.pack("<6H", 0, 0, 0, 0, 0, 24 + len(vals0) - 12)
anim_blob = a0 + a1 + vals0 + vals1
ev_off = anim_off + len(anim_blob)
def seqdesc(name, flags, numevents, eventindex):
    return pad(name, 32) + struct.pack("<f10i3f2i3f3f2i2i2f2f6i",
        10.0, flags, 0, 0, numevents, eventindex, 10, 0, 0, 0, 0, 0,0,0, 0, 0, -5,-5,0, 5,5,10, 1, anim_off, 0,0, 0,0, 0,0, 0,0,0,0,0,0)
buf += seqdesc("spin", 1, 0, 0) + seqdesc("once", 0, 1, ev_off)
buf += anim_blob
buf += struct.pack("<iii", 5, 5001, 1) + pad("muzzle", 64)          # event: frame 5, id 5001, options "muzzle"
# texture
tex_off = here()
buf += pad("checker", 64) + struct.pack("<iiii", 0, 16, 16, tex_off + 80)
pix = bytes(((x // 4) + (y // 4)) % 2 * 100 + 20 for y in range(16) for x in range(16))
pal = b"".join(bytes((i, 255 - i, 128)) for i in range(256))
tex_data = here(); buf += pix + pal
skin_off = here(); buf += struct.pack("<h", 0); buf += b"\0\0"
# body part / model / mesh
bp_off = here(); model_off = bp_off + 76; mesh_off = model_off + 112
vert_off = mesh_off + 20; vinfo_off = vert_off + 8*12; norm_off = vinfo_off + 8; ninfo_off = norm_off + 6*12; tri_off = ninfo_off + 8
buf += pad("body", 64) + struct.pack("<iii", 1, 1, model_off)
buf += pad("cube", 64) + struct.pack("<ifiiiiiiiiii", 0, 8.0, 1, mesh_off, 8, vinfo_off, vert_off, 6, ninfo_off, norm_off, 0, 0)
buf += struct.pack("<iiiii", 12, tri_off, 0, 6, norm_off)
verts = []; vb = []
for i in range(8):
    x = 5 if i & 1 else -5; y = 5 if i & 2 else -5; top = bool(i & 4)
    verts.append((x, y, 0.0)); vb.append(1 if top else 0)
for v in verts: buf += struct.pack("<3f", *v)
buf += bytes(vb)
normals = [(-1,0,0),(1,0,0),(0,-1,0),(0,1,0),(0,0,-1),(0,0,1)]
for n in normals: buf += struct.pack("<3f", *n)
buf += bytes(6) + b"\0\0"
buf = buf[:tri_off] if len(buf) > tri_off else buf
faces = [(0,2,6,4),(1,3,7,5),(0,1,5,4),(2,3,7,6),(0,1,3,2),(4,5,7,6)]
uv = [(0,0),(15,0),(15,15),(0,15)]
for ni, f in enumerate(faces):
    buf += struct.pack("<h", -4)
    for k, vi in enumerate(f): buf += struct.pack("<hhhh", vi, ni, *uv[k])
buf += struct.pack("<h", 0)
if len(buf) % 4: buf += bytes(4 - len(buf) % 4)
att_off = here(); buf += pad("muzzle", 32) + struct.pack("<ii3f9f", 0, 1, 1, 2, 3, *([0]*9))
hdr = pad("IDST", 4)[:4] + struct.pack("<i", 10) + pad("testcube", 64) + struct.pack("<i", len(buf))
hdr += struct.pack("<3f3f3f3f3f", 0,0,12, -5,-5,0, 5,5,10, -5,-5,0, 5,5,10) + struct.pack("<i", 0)
hdr += struct.pack("<26i", 2, bone_off, 0, 0, 0, 0, 2, seq_off, 1, sg_off, 1, tex_off, tex_data, 1, 1, skin_off, 1, bp_off, 1, att_off, 0, 0, 0, 0, 0, 0)
assert len(hdr) == HDR, len(hdr)
buf[:HDR] = hdr
open(out, "wb").write(buf)
print("wrote", out, len(buf), "bytes")
