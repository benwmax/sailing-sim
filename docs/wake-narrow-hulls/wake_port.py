"""docs/wake-narrow-hulls: a numpy port of FWakeGrid::StepOnce's hull pressure and wave step (no foam, fold or sponge),
softened once (before) and twice (now). Run from the repo root: Tools/venv/bin/python -I docs/wake-narrow-hulls/wake_port.py
The J/22-sized hull is a formula stand-in, not her config."""
import re, numpy as np
src=open('Source/SailingPhysics/Private/Hobie16HullData.inl').read()
body=src[src.index('kH16Sections[kH16Stations] = {'):]
rows=re.findall(r'\{\s*(-?[\d.]+),\s*(-?[\d.]+),\s*\{([^}]*)\},\s*\{([^}]*)\}\s*\}',body)[:31]
SX=np.array([float(r[0]) for r in rows]); SY=np.array([[float(v) for v in r[2].split(',')] for r in rows]); SZ=np.array([[float(v) for v in r[3].split(',')] for r in rows])
def hobie_depth(X,Y):
    D=np.zeros_like(X); m=(X>=SX[0])&(X<=SX[-1])
    x=X[m]; i=np.clip(np.searchsorted(SX,x)-1,0,len(SX)-2); t=np.clip((x-SX[i])/(SX[i+1]-SX[i]),0,1)[:,None]
    Yp=(1-t)*SY[i]+t*SY[i+1]; Zp=(1-t)*SZ[i]+t*SZ[i+1]; ay=np.abs(Y[m])
    z=np.full(len(x),np.nan)
    for k in range(SY.shape[1]-1,0,-1):
        sel=ay<=Yp[:,k]; f=np.clip((ay-Yp[:,k-1])/np.maximum(Yp[:,k]-Yp[:,k-1],1e-6),0,1); z=np.where(sel,Zp[:,k-1]+(Zp[:,k]-Zp[:,k-1])*f,z)
    z=np.where(ay<=Yp[:,0],Zp[:,0],z); inside=ay<=Yp[:,-1]
    d=np.where(inside,np.clip(-z,0,2.3),0); D[m]=np.nan_to_num(d); return D
def j22_depth(X,Y):
    BowX,SternX,Wm,Wh,MHB,MBX,AL,TBL,SZ_,SR,SRF,BP,BOS,SOS=3.43,-3.43,0,2.9,1.22,-0.3,3.0,0.35,0.6,0.2,1.0,4.0,1.1,0.5; Dd=0.35
    hb=np.where(X>MBX,MHB*np.sqrt(np.clip(1-((X-MBX)/(BowX-MBX+0.02))**2,0,None)),np.maximum(MHB-TBL*((MBX-X)/AL)**2,0.02))
    U=(X-Wm)/Wh; kd=np.where(np.abs(U)<=1,Dd*(1-U*U),-(np.abs(U)-1)*Wh*np.where(U>0,BOS,SOS))
    sh=SZ_+SR*np.maximum(0,(X-SRF)/(BowX-SRF)); R=np.minimum(np.abs(Y)/hb,1)
    d=np.clip(kd-(kd+sh)*R**BP,0,2.3); return np.where((X>=SternX)&(X<=BowX)&(np.abs(Y)<=hb),d,0)
def binom(P,passes):
    for _ in range(passes):
        for ax in (0,1):
            Pp=np.pad(P,[(1,1) if a==ax else (0,0) for a in (0,1)])
            s=[slice(None)]*2
            a=[slice(None)]*2;b=[slice(None)]*2;c=[slice(None)]*2
            a[ax]=slice(0,-2);b[ax]=slice(1,-1);c[ax]=slice(2,None)
            P=(Pp[tuple(a)]+2*Pp[tuple(b)]+Pp[tuple(c)])/4
    return P
def run(depthf,hulls_y,speed,passes,N=256,cell=0.25,T=5.0,heading=np.radians(0)):
    dt=1/30; alpha=0.25; kP=0.7
    k=np.fft.fftfreq(N,d=cell)*2*np.pi; KX,KY=np.meshgrid(k,k,indexing='ij'); W=np.sqrt(9.81*np.hypot(KX,KY))
    H=np.zeros((N,N)); V=np.zeros((N,N)); xs=(np.arange(N)+0.5)*cell; GX,GY=np.meshgrid(xs,xs,indexing='ij')
    c,s=np.cos(heading),np.sin(heading); start=np.array([12.0,20.0]); rates=[]
    for i in range(int(T/dt)):
        pos=start+speed*dt*i*np.array([c,s]); dx=GX-pos[0]; dy=GY-pos[1]; X=dx*c+dy*s; Y=-dx*s+dy*c
        D=np.zeros((N,N))
        for cy in hulls_y: D=np.maximum(D,depthf(X,Y-cy))
        P=kP*binom(D,passes)
        Q=np.fft.fft2(H+P); Vs=np.fft.fft2(V)
        Wd=np.sqrt(np.maximum(W*W-0.25*alpha**2,1e-6)); dec=np.exp(-0.5*alpha*dt)
        Q1=dec*(Q*np.cos(Wd*dt)+(Vs+0.5*alpha*Q)*np.sin(Wd*dt)/Wd); V1=dec*(Vs*np.cos(Wd*dt)-(W*W*Q+0.5*alpha*Vs)*np.sin(Wd*dt)/Wd)
        Hn=np.clip(np.real(np.fft.ifft2(Q1))-P,-0.6,0.6); rate=np.abs(Hn-H)/dt; H=Hn; V=np.real(np.fft.ifft2(V1))
        rates.append(((rate>0.25)&(D<0.005)).sum())
    S=np.abs(np.fft.fft2(H))**2; S[0,0]=0; Kn=np.hypot(KX,KY)/(np.pi/cell)
    # bilinear reconstruction crease measure: mean |second difference| relative to slope
    d2=np.abs(np.diff(H,2,axis=0)).mean()+np.abs(np.diff(H,2,axis=1)).mean()
    near=(GX-pos[0])**2+(GY-pos[1])**2<12**2
    d2a=np.diff(H,2,axis=0)[:,1:-1]; d2b=np.diff(H,2,axis=1)[1:-1,:]
    d1a=(H[2:,1:-1]-H[:-2,1:-1]); d1b=(H[1:-1,2:]-H[1:-1,:-2])
    ratio=((d2a**2).sum()+(d2b**2).sum())/((d1a**2).sum()+(d1b**2).sum())
    return S[Kn>0.5].sum()/S.sum(), np.abs(H[near]).max(), np.mean(rates[-30:])*cell*cell, ratio
for name,f,ys,v in (('Hobie (2 hulls) 5 m/s',hobie_depth,(-0.9516,0.9516),5.0),('J/22-sized 3 m/s',j22_depth,(0,),3.1)):
    for p,lab in ((1,'3x3 (today)'),(2,'5x5')):
        hk,hm,fa,d2=run(f,ys,v,p)
        print(f"{name:22s} {lab:11s}: wave energy above half Nyquist {hk*100:5.2f}%  biggest wave {hm:.3f} m  foaming open water {fa:5.2f} m2/step  grid-scale ratio {d2:.3f}")
