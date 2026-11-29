import soundfile as sf,numpy as np
from scipy.signal import resample_poly,butter,sosfilt
U='/root/.claude/uploads/fc450150-d2f2-5b7f-b13e-2bdc4253ece5/'
def ld(f):
    d,sr=sf.read(U+f);m=d.mean(1)
    return resample_poly(m,160,147) if sr==44100 else m
x=ld('819d0685-10street_2020-02-23_20-39-35_Insert_1.wav');sr=48000
Y={'25':ld('3e64fdb5-Leveller_25_percent_consolidated.wav'),'50':ld('044728cf-Leveler_50_percent_consolidated.wav'),'100':ld('1403a097-Leveller_100_percent_consolidated.wav')}
n=min(len(x),*[len(v) for v in Y.values()]);x=x[:n]
def env(s,W):m=len(s)//W;return 10*np.log10(np.mean(s[:m*W].reshape(m,W)**2,1)+1e-12)
for k,y in Y.items():
    y=y[:n];print('==',k)
    for win in [.01,.05,.5,2]:
        W=int(win*sr);e=env(x,W);g=env(y,W)-e;a=e>-50
        o=e+g;print(f' win {win}s: in range p10-p90 {np.ptp(np.percentile(e[a],[10,90])):.1f}  out {np.ptp(np.percentile(o[a],[10,90])):.1f}  gain std {g[a].std():.2f}  slope d(gain)/d(in) {np.polyfit(e[a],g[a],1)[0]:+.2f}')
    # gain trace smoothness: gain at 10ms, autocorrelation decay
    W=480;e=env(x,W);g=env(y,W)-e;a=e>-45
    gg=g.copy();gg[~a]=np.nan;
    ok=a[1:]&a[:-1];print('  10ms gain step-to-step std',np.nanstd(np.diff(gg)[ok]).round(2),'dB')
    # per-band dynamic: does band gain vary differently from broadband?
    for lo,hi in [(80,250),(250,1000),(1000,4000),(4000,12000)]:
        sos=butter(4,[lo,hi],'band',fs=sr,output='sos');bx=env(sosfilt(sos,x),2400);by=env(sosfilt(sos,y),2400);eb=env(x,2400);aa=eb>-45
        gb=by-bx;gw=env(y,2400)-eb
        print(f'  band {lo}-{hi}: mean gain {np.mean(gb[aa]):+.1f} rel-to-broadband std {np.std((gb-gw)[aa]):.2f}  corr w/ band share {np.corrcoef(gb[aa]-gw[aa],(bx-eb)[aa])[0,1]:+.2f}')
# print a gain trace sample (100%) at 50ms resolution around a phrase
y=Y['100'][:n];W=2400;e=env(x,W);g=env(y,W)-e
np.savetxt('trace100.csv',np.c_[np.arange(len(e))*.05,e,g],delimiter=',',fmt='%.2f')
