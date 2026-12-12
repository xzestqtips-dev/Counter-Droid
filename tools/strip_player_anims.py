#!/usr/bin/env python3
"""Strip the embedded animation data from GoldSrc player models so they all share one animation set.

usage: strip_player_anims.py <player_dir> [master=leet]

<player_dir>/<name>/<name>.mdl is rewritten for every model except the master: the animation block is cut out, the
sequence count is set to 0 and every file offset that pointed past the cut is moved down. The master keeps its
sequences; the engine (mdl::Model::shareAnimations) retargets them onto the others by bone name.
Run it once on pristine models; a model with no sequences left is refused.
"""
import glob, os, struct, sys

# studiohdr int fields: offsets stored in the header
HDR_INDEX = [0x90, 0x98, 0xA0, 0xA8, 0xB0, 0xB8, 0xBC, 0xC8, 0xD0, 0xD8, 0xE0, 0xE8, 0xF0]
NUMSEQ, SEQINDEX, LENGTH = 0xA4, 0xA8, 0x48

def strip(path):
    d = bytearray(open(path, 'rb').read())
    I = lambda b, o: struct.unpack_from('<i', b, o)[0]
    ns, si = I(d, NUMSEQ), I(d, SEQINDEX)
    if ns == 0: raise SystemExit(f'{path}: already stripped')
    anim = [I(d, si + i * 176 + 124) for i in range(ns)]
    assert {I(d, si + i * 176 + 156) for i in range(ns)} == {0}, 'external sequence groups not supported'
    a0, a1 = min(anim), si                      # the animation data is one block between the hitboxes and the seqdescs
    assert a0 < a1 and all(a0 <= x < a1 for x in anim), 'unexpected layout'
    cut = a1 - a0
    o = d[:a0] + d[a1:]
    def mv(pos):                                # pos is a position in the NEW file holding an old absolute offset
        v = I(o, pos)
        assert not (a0 <= v < a1), f'offset {v} at {pos} points into the cut'
        if v >= a1: struct.pack_into('<i', o, pos, v - cut)
    for p in HDR_INDEX: mv(p)
    for b in range(I(o, 0xCC)):                 # bodyparts -> models -> meshes
        bo = I(o, 0xD0) + b * 76
        mv(bo + 72)
        for m in range(I(o, bo + 64)):
            mo = I(o, bo + 72) + m * 112
            for off in (76, 84, 88, 96, 100, 108): mv(mo + off)
            for k in range(I(o, mo + 72)):
                me = I(o, mo + 76) + k * 20
                mv(me + 4); mv(me + 16)
    for t in range(I(o, 0xB4)): mv(I(o, 0xB8) + t * 80 + 76)
    struct.pack_into('<i', o, NUMSEQ, 0)
    struct.pack_into('<i', o, LENGTH, len(o))
    open(path, 'wb').write(o)
    return len(d), len(o)

if __name__ == '__main__':
    root = sys.argv[1]; master = sys.argv[2] if len(sys.argv) > 2 else 'leet'
    for f in sorted(glob.glob(os.path.join(root, '*', '*.mdl'))):
        if os.path.basename(f) == master + '.mdl': continue
        a, b = strip(f); print(f'{f}: {a} -> {b} bytes')
