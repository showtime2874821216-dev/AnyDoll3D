"""Smooth 24-segment neck sleeve for the bare 1.51 body (v3.9.10)."""
from pathlib import Path
import re, math
import numpy as np

def add_robin_neck_sleeve(header_path):
    hp = str(header_path)
    s=open(hp,encoding='utf-8').read()
    def getarr(name):
        m=re.search(r'ROBIN_BB_'+name+r'\[\]\s*=\s*\{(.*?)\};',s,re.S); return np.array([int(x) for x in m.group(1).replace('\n','').split(',') if x.strip()])
    def fmt(vals,per=18):
        vals=[str(int(v)) for v in vals]; return '\n'.join('    '+','.join(vals[i:i+per])+',' for i in range(0,len(vals),per)).rstrip(',')
    pos=getarr('POS').reshape(-1,3).astype(np.float64)/1e5
    uv=getarr('UV').reshape(-1,2).astype(np.float64)/65535; bone=getarr('BONE').reshape(-1,4); wgt=getarr('WGT').reshape(-1,4).astype(np.float64)/255; idx=getarr('IDX').reshape(-1,3)
    nm=(pos[:,1]>1.30)&(pos[:,1]<1.36)&(np.abs(pos[:,0])<0.04); u0=np.median(uv[nm,0]); v0=np.median(uv[nm,1]); print('uv',u0,v0)
    ys=np.array([1.27,1.30,1.33,1.36,1.39,1.42,1.44]); rx=np.array([.031,.033,.038,.050,.064,.072,.074]); zc=np.array([-.034,-.031,-.028,-.024,-.018,-.012,-.008]); rz=np.array([.034,.033,.032,.033,.035,.038,.040])
    N=24; new=[]; newbone=[]; newwgt=[]; newuv=[]
    for j,y in enumerate(ys):
        t=(y-1.27)/(1.44-1.27)
        wb=np.array([.70,.20,.07,.03])*(1-t)+np.array([.40,.04,.01,.55])*t; wb/=wb.sum(); bb=np.array([78,33,34,79],dtype=np.int16)
        for i in range(N):
            th=2*math.pi*i/N; new.append([rx[j]*math.cos(th), y, zc[j]+rz[j]*math.sin(th)]); newbone.append(bb); newwgt.append(wb); newuv.append([u0,v0])
    new=np.array(new); newbone=np.array(newbone); newwgt=np.array(newwgt); newuv=np.array(newuv); base=len(pos); M=len(new)
    faces=[]
    for j in range(len(ys)-1):
        for i in range(N):
            a=base+j*N+i; b=base+j*N+(i+1)%N; c=base+(j+1)*N+(i+1)%N; d=base+(j+1)*N+i; faces.append([a,b,c]); faces.append([a,c,d])
    bc=base+M; tc=bc+1; new=np.vstack([new,[[0,ys[0],zc[0]],[0,ys[-1],zc[-1]]]]); newbone=np.vstack([newbone,[[78,33,34,79],[79,78,33,34]]]); newwgt=np.vstack([newwgt,[[.70,.20,.07,.03],[.55,.40,.04,.01]]]); newuv=np.vstack([newuv,[[u0,v0],[u0,v0]]])
    for i in range(N):
        faces.append([bc,base+(i+1)%N,base+i]); faces.append([tc,base+(len(ys)-1)*N+i,base+(len(ys)-1)*N+(i+1)%N])
    faces=np.array(faces); allpos=np.vstack([pos,new])
    for f in faces:
        a,b,c=f; cen=(allpos[a]+allpos[b]+allpos[c])/3; n=np.cross(allpos[b]-allpos[a],allpos[c]-allpos[a])
        if cen[1]<ys[0]+1e-4: ref=np.array([0,-1,0])
        elif cen[1]>ys[-1]-1e-4: ref=np.array([0,1,0])
        else: ref=np.array([cen[0],0,cen[2]+0.02])
        if np.dot(n,ref)<0: f[1],f[2]=f[2],f[1]
    nrm=np.zeros_like(allpos)
    for f in faces:
        a,b,c=f; fn=np.cross(allpos[b]-allpos[a],allpos[c]-allpos[a]); nrm[a]+=fn;nrm[b]+=fn;nrm[c]+=fn
    ln=np.linalg.norm(nrm,axis=1,keepdims=True); nrm/=np.maximum(ln,1e-9); nrm[ln[:,0]<1e-9]=[0,0,1]
    alluv=np.vstack([uv,newuv]); allbone=np.vstack([bone,newbone]); allwgt=np.vstack([wgt,newwgt]); allidx=np.vstack([idx,faces])
    print('append',M+2,'verts',len(faces),'tris ->',len(allpos),len(allidx))
    def setarr(name,txt):
        nonlocal s; s=re.sub(r'(static const [^\n]* ROBIN_BB_'+name+r'\[\] = \{).*?(\};)', lambda m: m.group(1)+'\n'+txt+'\n'+m.group(2), s, count=1, flags=re.S)
    setarr('POS',fmt(np.clip(np.round(allpos*1e5),-2e9,2e9).astype(np.int64).reshape(-1).tolist()))
    setarr('NRM',fmt(np.clip(np.round(nrm*127),-127,127).astype(np.int8).reshape(-1).tolist()))
    setarr('UV',fmt(np.clip(np.round(alluv*65535),0,65535).astype(np.uint16).reshape(-1).tolist(),16))
    setarr('BONE',fmt(allbone.reshape(-1).astype(np.int16).tolist(),16))
    setarr('WGT',fmt(np.clip(np.round(allwgt*255),0,255).astype(np.uint8).reshape(-1).tolist(),20))
    setarr('IDX',fmt(allidx.reshape(-1).astype(np.uint32).tolist(),16))
    s=s.replace('#define ROBIN_BB_NVERTS 14896u',f'#define ROBIN_BB_NVERTS {len(allpos)}u').replace('#define ROBIN_BB_NINDICES 89358u',f'#define ROBIN_BB_NINDICES {len(allidx)*3}u')
    print('writing',hp,len(s),flush=True); open(hp,'w',encoding='utf-8',newline='\n').write(s); print('written',flush=True)