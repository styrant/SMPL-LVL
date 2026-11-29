import numpy as np,sys
x=np.fromfile(sys.argv[1]+'/voc.f32','<f4').astype(float);y=np.fromfile(sys.argv[1]+'/sim_out.f32','<f4').astype(float)[:len(x)]
def oct(s):
    N=8192;F=np.fft.rfftfreq(N,1/48000);fr=np.stack([np.abs(np.fft.rfft(s[i:i+N]*np.hanning(N)))**2 for i in range(0,len(s)-N,N)])
    lv=10*np.log10(fr.sum(1)+1e-20);fr=fr[lv>np.max(lv)-35]
    return np.array([fr[:,(F>=f/1.41)&(F<f*1.41)].sum() for f in [125,250,500,1000,2000,4000,8000,12000]]),fr
a,fa=oct(x);b,fb=oct(y)
sa=10*np.log10(a/a.sum());sb=10*np.log10(b/b.sum())
# variability of band shares over time (phrase-level, 0.5s groups)
def var(s):
    N=8192;F=np.fft.rfftfreq(N,1/48000);out=[]
    for i in range(0,len(s)-N*3,N*3):
        seg=s[i:i+N*3];fr=np.abs(np.fft.rfft(seg[:N]*np.hanning(N)))**2+np.abs(np.fft.rfft(seg[N:2*N]*np.hanning(N)))**2
        if 10*np.log10(np.mean(seg**2)+1e-20)<-45:continue
        e=np.array([fr[(F>=f/1.41)&(F<f*1.41)].sum() for f in [125,250,500,1000,2000,4000,8000,12000]]);out.append(10*np.log10(e/e.sum()))
    return np.std(out,0).mean()
print('in  share',sa.round(1),' var',round(var(x),2));print('out share',sb.round(1),' var',round(var(y),2),' loud diff',round(10*np.log10(np.mean(y**2)/np.mean(x**2)),1))
