import struct, math
import numpy as np

def cstr(b): return b.split(b'\0')[0].decode('latin1')

class MDL:
    def __init__(s, path):
        d = s.d = open(path,'rb').read()
        assert d[:4]==b'IDST' and struct.unpack_from('<i',d,4)[0]==10, path
        I = lambda o: struct.unpack_from('<i',d,o)[0]
        s.eye = struct.unpack_from('<3f',d,76)
        nb,bi = I(140),I(144); ns,si = I(164),I(168)
        nt,ti = I(180),I(184); nsr,nsf,ski = I(192),I(196),I(200)
        nbp,bpi = I(204),I(208); na,ai = I(212),I(216)
        s.bones=[]
        for i in range(nb):
            o=bi+i*112
            s.bones.append(dict(name=cstr(d[o:o+32]),parent=I(o+32),
                value=struct.unpack_from('<6f',d,o+64),scale=struct.unpack_from('<6f',d,o+88)))
        s.seqs=[]
        for i in range(ns):
            o=si+i*176
            s.seqs.append(dict(name=cstr(d[o:o+32]),fps=struct.unpack_from('<f',d,o+32)[0],
                numframes=I(o+56),animindex=I(o+124),seqgroup=I(o+156)))
        s.tex=[]
        for i in range(nt):
            o=ti+i*80
            w,h,idx=I(o+68),I(o+72),I(o+76)
            s.tex.append(dict(name=cstr(d[o:o+64]),flags=I(o+64),w=w,h=h,
                pix=d[idx:idx+w*h],pal=d[idx+w*h:idx+w*h+768]))
        s.skins=[struct.unpack_from('<h',d,ski+k*2)[0] for k in range(nsr)]
        s.att=[]
        for i in range(na):
            o=ai+i*88
            s.att.append(dict(name=cstr(d[o:o+32]),bone=I(o+36),org=struct.unpack_from('<3f',d,o+40)))
        s.parts=[]
        for i in range(nbp):
            o=bpi+i*76
            nm=cstr(d[o:o+64]); nmod,mi=I(o+64),I(o+72)
            mo=mi  # model 0
            nmesh,meshi,nv,vii,vi=I(mo+72),I(mo+76),I(mo+80),I(mo+84),I(mo+88)
            verts=np.array(struct.unpack_from('<%df'%(nv*3),d,vi),dtype=np.float64).reshape(-1,3)
            vbone=list(d[vii:vii+nv])
            meshes=[]
            for m in range(nmesh):
                o2=meshi+m*20
                ntri,tri,skinref=I(o2),I(o2+4),I(o2+8)
                tris=[]; p=tri
                while True:
                    n=struct.unpack_from('<h',d,p)[0]; p+=2
                    if n==0: break
                    fan=n<0; n=abs(n)
                    vs=[struct.unpack_from('<4h',d,p+k*8) for k in range(n)]; p+=n*8
                    for k in range(n-2):
                        if fan: t=(vs[0],vs[k+1],vs[k+2])
                        elif k%2: t=(vs[k+1],vs[k],vs[k+2])
                        else: t=(vs[k],vs[k+1],vs[k+2])
                        tris.append(t)
                meshes.append(dict(skinref=skinref,tris=tris))
            s.parts.append(dict(name=nm,verts=verts,vbone=vbone,meshes=meshes))

    def animval(s, ptr, frame):
        d=s.d; k=frame
        while True:
            valid,total=d[ptr],d[ptr+1]
            if total>k: break
            k-=total; ptr+=(valid+1)*2
            if total==0: return 0
        if valid>k: return struct.unpack_from('<h',d,ptr+(k+1)*2)[0]
        return struct.unpack_from('<h',d,ptr+valid*2)[0]

    def pose(s, seqi, frame):
        q=s.seqs[seqi]; base=q['animindex']; mats=[]
        for b,bone in enumerate(s.bones):
            a=base+b*12; offs=struct.unpack_from('<6H',s.d,a); v=[]
            for j in range(6):
                x=bone['value'][j]
                if offs[j]: x+=s.animval(a+offs[j],frame)*bone['scale'][j]
                v.append(x)
            M=np.eye(4); M[:3,:3]=angmat(v[3:]); M[:3,3]=v[:3]
            if bone['parent']>=0: M=mats[bone['parent']]@M
            mats.append(M)
        return mats

def angmat(a):
    sr,sp,sy=math.sin(a[0]*.5),math.sin(a[1]*.5),math.sin(a[2]*.5)
    cr,cp,cy=math.cos(a[0]*.5),math.cos(a[1]*.5),math.cos(a[2]*.5)
    x=sr*cp*cy-cr*sp*sy; y=cr*sp*cy+sr*cp*sy; z=cr*cp*sy-sr*sp*cy; w=cr*cp*cy+sr*sp*sy
    return np.array([[1-2*(y*y+z*z),2*(x*y-w*z),2*(x*z+w*y)],
                     [2*(x*y+w*z),1-2*(x*x+z*z),2*(y*z-w*x)],
                     [2*(x*z-w*y),2*(y*z+w*x),1-2*(x*x+y*y)]])
